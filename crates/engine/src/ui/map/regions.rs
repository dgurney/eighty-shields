//! Hit testing and tooltips over the engine's hit regions: a region map's
//! entries, their hits and the hover that starts a tooltip's timer.
//! Showing and hiding a tooltip and the hover timer's method are the
//! interface's.

use civ3_base::text::cstr;
use civ3_jgl::graphsy::JglSystemRef;

use crate::regions::{HotSpot, Spot, UiRect, WindowId};
use crate::state::EngineState;
use crate::timer::{EngineTimer, TimerMethod, TimerSink, Word};

/// Whether (x, y) is in `rect`, its right and bottom excluded.
pub fn rect_contains(x: i32, y: i32, rect: &UiRect) -> bool {
	x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom
}

/// The entry a point is in: its index, id, detail and rectangle.
#[derive(Clone, Copy, Debug)]
pub struct SpotHit {
	pub index: i32,
	pub id: u32,
	pub detail: u32,
	pub rect: UiRect,
}

/// The entry at (x, y), where there is one. Later regions cover earlier
/// ones, including for tooltip hit testing.
pub fn spot_check(map: &Spot, x: i32, y: i32) -> Option<SpotHit> {
	let entries = map.entries.as_deref().unwrap_or_default();
	(0..map.count).rev().find_map(|i| {
		let entry = &entries[i as usize];
		rect_contains(x, y, &entry.rect).then_some(SpotHit {
			index: i,
			id: entry.id as u32,
			detail: entry.detail as u32,
			rect: entry.rect,
		})
	})
}

/// The entry's tooltip freed, but while a grow moves the entries
/// (`EngineState::hot_spots_moving`, `entries_moving`), whose copies
/// keep their strings.
pub fn hot_spot_clear(entry: &mut HotSpot, entries_moving: u32) {
	if entries_moving == 0 && entry.tooltip.is_some() {
		entry.tooltip = None;
	}
}

/// The map's fields as its constructor sets them, its timer reset.
pub fn spot_reset(map: &mut Spot, graphics: Option<JglSystemRef>, sink: &mut dyn TimerSink) {
	map.capacity = 0;
	map.count = 0;
	map.entries = None;
	map.owner = None;
	map.font = None;
	map.reserved = 0;
	map.color = -1;
	map.background = 0;
	map.hover_id = -1;
	map.hover_detail = -1;
	map.timer.reset(graphics, sink);
}

/// Its entries freed, then `spot_reset`. Nothing clears a map
/// while a grow moves entries, so their tooltips go with them.
pub fn spot_shutdown(map: &mut Spot, graphics: Option<JglSystemRef>, sink: &mut dyn TimerSink) {
	if let Some(mut entries) = map.entries.take() {
		HotSpot::delete_all(&mut entries, 0);
	}
	spot_reset(map, graphics, sink);
}

/// new[] of `count` entries.
fn allocate(count: u32) -> Vec<HotSpot> {
	(0..count).map(|_| HotSpot::new()).collect()
}

/// Its entries freed and room made for `capacity`.
pub fn spot_init(
	map: &mut Spot,
	graphics: Option<JglSystemRef>,
	sink: &mut dyn TimerSink,
	capacity: u32,
) {
	spot_shutdown(map, graphics, sink);
	map.entries = Some(allocate(capacity));
	map.capacity = capacity as i32;
	map.count = 0;
}

/// Room for ten more entries, the old ones moved. Ownership follows the
/// copied records; the old array's destruction keeps their strings alive
/// (`EngineState::hot_spots_moving` set while it runs) until the new
/// records are cleared.
pub fn spot_increase_spots(es: &mut EngineState, map: &mut Spot) {
	map.capacity += 10;
	let mut array = allocate(map.capacity as u32);
	if let Some(old) = map.entries.as_deref() {
		for (next, old) in array.iter_mut().zip(&old[..map.count as usize]) {
			next.rect = old.rect;
			next.detail = old.detail;
			next.id = old.id;
			next.tooltip = old.tooltip.clone();
		}
	}
	es.hot_spots_moving = 1;
	if let Some(mut old) = map.entries.take() {
		HotSpot::delete_all(&mut old, es.hot_spots_moving);
	}
	es.hot_spots_moving = 0;
	map.entries = Some(array);
}

/// An entry of `id` and `detail` at (x, y), `width` by `height`, with a
/// copy of `tooltip`: its index.
#[expect(clippy::too_many_arguments)]
pub fn spot_add(
	es: &mut EngineState,
	map: &mut Spot,
	id: i32,
	detail: i32,
	x: i32,
	y: i32,
	width: i32,
	height: i32,
	tooltip: Option<&[u8]>,
) -> i32 {
	if map.count >= map.capacity {
		spot_increase_spots(es, map);
	}
	let index = map.count;
	map.count += 1;
	let entries = map.entries.as_mut().expect("a map with room has entries");
	let entry = &mut entries[index as usize];
	hot_spot_clear(entry, es.hot_spots_moving);
	entry.rect.left = x;
	entry.rect.top = y;
	entry.rect.right = (x as u32).wrapping_add(width as u32) as i32;
	entry.rect.bottom = (y as u32).wrapping_add(height as u32) as i32;
	entry.id = id;
	entry.detail = detail;
	if let Some(tooltip) = tooltip {
		entry.tooltip = Some(cstr::view(tooltip).to_vec());
	}
	index
}

/// hover(id, detail, owner): the pointer over the entry of `id` and
/// `detail`, in `owner`: the timer started that shows its tooltip, if it
/// has one (spot_timer_callback, with the entry's index and `map_word`, the
/// map as the interface names it; `tick_object` the timer's identity), and
/// the entry noted. The owner is kept also without one. The map is `map`'s
/// of the context `cx`, and the timer's reset is `reset_timer`'s, since
/// its stop's flush handles the posted ticks through the context before
/// the timer starts.
#[expect(clippy::too_many_arguments)]
pub fn spot_on_move<C>(
	cx: &mut C,
	map: impl Fn(&mut C) -> &mut Spot,
	mut reset_timer: impl FnMut(&mut C),
	tick_object: usize,
	map_word: Word,
	id: i32,
	detail: i32,
	owner: Option<WindowId>,
) {
	map(cx).owner = owner;
	let count = map(cx).count;
	for i in 0..count {
		let m = map(cx);
		let entry = &m.entries.as_ref().expect("a map with entries")[i as usize];
		if entry.id != id || entry.detail != detail {
			continue;
		}
		if entry.tooltip.is_some() {
			let delay = m.hover_delay;
			// configure_method: its reset, then the method's fields.
			reset_timer(cx);
			let timer = &mut map(cx).timer;
			timer.configure_method_fields(
				Some(TimerMethod::SpotTimer),
				Word::Integer(i as u32),
				map_word,
				delay,
				5,
			);
			timer.start_window(tick_object);
		}
		let m = map(cx);
		m.hover_id = id;
		m.hover_detail = detail;
		return;
	}
}

/// The map's scalar deleting destructor (table_construct's): its
/// destructor (the map's place is its owner's).
pub fn table_delete(map: &mut Spot, graphics: Option<JglSystemRef>, sink: &mut dyn TimerSink) {
	map.destruct(graphics, sink);
}

impl HotSpot {
	/// The constructor: no tooltip.
	pub fn new() -> Self {
		HotSpot {
			vtable: HotSpot::CLASS_VTABLE,
			tooltip: None,
			..HotSpot::default()
		}
	}

	/// The destructor: `hot_spot_clear`.
	pub fn destruct(&mut self, entries_moving: u32) {
		hot_spot_clear(self, entries_moving);
	}
}

impl Spot {
	/// The table: its timer, a second's hover, and no entries
	/// (`spot_reset`).
	pub fn new(graphics: Option<JglSystemRef>, sink: &mut dyn TimerSink) -> Self {
		let mut map = Spot {
			vtable: Spot::CLASS_VTABLE,
			timer: EngineTimer::new(),
			..Spot::default()
		};
		map.hover_delay = 1000;
		spot_reset(&mut map, graphics, sink);
		map
	}

	/// The destructor: `spot_shutdown`, then its timer's.
	pub fn destruct(&mut self, graphics: Option<JglSystemRef>, sink: &mut dyn TimerSink) {
		spot_shutdown(self, graphics, sink);
		self.timer.destruct(graphics, sink);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::timer::NoSink;

	#[test]
	fn entries_hit_and_grow() {
		let mut es = EngineState::new();
		let mut map = Spot::new(None, &mut NoSink);
		assert_eq!((map.hover_delay, map.color, map.hover_id), (1000, -1, -1));
		spot_init(&mut map, None, &mut NoSink, 1);
		assert_eq!(
			spot_add(&mut es, &mut map, 5, 1, 0, 0, 10, 10, Some(b"first")),
			0
		);
		assert_eq!(spot_add(&mut es, &mut map, 6, 2, 5, 5, 10, 10, None), 1);
		assert_eq!(map.capacity, 11);
		let entries = map.entries.as_ref().unwrap();
		assert_eq!(entries[0].tooltip.as_deref(), Some(&b"first"[..]));
		let hit = spot_check(&map, 7, 7).expect("an entry at (7, 7)");
		assert_eq!((hit.index, hit.id, hit.detail), (1, 6, 2));
		let hit = spot_check(&map, 2, 2).expect("an entry at (2, 2)");
		assert_eq!((hit.index, hit.rect.right, hit.rect.bottom), (0, 10, 10));
		assert!(spot_check(&map, 15, 15).is_none());
		map.destruct(None, &mut NoSink);
		assert_eq!((map.count, map.capacity), (0, 0));
		assert!(map.entries.is_none());
	}
}

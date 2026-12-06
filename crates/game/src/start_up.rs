//! The scenario's start-up.

use civ3_base::literals::source::{str_map_zoom, str_no_sound};

use crate::biq::flavor::Flavors;
use crate::id_list::{IdList, IdSlot, ListItem};
use crate::install;
use crate::player::Player;
use crate::prefs;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};
use crate::unit::{TileUnitSlot, TileUnits};

// The slots each list by id starts with.
const list_capacity: i32 = 100;
// The key that, held at start-up, leaves the sound off (Win32's VK_SHIFT).
const vk_shift: u32 = 0x10;

/// A list by id made anew as the start-up inlines it: its old slots, with
/// their objects handed to the deferred deletion (id_list_clear's 1),
/// freed, then 100 new ones, none in use and none free. The static
/// constructors leave each list without slots (0x00537c14 and the others),
/// and nothing else runs before the start-up, which runs once, so the old
/// ones are never there.
fn make_anew<H: ListItem>(gs: &mut GameState, list: fn(&mut GameState) -> &mut IdList<H>) {
	let mut l = std::mem::take(list(gs));
	if l.slots.is_some() {
		l.clear(&mut gs.deferred_deletions, true);
		l.slots = None;
	}
	l.capacity = list_capacity;
	l.slots = Some(vec![IdSlot::EMPTY; list_capacity as usize]);
	l.free_head = -1;
	l.free_count = 0;
	l.last = -1;
	let capacity = l.capacity as usize;
	if let Some(slots) = l.slots.as_mut() {
		for slot in slots.iter_mut().take(capacity) {
			slot.next_free = -1;
			slot.item = None;
		}
	}
	*list(gs) = l;
}

impl TileUnits {
	/// The tiles' units emptied (0x004c9290): no free slot and none in use, each
	/// slot with no next and no unit, to its capacity.
	pub fn reset(&mut self) {
		self.free_head = -1;
		self.free_count = 0;
		self.last = -1;
		let capacity = self.capacity.max(0) as usize;
		if let Some(slots) = self.slots.as_mut() {
			for slot in slots.iter_mut().take(capacity) {
				slot.next = -1;
				slot.unit = 0;
			}
		}
	}
}

impl Scenario {
	/// The start-up (0x004c8da0): the start-up's folders, language, labels and
	/// fonts (startup_init), and true where that failed; else the preferences'
	/// new-game setup and MapZoom, the sound set up unless Shift is held or the
	/// preferences' NoSound is set, the screens' start-up and the map's
	/// renderer over the screen; the lists by id of the units, the tiles'
	/// units, the cities, colonies, airbases and radar towers made anew of 100
	/// empty slots each, the outposts' and the victory locations' by their own
	/// reset; what the advisors say; each player's index; and the flavours'
	/// reset. False.
	pub fn start_up(cx: &mut Cx<'_>) -> bool {
		if install::startup_init(cx) {
			return true;
		}
		prefs::read_setup(cx, 0);
		cx.gs.scenario.map_zoomed = u8::from(prefs::read_int(cx, str_map_zoom.get(), 0, 0) != 0);
		if !cx.ui.is_key_down(cx.gs, cx.es, vk_shift)
			&& prefs::read_int(cx, str_no_sound.get(), 0, 0) == 0
		{
			// The sound system's kind is written through its address, which
			// the call is lent as a copy and gives back.
			let mut system = cx.gs.sound_system;
			cx.ui.sound_set_up(cx.gs, cx.es, &mut system);
			cx.gs.sound_system = system;
		}
		cx.ui.start_up_screens(cx.gs, cx.es);
		make_anew(cx.gs, |gs| &mut gs.unit_list.0);
		// The tiles' units, whose slots hold values rather than objects.
		let tile_units = &mut cx.gs.tile_units;
		tile_units.capacity = list_capacity;
		tile_units.no_unit = -1;
		tile_units.slots = Some(vec![TileUnitSlot::default(); list_capacity as usize]);
		tile_units.reset();
		make_anew(cx.gs, |gs| &mut gs.city_list.0);
		make_anew(cx.gs, |gs| &mut gs.colony_list.0);
		make_anew(cx.gs, |gs| &mut gs.airbase_list.0);
		make_anew(cx.gs, |gs| &mut gs.radar_tower_list.0);
		let GameState {
			outpost_list,
			victory_location_list,
			deferred_deletions,
			..
		} = &mut *cx.gs;
		outpost_list.reset(deferred_deletions, list_capacity);
		victory_location_list.reset(deferred_deletions, list_capacity);
		cx.ui.start_up_advisor_words();
		for p in 0..Player::count {
			cx.gs.players[p as usize].id = p as i32;
		}
		Flavors::reset(cx);
		false
	}
}

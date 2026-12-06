//! The main screen's tiles to redraw, the bounds of the tiles changed, and
//! the list of tiles to redraw with its insert (an MSVC 6 vector of the
//! places' x and y words).

use crate::main_screen::{MainScreen, MapRedrawList};
use crate::map_view::Point16;

impl MainScreen {
	/// The bounds of the tiles changed extended to (x, y): each bound
	/// becomes x or y where it is -1 (none yet), else the lesser or the
	/// greater.
	pub fn extend_dirty(&mut self, x: i32, y: i32) {
		let area = &mut self.dirty_area;
		let mut extend = |k: usize, v: i32, least: bool| {
			let now = area[k];
			area[k] = if now == -1 {
				v
			} else if least {
				if v < now { v } else { now }
			} else if v > now {
				v
			} else {
				now
			};
		};
		extend(0, x, true);
		extend(1, x, false);
		extend(2, y, true);
		extend(3, y, false);
	}

	/// The tile at (x, y) added last to its list to redraw (map_list), its
	/// place's words cut from x and y.
	pub fn redraw_tile(&mut self, x: i32, y: i32) {
		let value = Point16 {
			x: x as u16,
			y: y as u16,
		};
		let at = self.map_list.places.len();
		place_vector_insert(&mut self.map_list, at, 1, value);
	}
}

/// The list's insert (MSVC's vector::insert(position, n, value) of its
/// 4-byte places): n copies of `value` before the place at `position`. The
/// list keeps no room past its last place, which nothing reads, so its
/// growth (to its size plus the larger of its size and n) and the old
/// places' destruction (-1 words) as their block is deleted leave nothing
/// that is read.
pub fn place_vector_insert(vector: &mut MapRedrawList, position: usize, n: u32, value: Point16) {
	let places = &mut vector.places;
	places.splice(position..position, std::iter::repeat_n(value, n as usize));
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::main::main_screen_ends::map_list_destroy_range;
	use crate::state::InterfaceState;
	use civ3_engine::state::EngineState;

	#[test]
	fn dirty_area_grows_from_none() {
		let mut es = Box::new(EngineState::new());
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let id = ui.main_screen.id;
		let s = ui.windows.part_mut::<MainScreen>(id);
		s.dirty_area = [-1; 4];
		s.extend_dirty(5, 7);
		assert_eq!(s.dirty_area, [5, 5, 7, 7]);
		s.extend_dirty(3, 9);
		assert_eq!(s.dirty_area, [3, 5, 7, 9]);
		s.extend_dirty(8, 1);
		assert_eq!(s.dirty_area, [3, 8, 1, 9]);
		s.redraw_tile(-1, 0x12345);
		assert_eq!(
			s.map_list.places,
			vec![Point16 {
				x: 0xffff,
				y: 0x2345
			}]
		);
	}

	#[test]
	fn insert_keeps_order() {
		let mut list = MapRedrawList::default();
		let p = |x: u16, y: u16| Point16 { x, y };
		place_vector_insert(&mut list, 0, 1, p(1, 1));
		place_vector_insert(&mut list, 1, 2, p(2, 2));
		place_vector_insert(&mut list, 1, 1, p(3, 3));
		assert_eq!(list.places, vec![p(1, 1), p(3, 3), p(2, 2), p(2, 2)]);
		map_list_destroy_range(&mut list.places[1..3]);
		assert_eq!(list.places[1], p(0xffff, 0xffff));
		assert_eq!(list.places[3], p(2, 2));
	}
}

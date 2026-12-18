//! The main screen's tiles to redraw: the bounds of the tiles changed, and
//! the list of tiles to redraw (an MSVC 6 vector of the places' x and y
//! words).

use crate::main_screen::Console;
use crate::map_view::Point16;

impl Console {
	/// The bounds of the tiles changed extended to (x, y): each bound
	/// becomes x or y where it is -1 (none yet), else the lesser or the
	/// greater.
	pub fn extend_dirty(&mut self, x: i32, y: i32) {
		let extend = |now: i32, v: i32, keep: fn(i32, i32) -> i32| {
			if now == -1 { v } else { keep(now, v) }
		};
		let area = &mut self.dirty_area;
		area[0] = extend(area[0], x, i32::min);
		area[1] = extend(area[1], x, i32::max);
		area[2] = extend(area[2], y, i32::min);
		area[3] = extend(area[3], y, i32::max);
	}

	/// The tile at (x, y) added last to its list to redraw (map_list), its
	/// place's words cut from x and y. The list keeps no room past its last
	/// place, which nothing reads.
	pub fn redraw_tile(&mut self, x: i32, y: i32) {
		self.map_list.places.push(Point16 {
			x: x as u16,
			y: y as u16,
		});
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::state::InterfaceState;
	use civ3_engine::state::EngineState;

	#[test]
	fn dirty_area_grows_from_none() {
		let mut es = Box::new(EngineState::new());
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let id = ui.console.id;
		let console = ui.windows.part_mut::<Console>(id);
		console.dirty_area = [-1; 4];
		console.extend_dirty(5, 7);
		assert_eq!(console.dirty_area, [5, 5, 7, 7]);
		console.extend_dirty(3, 9);
		assert_eq!(console.dirty_area, [3, 5, 7, 9]);
		console.extend_dirty(8, 1);
		assert_eq!(console.dirty_area, [3, 8, 1, 9]);
		console.redraw_tile(-1, 0x12345);
		assert_eq!(
			console.map_list.places,
			vec![Point16 {
				x: 0xffff,
				y: 0x2345
			}]
		);
	}
}

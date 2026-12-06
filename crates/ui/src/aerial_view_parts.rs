//! What the City View's files share (`crate::aerial_view`): the lookups of
//! a building's art that its code repeats, and the tables of the image that
//! its plan reads (`crate::state`'s inline readers of the interface's
//! aerial view tables, which only these files call).

use civ3_game::state::{GameState, player};

use crate::aerial_view::AerialView;
use crate::state::InterfaceState;

/// The scenario's building that has the original game's building `art`'s
/// picture (`AerialView::building_of`).
pub fn building_of(gs: &GameState, view: &AerialView, art: i32) -> i32 {
	view.building_of(gs, art)
}

/// Whether the city has the art slot `b` (`AerialView::city_has`).
pub fn city_has(gs: &GameState, view: &AerialView, b: i32) -> bool {
	view.city_has(gs, b)
}

pub fn has_art(gs: &GameState, view: &AerialView, art: i32) -> bool {
	city_has(gs, view, building_of(gs, view, art))
}

/// The city's owner's era.
pub fn owner_era(gs: &GameState, view: &AerialView) -> i32 {
	let city = view.city.expect("the view's city");
	player(gs, u32::from(gs.cities[city].owner)).era
}

/// The layouts' table: by layout, row and column, what stands on a lot (a
/// building's index or an `AerialView` lot code). Indices past a row's end
/// run on into the next row, as the original's do (a lot's right neighbour
/// of the last column is the next row's first). The last layout's
/// neighbours continue through the zero word at 0x00683bac into the art
/// shapes; the layers precede the first layout.
pub fn lot(ui: &InterfaceState, layout: i32, row: i32, column: i32) -> i32 {
	let i = (layout * AerialView::rows + row) * AerialView::columns + column;
	let count = ui.aerial_view_lots.len() as i32;
	if i >= count {
		return if i == count {
			0
		} else {
			ui.aerial_view_art_shapes[(i - count - 1) as usize]
		};
	}
	if i < 0 {
		return if i == -1 {
			0
		} else {
			ui.aerial_view_lot_layers[(ui.aerial_view_lot_layers.len() as i32 + i + 1) as usize]
		};
	}
	ui.aerial_view_lots[i as usize]
}

/// `lot` of the view's plan.
pub fn view_lot(ui: &InterfaceState, view: &AerialView, row: i32, column: i32) -> i32 {
	lot(ui, view.layout, row, column)
}

/// The pass (0 to 2) that draws a lot, by row and column of every layout.
pub fn lot_layer(ui: &InterfaceState, row: i32, column: i32) -> i32 {
	ui.aerial_view_lot_layers[(row * AerialView::columns + column) as usize]
}

/// A corner's place on the screen, by row and column of the roads' grid
/// (14 rows of 18), which is a lot's too: a lot is drawn at its top left
/// corner's place.
pub fn corner_x(ui: &InterfaceState, row: i32, column: i32) -> i32 {
	ui.aerial_view_corner_x[(row * 18 + column) as usize]
}

pub fn corner_y(ui: &InterfaceState, row: i32, column: i32) -> i32 {
	ui.aerial_view_corner_y[(row * 18 + column) as usize]
}

/// The shape of a building's art (`AerialView::building_art`'s: -0xb to
/// 0x4e, the table's first entries lying before it, in the layouts'): the
/// lots it takes from its own, 0 the lot alone, 1 and 2 one and two more
/// across, 3 one more down, 4 two by two, 5 two more down. Art -11 through
/// -2 selects one of the layouts' final ten lots.
///
/// `building_art` gives a building's own index where its key is the one its
/// index names among the original game's, which for an index past them
/// (0x4f on, whose key is BLDG_Empty's) is past the shapes; such a
/// building's shape is the lot alone, where the original reads past the
/// table.
pub fn shape_of_art(ui: &InterfaceState, art: i32) -> i32 {
	if art < 0 {
		return if art == -1 {
			0
		} else {
			ui.aerial_view_lots[(ui.aerial_view_lots.len() as i32 + art + 1) as usize]
		};
	}
	ui.aerial_view_art_shapes
		.get(art as usize)
		.copied()
		.unwrap_or(0)
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::state::InterfaceState;
	use civ3_engine::state::EngineState;

	#[test]
	fn the_tables_run_on() {
		let mut es = EngineState::new();
		let ui = InterfaceState::new(&mut es);
		// A lot's right neighbour of the last column is the next row's first.
		assert_eq!(lot(&ui, 0, 4, 17), lot(&ui, 0, 5, 0));
		// Past the last layout: the zero word, then the art shapes.
		assert_eq!(lot(&ui, 2, 13, 0), 0);
		assert_eq!(lot(&ui, 2, 13, 1), ui.aerial_view_art_shapes[0]);
		// Before the first: the zero word, then the layers' last.
		assert_eq!(lot(&ui, 0, 0, -1), 0);
		assert_eq!(lot(&ui, 0, 0, -2), ui.aerial_view_lot_layers[220]);
		// The shapes of the negative arts are the layouts' last lots.
		assert_eq!(shape_of_art(&ui, -1), 0);
		assert_eq!(shape_of_art(&ui, -2), ui.aerial_view_lots[662]);
		assert_eq!(shape_of_art(&ui, 0), 2);
		assert_eq!(shape_of_art(&ui, 0x4e), 0);
	}
}

//! The military advisor's unit rows, an MSVC 6 vector's operations
//! (0x00576db0 to 0x005778e0).

use civ3_game::int_vector::unit_rows_out_of_range;
use civ3_game::state::GameState;

use crate::advisor_military::{UnitRow, UnitRows};

/// A list's rows made anew: a blank one per unit type, none listed.
pub fn unit_rows_reset(gs: &GameState, rows: &mut UnitRows) {
	rows.row_count = 0;
	rows.player = None;
	rows.rows = vec![UnitRow::default(); gs.scenario.unit_type_count as u32 as usize];
	rows.listed = false;
}

/// Its row `i`, after the range error for one past its rows (the vector's
/// checked subscript), which ends the game.
pub fn unit_rows_at(rows: &mut UnitRows, i: u32) -> &mut UnitRow {
	if rows.rows.len() <= i as usize {
		unit_rows_out_of_range();
	}
	&mut rows.rows[i as usize]
}

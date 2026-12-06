//! The military advisor's unit rows, an MSVC 6 vector's operations
//! (0x00576db0 to 0x005778e0).

use civ3_game::int_vector::unit_rows_out_of_range;
use civ3_game::state::GameState;

use crate::advisor_military::{UnitRow, UnitRows};

/// A list's rows made anew: a blank one per unit type, none listed.
pub fn unit_rows_reset(gs: &GameState, rows: &mut UnitRows) {
	rows.row_count = 0;
	rows.player = -1;
	rows.rows = vec![UnitRow::default(); gs.scenario.unit_type_count as u32 as usize];
	rows.listed = 0;
}

/// Its row `i`, after the range error for one past its rows (the vector's
/// checked subscript), which ends the game.
pub fn unit_rows_at(rows: &mut UnitRows, i: u32) -> &mut UnitRow {
	if rows.rows.len() <= i as usize {
		unit_rows_out_of_range();
	}
	&mut rows.rows[i as usize]
}

#[cfg(test)]
mod tests {
	use civ3_engine::state::EngineState;
	use civ3_game::state::GameState;

	use super::*;

	/// A list made anew: a blank row per unit type, of no type, none
	/// listed, and no player.
	#[test]
	fn reset_makes_a_blank_row_per_type() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		gs.scenario.unit_type_count = 3;
		let mut rows = UnitRows {
			rows: vec![UnitRow {
				units: vec![1, 2],
				count: 2,
				r#type: 5,
				listed: 1,
			}],
			listed: 1,
			row_count: 1,
			player: 4,
		};
		unit_rows_reset(&gs, &mut rows);
		assert_eq!((rows.listed, rows.row_count, rows.player), (0, 0, -1));
		assert_eq!(rows.rows.len(), 3);
		for row in &rows.rows {
			assert!(row.units.is_empty());
			assert_eq!((row.count, row.r#type, row.listed), (0, -1, 0));
		}
		unit_rows_at(&mut rows, 2).count = 7;
		assert_eq!(rows.rows[2].count, 7);
	}
}

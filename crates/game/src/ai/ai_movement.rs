//! What the AI's unit moves share: the test of a unit type's strategies,
//! and the turns a path takes a unit.

use civ3_base::x86::{bit, checked_div};

use crate::game::clamp_int;
use crate::state::{GameState, scenario};
use crate::unit::{Unit, UnitRef};

/// Whether a unit type has AI strategy `s`.
pub fn strategy(gs: &GameState, r#type: i32, s: i32) -> bool {
	scenario::unit_type(gs, r#type).ai_strategies & bit(s) != 0
}

/// The turns a path of `length` move points takes the unit, as the AI's
/// searches count them: none for none, else by its moves left this turn.
/// `function` names the search for a zero divisor's fault.
pub(crate) fn path_turns(gs: &GameState, u: UnitRef, length: i32, function: &str) -> i32 {
	if length < 1 {
		return 0;
	}
	let used = gs.units[u].moves_used;
	let left = clamp_int(Unit::max_move_points(gs, u) - used, 0, 9999);
	let spent = Unit::max_move_points(gs, u) - left;
	checked_div(spent - 1 + length, Unit::max_move_points(gs, u), function) + 1
}

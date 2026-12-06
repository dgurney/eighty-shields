//! The AI's unit moves' test of a unit type's strategies.

use civ3_base::x86::bit;

use crate::state::{GameState, scenario};

/// Whether a unit type has AI strategy `s`.
pub fn strategy(gs: &GameState, r#type: i32, s: i32) -> bool {
	scenario::unit_type(gs, r#type).ai_strategies & bit(s) != 0
}

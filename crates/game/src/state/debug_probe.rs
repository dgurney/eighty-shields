//! What the debug overlay reads of the game, and its one write. The
//! application's `civ3_window::Game` answers `overlay_info` and
//! `set_debug_mode` with these.

use crate::state::GameState;

/// What the overlay shows of the game (the platform's GameInfo).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct GameInfo {
	pub turn: i32,
	pub debug_bits: u32,
}

pub fn read(gs: &GameState) -> GameInfo {
	GameInfo {
		turn: gs.game.turn,
		debug_bits: gs.game.debug_bits,
	}
}

/// The toggle sets or clears 4 (debug mode) and 8 (see everything)
/// together; multiplayer clears them at its next test.
pub fn set_debug_mode(gs: &mut GameState, on: bool) {
	let bits = gs.game.debug_bits;
	gs.game.debug_bits = if on { bits | 0xc } else { bits & !0xc };
}

#[cfg(test)]
mod tests {
	use civ3_engine::state::EngineState;

	use super::*;

	#[test]
	fn the_toggle_sets_and_clears_both_bits() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		gs.game.turn = 42;
		gs.game.debug_bits = 0x31;
		set_debug_mode(&mut gs, true);
		assert_eq!(
			read(&gs),
			GameInfo {
				turn: 42,
				debug_bits: 0x3d
			}
		);
		gs.game.debug_bits = 0xff;
		set_debug_mode(&mut gs, false);
		assert_eq!(read(&gs).debug_bits, 0xf3);
	}
}

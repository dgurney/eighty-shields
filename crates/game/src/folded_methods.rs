//! The folded methods' function that the rules' crate takes: a civilization's
//! adjective, a slot of the civilizations' vtable. The others are the
//! engine's (`civ3_engine::game::folded_methods`) and the interface's.

use crate::biq::civilization::GameRace;

/// The civilization's adjective, the slot's address of its field at 0x74.
pub fn race_adjective(civilization: &GameRace) -> &[u8] {
	civilization.adjective.view()
}

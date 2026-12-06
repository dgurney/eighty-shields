//! The folded methods' function that the rules' crate takes: a civilization's
//! adjective, a slot of the civilizations' vtable. The others are the
//! engine's (`civ3_engine::game::folded_methods`) and the interface's.

use crate::biq::civilization::Civilization;

/// The civilization's adjective, the slot's address of its field at 0x74.
pub fn method_address_of_0x74(civilization: &Civilization) -> &[u8] {
	civilization.adjective.view()
}

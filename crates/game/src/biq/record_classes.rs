//! The scenario's records' and the game's other objects' classes: each
//! class's identity is its `vtable` field, which its constructors write
//! (race_vtable 0x0066545c, game_race_vtable 0x0066ea24,
//! government_type_vtable 0x00665454, rules_vtable 0x0066a650, game_flavor_vtable
//! 0x0066c900, target_finder_vtable 0x0066c8f8, path_manager_vtable
//! 0x0066e280), and the methods called through it, each the function its
//! vtable's slot holds.

use crate::biq::civilization::GameRace;

impl GameRace {
	/// Its adjective, in place: both classes' slot, a function folded with
	/// others that give the address at 0x74 (race_adjective).
	pub fn adjective(&self) -> &[u8] {
		self.adjective.view()
	}
}

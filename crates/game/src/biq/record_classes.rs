//! The scenario's records' and the game's other objects' classes: each
//! class's identity is its `vtable` field, which its constructors write
//! (civilization_base_vtable 0x0066545c, civilization_vtable 0x0066ea24,
//! government_vtable 0x00665454, rules_vtable 0x0066a650, flavors_vtable
//! 0x0066c900, path_finder_vtable 0x0066c8f8, trade_net_vtable
//! 0x0066e280), and the methods called through it, each the function its
//! vtable's slot holds.

use crate::biq::civilization::Civilization;

impl Civilization {
	/// Its adjective, in place: both classes' slot, a function folded with
	/// others that give the address at 0x74 (method_address_of_0x74).
	pub fn get_adjective(&self) -> &[u8] {
		self.adjective.view()
	}
}

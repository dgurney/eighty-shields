//! The engine's sprites', FLC players', palettes' and FLCs' classes
//! (their vtables are their `vtable` fields: sprite_vtable 0x0066544c,
//! flc_player_vtable 0x00665450, palette_vtable 0x006711c8, flc_vtable
//! 0x0066a634) and the slots called through them.

use crate::flc::Sprite;
use crate::state::EngineState;

impl Sprite {
	/// sprite_vtable's slot 1: the vector deleting destructor.
	pub fn delete_with(&mut self, es: &mut EngineState, flags: u32) {
		self.vector_deleting_destructor(es, flags);
	}
}

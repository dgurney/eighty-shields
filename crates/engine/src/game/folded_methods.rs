//! The game's folded methods: one-line bodies that the linker gave one copy
//! each, which the vtables of many classes share and some callers call
//! directly (the int vectors' destroy of a range). Each name says what the
//! code does, whoever's slot it fills; `_N` is the count of stack arguments
//! it pops. The engine's own copies are in `audio_helpers`. A
//! civilization's adjective, a form's network poll, a slot's presence and a
//! form of its surface are the rules' and the interface's.

use crate::animation::UnitTypeArt;
use crate::flc::PaletteRef;
use crate::pcx::{Surface, SurfaceOwner};
use crate::state::EngineState;

// The empty bodies leave eax as they find it.
/// The art's palette (its +8).
pub fn method_dword_at_8(art: &UnitTypeArt) -> Option<PaletteRef> {
	art.palette
}

impl Surface {
	/// Slot 0's body (`Surface::make`): `init` with a kind of 0.
	pub fn slot_init(
		&mut self,
		owner: &mut dyn SurfaceOwner,
		width: u32,
		height: u32,
		bits: u32,
		flags: u32,
	) -> u32 {
		self.init(owner, width, height, bits, flags, 0)
	}

	/// Slot 2 (`release`, which graphsy's Shutdown calls on the screen):
	/// `release_surface`.
	pub fn release(&mut self, es: &mut EngineState) -> u32 {
		self.release_surface(es)
	}
}

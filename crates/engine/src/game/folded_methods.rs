//! The game's folded methods: one-line bodies that the linker gave one copy
//! each, which the vtables of many classes share and some callers call
//! directly (the int vectors' destroy of a range). Each name says what the
//! code does, whoever's slot it fills; `_N` is the count of stack arguments
//! it pops. The engine's own copies are in `audio_helpers`. A
//! civilization's adjective, a form's network poll, a slot's presence and a
//! form of its surface are the rules' and the interface's.

use crate::animation::UnitTypeArt;
use crate::flc::Civ3PaletteRef;
use crate::pcx::{Buffer, BufferOwner};
use crate::state::EngineState;

// The empty bodies leave eax as they find it.
/// The art's palette (its +8).
pub fn art_palette(art: &UnitTypeArt) -> Option<Civ3PaletteRef> {
	art.palette
}

impl Buffer {
	/// Slot 0's body (`Buffer::make`): `init` with a kind of 0.
	pub fn init_buffer(
		&mut self,
		owner: &mut dyn BufferOwner,
		width: u32,
		height: u32,
		bits: u32,
		flags: u32,
	) -> u32 {
		self.init(owner, width, height, bits, flags, 0)
	}

	/// Slot 2. At shutdown the graphics system calls this on the screen
	/// buffer to release its resources.
	pub fn close_buffer(&mut self, es: &mut EngineState) -> u32 {
		self.close(es)
	}
}

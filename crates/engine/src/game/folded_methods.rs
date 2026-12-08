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
use crate::timer::Word;

// The empty bodies leave eax as they find it.
pub fn method_noop_1(_unused_0: Word) {}

pub fn method_noop_2(_unused_0: Word, _unused_1: Word) {}

pub fn method_noop_3(_unused_0: Word, _unused_1: Word, _unused_2: Word) {}

pub fn method_zero_1(_unused_0: Word) -> u32 {
	0
}

pub fn method_zero_2(_unused_0: Word, _unused_1: Word) -> u32 {
	0
}

pub fn method_zero_3(_unused_0: Word, _unused_1: Word, _unused_2: Word) -> u32 {
	0
}

pub fn method_zero_4(_unused_0: Word, _unused_1: Word, _unused_2: Word, _unused_3: Word) -> u32 {
	0
}

pub fn method_one() -> u32 {
	1
}

/// The same body again, which the linker kept apart (the timer slots,
/// 0x118, of the credits' and two other screens' vtables).
pub fn method_one_second() -> u32 {
	1
}

pub fn method_one_2(_unused_0: Word, _unused_1: Word) -> u32 {
	1
}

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
		self.init(owner, width, height, bits, flags, 0, 0)
	}

	/// Slot 2 (`release`, which graphsy's Shutdown calls on the screen):
	/// `release_surface`.
	pub fn release(&mut self, es: &mut EngineState) -> u32 {
		self.release_surface(es)
	}
}

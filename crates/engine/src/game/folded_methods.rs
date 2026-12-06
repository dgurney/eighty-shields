//! The game's folded methods: one-line bodies that the linker gave one copy
//! each, which the vtables of many classes share and some callers call
//! directly (the int vectors' destroy of a range). Each name says what the
//! code does, whoever's slot it fills; `_N` is the count of stack arguments
//! it pops. The engine's own copies are in `audio_helpers`. A
//! civilization's adjective, a form's network poll, a slot's presence and a
//! form of its surface are the rules' and the interface's.

use crate::animation::UnitTypeArt;
use crate::audio::{SoundProxy, SoundRef};
use crate::flc::PaletteRef;
use crate::pcx::{Surface, SurfaceOwner};
use crate::state::EngineState;
use crate::timer::Word;

// The empty bodies leave eax as they find it.
pub fn method_noop_1(unused_0: Word) {}

pub fn method_noop_2(unused_0: Word, unused_1: Word) {}

pub fn method_noop_3(unused_0: Word, unused_1: Word, unused_2: Word) {}

pub fn method_zero_1(unused_0: Word) -> u32 {
	0
}

pub fn method_zero_2(unused_0: Word, unused_1: Word) -> u32 {
	0
}

pub fn method_zero_3(unused_0: Word, unused_1: Word, unused_2: Word) -> u32 {
	0
}

pub fn method_zero_4(unused_0: Word, unused_1: Word, unused_2: Word, unused_3: Word) -> u32 {
	0
}

pub fn method_zero_7(
	unused_0: Word,
	unused_1: Word,
	unused_2: Word,
	unused_3: Word,
	unused_4: Word,
	unused_5: Word,
	unused_6: Word,
) -> u32 {
	0
}

pub fn method_0x18_4(unused_0: Word, unused_1: Word, unused_2: Word, unused_3: Word) -> u32 {
	0x18
}

pub fn method_one() -> u32 {
	1
}

/// The same body again, which the linker kept apart (the timer slots,
/// 0x118, of the credits' and two other screens' vtables).
pub fn method_one_second() -> u32 {
	1
}

pub fn method_one_2(unused_0: Word, unused_1: Word) -> u32 {
	1
}

/// The art's INI path (its +4).
pub fn method_dword_at_4(art: &UnitTypeArt) -> Option<&[u8]> {
	art.path.as_deref()
}

/// The art's palette (its +8).
pub fn method_dword_at_8(art: &UnitTypeArt) -> Option<PaletteRef> {
	art.palette
}

/// The sound's previous loaded sound (its +0x48).
pub fn method_dword_at_0x48(sound: &SoundProxy) -> Option<SoundRef> {
	sound.previous
}

/// The sound's next loaded sound (its +0x4c).
pub fn method_dword_at_0x4c(sound: &SoundProxy) -> Option<SoundRef> {
	sound.next
}

pub fn method_dword_at_0x20_1(art: &UnitTypeArt, unused: u32) -> u32 {
	art.unknown_20
}

pub fn method_dword_at_0x24_1(art: &UnitTypeArt, unused: u32) -> u32 {
	art.unknown_24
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

	/// Slot 1: `create`.
	pub fn slot_create(
		&mut self,
		owner: &mut dyn SurfaceOwner,
		width: u32,
		height: u32,
		bits: u32,
	) -> u32 {
		self.create(owner, width, height, bits)
	}

	/// Slot 2 (`release`, which graphsy's Shutdown calls on the screen):
	/// `release_surface`.
	pub fn release(&mut self, es: &mut EngineState) -> u32 {
		self.release_surface(es)
	}
}

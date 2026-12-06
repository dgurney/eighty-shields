//! The animations' and the units' art's classes (their vtables are their
//! `vtable` fields) and the slots called through their vtables.

use civ3_base::diagnostics::vtable_purecall_trap;

use crate::animation::{Animation, AnimationBase, AnimationInfo, UnitTypeArtRef};
use crate::game::folded_methods::method_dword_at_4;
use crate::state::EngineState;

impl AnimationBase {
	/// The base's slot 1, update: the engine's function that answers 0
	/// (engine_zero_argument).
	pub fn update(animation: &mut Animation, unused: u32) -> u32 {
		0
	}
}

impl AnimationInfo {
	/// animation_info_vtable's slot 0x8, pure.
	pub fn read_ini(es: &mut EngineState, art: UnitTypeArtRef, path: &[u8], flags: u32) -> u32 {
		vtable_purecall_trap("animation_info_vtable", 0x8, "_purecall")
	}

	/// The INI's path: the slot is a function folded with others that give
	/// the dword at 4 (method_dword_at_4).
	pub fn ini_path(es: &EngineState, art: UnitTypeArtRef) -> Option<&[u8]> {
		method_dword_at_4(&es.unit_type_arts[art])
	}
}

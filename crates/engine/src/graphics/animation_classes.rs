//! The animations' and the units' art's classes (their vtables are their
//! `vtable` fields) and the slots called through their vtables.

use crate::animation::{AnimationInfo, UnitTypeArtRef};
use crate::state::EngineState;

impl AnimationInfo {
	/// The INI's path: the slot is a function folded with others that give
	/// the dword at 4.
	pub fn file_name(es: &EngineState, art: UnitTypeArtRef) -> Option<&[u8]> {
		es.unit_type_arts[art].path.as_deref()
	}
}

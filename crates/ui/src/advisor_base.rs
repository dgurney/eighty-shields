//! The advisors' screens' base class, with the fading advisor's word box.

use civ3_base::Fields;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::Form;
use crate::windows::{ClassId, WindowClass, Windows};

/// `civ3::Advisor` (vtable advisor_vtable, 0x0066bd60; its surface's
/// advisor_part_vtable, 0x0066bd4c), 0x5b8 bytes: the advisors' screens'
/// base, whose word box fades.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct Advisor {
	#[hash(skip)]
	pub form: Form,
	/// 0x574, the time of the last fade step
	pub faded_at: u32,
	/// 0x578, the text's brightness (steps of 0x33, up to 0xff)
	pub fade: i32,
	/// 0x57c, set 5s after speaking
	pub fading: u8,
	/// 0x580, which nothing points at or draws
	#[hash(skip)]
	pub sprite: Sprite,
	/// 0x5ac, the time of the last line spoken
	pub said_at: u32,
	/// 0x5b0
	pub unknown_5b0: u32,
	/// 0x5b4, 0 over the word box, -1 after leaving it
	pub mouse_away: i32,
}

impl Advisor {
	pub const size: u32 = 0x5b8;
	/// The vtable slot returning the advisor's index (6 for none).
	pub const kind_slot: u32 = 0x170;
}

impl WindowClass for Advisor {
	const CLASS: ClassId = ClassId::Advisor;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: Form::zeroed(windows, es),
			..Self::default()
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.form.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(Advisor::LAYOUT.size, Advisor::size);
		for (path, at) in [
			("faded_at", 0x574),
			("fade", 0x578),
			("fading", 0x57c),
			("sprite", 0x580),
			("said_at", 0x5ac),
			("unknown_5b0", 0x5b0),
			("mouse_away", 0x5b4),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&Advisor::LAYOUT, path),
				at,
				"{path}"
			);
		}
		assert_eq!(original_offset!(Advisor, "mouse_away"), 0x5b4);
	}
}

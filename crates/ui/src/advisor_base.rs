//! The advisors' screens' base class, with the fading advisor's word box.

use civ3_base::Fields;
use civ3_engine::flc::Sprite;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::GraphicWindow;
use crate::windows::{ClassId, WindowClass, Windows};

/// `AdvisorChild` (vtable advisor_child_vtable, 0x0066bd60; its surface's
/// advisor_child_part_vtable, 0x0066bd4c), 0x5b8 bytes: the advisors' screens'
/// base, whose word box fades.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct AdvisorChild {
	#[hash(skip)]
	pub form: GraphicWindow,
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
	/// 0x5b0, untouched between the speech timer and the mouse state.
	pub reserved: u32,
	/// 0x5b4, 0 over the word box, -1 after leaving it
	pub mouse_away: i32,
}

impl AdvisorChild {
	pub const SIZE: u32 = 0x5b8;
	/// The vtable slot returning the advisor's index (6 for none).
	pub const KIND_SLOT: u32 = 0x170;
}

impl WindowClass for AdvisorChild {
	const CLASS: ClassId = ClassId::AdvisorChild;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			form: GraphicWindow::zeroed(windows, es),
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

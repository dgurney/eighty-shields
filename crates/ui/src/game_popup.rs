//! The game popups' classes: the tutorial's popup, the notice popup and the
//! network game's waiting popup.

use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_engine::timer::EngineTimer;

use crate::popup::GamePopup;
use crate::windows::{ClassId, WindowClass, Windows};

/// `civ3::TutorialPopup` (vtable tutorial_popup_vtable, 0x0066f910): its base,
/// with no fields of its own.
#[derive(Clone, Debug)]
pub struct TutorialPopup {
	pub game_popup: GamePopup,
}

/// `AdvisorMessagePopup` (vtable advisor_message_popup_vtable, 0x00668a40): a game
/// popup with a timer, which the screens' statics make.
#[derive(Clone, Debug)]
pub struct AdvisorMessagePopup {
	pub game_popup: GamePopup,
	/// 0x26b4
	pub timer: EngineTimer,
	/// 0x26e4
	pub flags: u8,
}

/// `SessionBeginWaitPopup` (vtable session_begin_wait_popup_vtable, 0x00667378): its
/// base, with no fields of its own.
#[derive(Clone, Debug)]
pub struct SessionBeginWaitPopup {
	pub game_popup: GamePopup,
}

impl WindowClass for SessionBeginWaitPopup {
	const CLASS: ClassId = ClassId::SessionBeginWaitPopup;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			game_popup: GamePopup::zeroed(windows, es),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.game_popup.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.game_popup.dropped(es);
	}
}

impl WindowClass for AdvisorMessagePopup {
	const CLASS: ClassId = ClassId::AdvisorMessagePopup;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			game_popup: GamePopup::zeroed(windows, es),
			timer: EngineTimer::default(),
			flags: 0,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.game_popup.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.game_popup.dropped(es);
	}
}

impl WindowClass for TutorialPopup {
	const CLASS: ClassId = ClassId::TutorialPopup;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			game_popup: GamePopup::zeroed(windows, es),
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.game_popup.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.game_popup.dropped(es);
	}
}

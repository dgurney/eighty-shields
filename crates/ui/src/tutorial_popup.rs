//! The tutorial's screen state, the part of its record past the saved
//! counts.

use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::game_popup::TutorialPopup;
use crate::windows::{Embedded, Windows};

/// The tutorial's screen state, the part of the game's tutorial record
/// (TUTR) past its saved counts, from tutorial+0x78 to 0x2784: what its
/// lessons leave set, the city screen's pointers that show, and the
/// lessons' popup. The save's record and the value hash stop before it.
#[derive(Clone, Debug)]
pub struct TutorialScreen {
	/// tutorial+0x78
	pub lesson_state: [u8; 0xc4 - 0x78],
	/// tutorial+0xc4: set while the lesson of the production button, the
	/// shields or the citizens shows [guess: what the city screen
	/// highlights]
	pub showing: [u32; 3],
	/// tutorial+0xd0, its lessons' popup (tutorial_construct, 0x005b05d0)
	pub lesson_popup: Embedded<TutorialPopup>,
}

impl TutorialScreen {
	/// Zero-filled, its popup made.
	pub fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			lesson_state: [0; 0xc4 - 0x78],
			showing: [0; 3],
			lesson_popup: windows.make::<TutorialPopup>(es),
		}
	}

	/// Its popup, which ends with it.
	pub fn embedded(&self, out: &mut Vec<WindowId>) {
		out.push(self.lesson_popup.id);
	}
}

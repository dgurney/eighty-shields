//! The game's menu (Ctrl-M, the menu button), a game popup of its own
//! vtables.

use civ3_base::Fields;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::popup::GamePopup;
use crate::windows::{ClassId, WindowClass, Windows};

/// `civ3::ui::GameMenu` (vtable game_menu_vtable, 0x0066dd80; its surface's
/// game_menu_part_vtable, 0x0066dd6c): a game popup and the menu it shows.
/// Its constructor is the game popup's with its own vtables; its destructor
/// (0x0056c590) the game popup's.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct GameMenu {
	#[hash(skip)]
	pub game_popup: GamePopup,
	/// The menu shown: 0 the map's, 7 the main one.
	pub screen: i32,
	/// The menu's bits: 1 << the main menu's screen where it quit (its Q),
	/// 0x80 kept where Escape is not to act.
	pub flags: u32,
	/// The list's fonts: plain, and its two styles.
	#[hash(skip)]
	pub fonts: [Option<DrawingFontRef>; 3],
}

impl WindowClass for GameMenu {
	const CLASS: ClassId = ClassId::GameMenu;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			game_popup: GamePopup::zeroed(windows, es),
			screen: 0,
			flags: 0,
			fonts: [None; 3],
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.game_popup.embedded(out);
	}
	fn dropped(&self, es: &mut EngineState) {
		self.game_popup.dropped(es);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(original_offset!(GameMenu, "screen"), 0x26b4);
		assert_eq!(original_offset!(GameMenu, "fonts"), 0x26bc);
		assert_eq!(GameMenu::LAYOUT.size, 0x26c8);
	}
}

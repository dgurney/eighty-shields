//! The in-game file browser (used unless conquests.ini sets
//! WindowsFileBox), which navigates by changing the working directory and
//! restores it on close.
//!
//! The browser is not a window: the game's file window holds it by value
//! (`FileWindow::browser`), so its methods take that window's id.

use civ3_base::{Fields, FixedString, Vtable};
use civ3_engine::flc::Sprite;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;

use crate::controls::Button;
use crate::list_box::ListBox;
use crate::text_field::TextField;
use crate::windows::{Embedded, Windows};

/// `civ3::FileBrowserSettings` (the_file_browser_settings), 0x44 bytes: the
/// settings word and the list box's, the text field's, OK's and Cancel's
/// rectangles, which the browser's open keeps.
#[derive(Fields, Clone, Copy, Debug, Default)]
#[save(none)]
pub struct FileBrowserSettings {
	pub flags: u32,
	/// 0x04
	pub list: UiRect,
	pub field: UiRect,
	pub ok: UiRect,
	/// 0x34
	pub cancel: UiRect,
}

/// `civ3::FileBrowser` (vtable file_browser_vtable, 0x00668d78), the file
/// browser's state, 0x34bc bytes.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct FileBrowser {
	pub vtable: Vtable,
	/// 0x004, `FileBrowser` flags (own_icons, files_only)
	pub flags: u32,
	/// 0x008
	#[hash(skip)]
	pub sprite: Sprite,
	/// 0x034, the previous directory, for a rollback
	pub folder: FixedString<0x104>,
	/// 0x138, the directory restored on close (it also holds jackal.txt)
	pub opened_in: FixedString<0x104>,
	/// 0x23c, the selected full path
	pub path: FixedString<0x104>,
	/// 0x340, the selected file's name
	pub name: FixedString<0x104>,
	/// 0x444, the initial file's name
	pub file: FixedString<0x104>,
	/// 0x548, up to 4
	pub extension_count: i32,
	/// 0x54c, `extension_size` bytes each (with the leading '.')
	pub extensions: FixedString<0x14>,
	pub pad1: [u8; 0x565 - 0x560],
	/// 0x565, the initial or remembered directory
	pub start_folder: FixedString<0x104>,
	pub pad2: [u8; 0x66c - 0x669],
	/// 0x66c, `FileBrowser` states
	pub state: i32,
	/// 0x670, the window it is open in (the file window's form)
	#[hash(skip)]
	pub window: Option<WindowId>,
	/// 0x674
	pub list_rect: UiRect,
	/// 0x684
	pub field_rect: UiRect,
	/// 0x694
	#[hash(skip)]
	pub ok_button: Embedded<Button>,
	/// 0xd68
	#[hash(skip)]
	pub cancel_button: Embedded<Button>,
	/// 0x143c
	#[hash(skip)]
	pub field: Embedded<TextField>,
	/// 0x2de0
	#[hash(skip)]
	pub list: Embedded<ListBox>,
	/// 0x34b8, the original's hidden LISTBOX window, which is not made
	pub list_window: u32,
}

impl FileBrowser {
	pub const size: u32 = 0x34bc;
	pub const extension_size: u32 = 5;

	// FileBrowser::Flag
	/// Load the icons from jackal.pcx.
	pub const own_icons: u32 = 0x1;
	/// Hide the folders.
	pub const files_only: u32 = 0x4;

	// FileBrowser::State
	pub const saving: i32 = 100;
	pub const loading: i32 = 200;
	pub const cancelled: i32 = 300;

	// FileBrowser::Control
	pub const ok: i32 = -1;
	pub const cancel: i32 = -2;
	pub const up: i32 = 3;

	/// The browser zero-filled, as its holder's storage is before its
	/// constructor: its buttons, text field and list box made first.
	pub fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		Self {
			vtable: Vtable::NONE,
			flags: 0,
			sprite: Sprite::default(),
			folder: FixedString::new(),
			opened_in: FixedString::new(),
			path: FixedString::new(),
			name: FixedString::new(),
			file: FixedString::new(),
			extension_count: 0,
			extensions: FixedString::new(),
			pad1: [0; 0x565 - 0x560],
			start_folder: FixedString::new(),
			pad2: [0; 0x66c - 0x669],
			state: 0,
			window: None,
			list_rect: UiRect::default(),
			field_rect: UiRect::default(),
			ok_button: windows.make::<Button>(es),
			cancel_button: windows.make::<Button>(es),
			field: windows.make::<TextField>(es),
			list: windows.make::<ListBox>(es),
			list_window: 0,
		}
	}

	/// The windows it holds by value.
	pub fn embedded(&self, out: &mut Vec<WindowId>) {
		out.push(self.ok_button.id);
		out.push(self.cancel_button.id);
		out.push(self.field.id);
		out.push(self.list.id);
	}

	/// The `k`th extension, up to its NUL.
	pub fn extension(&self, k: i32) -> &[u8] {
		let at = (Self::extension_size as i32 * k) as usize;
		civ3_base::text::until_nul(&self.extensions.data()[at..])
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use civ3_base::original_offset;

	#[test]
	fn layouts() {
		assert_eq!(FileBrowserSettings::LAYOUT.size, 0x44);
		assert_eq!(original_offset!(FileBrowserSettings, "list"), 0x04);
		assert_eq!(original_offset!(FileBrowserSettings, "cancel"), 0x34);
		assert_eq!(FileBrowser::LAYOUT.size, FileBrowser::size);
		for (path, at) in [
			("sprite", 0x008),
			("folder", 0x034),
			("opened_in", 0x138),
			("path", 0x23c),
			("name", 0x340),
			("file", 0x444),
			("extension_count", 0x548),
			("extensions", 0x54c),
			("start_folder", 0x565),
			("state", 0x66c),
			("window", 0x670),
			("list_rect", 0x674),
			("field_rect", 0x684),
			("ok_button", 0x694),
			("cancel_button", 0xd68),
			("field", 0x143c),
			("list", 0x2de0),
			("list_window", 0x34b8),
		] {
			assert_eq!(
				civ3_base::layout::offset_of(&FileBrowser::LAYOUT, path),
				at,
				"{path}"
			);
		}
	}
}

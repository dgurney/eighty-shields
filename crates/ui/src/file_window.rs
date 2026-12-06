//! The Save and Load dialogs' form, which hosts the file browser
//! (constructor 0x004a0110).

use civ3_base::{Fields, FixedString};
use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;

use crate::engine::form::Form;
use crate::file_browser::FileBrowser;
use crate::scroll_bar::ScrollBar;
use crate::windows::{ClassId, Embedded, WindowClass, Windows};

/// `civ3::FileWindow` (vtable file_window_vtable, 0x00668c08; its
/// surface's file_window_surface_vtable, 0x00668bf4), 0x4ef0 bytes: its
/// title, its browser and its scroll bar.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct FileWindow {
	#[hash(skip)]
	pub form: Form,
	/// 0x0574
	pub title: FixedString<0x100>,
	/// 0x0674
	pub browser: FileBrowser,
	/// 0x3b30
	#[hash(skip)]
	pub scroll_bar: Embedded<ScrollBar>,
}

impl FileWindow {
	pub const size: u32 = 0x4ef0;
}

impl WindowClass for FileWindow {
	const CLASS: ClassId = ClassId::FileWindow;
	fn zeroed(windows: &mut Windows, es: &mut EngineState) -> Self {
		let browser = FileBrowser::zeroed(windows, es);
		let scroll_bar = windows.make::<ScrollBar>(es);
		Self {
			form: Form::zeroed(windows, es),
			title: FixedString::new(),
			browser,
			scroll_bar,
		}
	}
	fn embedded(&self, out: &mut Vec<WindowId>) {
		self.form.embedded(out);
		self.browser.embedded(out);
		out.push(self.scroll_bar.id);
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
		assert_eq!(FileWindow::LAYOUT.size, FileWindow::size);
		assert_eq!(original_offset!(FileWindow, "title"), 0x574);
		assert_eq!(original_offset!(FileWindow, "browser"), 0x674);
		assert_eq!(original_offset!(FileWindow, "scroll_bar"), 0x3b30);
	}
}

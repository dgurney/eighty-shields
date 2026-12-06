//! The file window as the Save and Load dialogs make it: its caption and
//! its show for a save or a load.

use civ3_engine::regions::WindowId;

use crate::file_browser::FileBrowser;
use crate::file_window::FileWindow;
use crate::state::UiCx;

impl FileWindow {
	/// The window made over the main screen, with its caption: at most 0xff
	/// bytes of the label at `caption` and a NUL, as lstrcpynA copies.
	pub fn create_titled(cx: &mut UiCx<'_>, id: WindowId, caption: u32) {
		FileWindow::create(cx, id);
		let label = civ3_game::state::labels::get(cx.gs, cx.es, caption)
			.unwrap_or_default()
			.to_vec();
		let title = &mut cx.ui.windows.part_mut::<FileWindow>(id).title;
		title.assign_capped(&label, 0x100);
	}

	/// (0x004a0650) The browser's save, the window the open file window.
	pub fn save(cx: &mut UiCx<'_>, id: WindowId) -> Option<Vec<u8>> {
		cx.ui.file_window_open = Some(id);
		FileBrowser::save(cx, id)
	}

	/// (0x004a0670) The browser's load, the window the open file window.
	pub fn load(cx: &mut UiCx<'_>, id: WindowId) -> Option<Vec<u8>> {
		cx.ui.file_window_open = Some(id);
		FileBrowser::load(cx, id)
	}
}

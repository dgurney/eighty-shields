//! A window's title.

use civ3_base::text::cstr;
use civ3_engine::regions::WindowId;

use crate::dispatch;
use crate::engine::form::Window;
use crate::state::UiCx;

impl Window {
	/// (0x00605290) The window's title replaced by a copy of `text` (none
	/// for null), and a shown window's top frame drawn again.
	pub fn set_title(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) {
		let window = cx.ui.windows.window_mut(id);
		window.title = None;
		if let Some(text) = text {
			window.title = Some(cstr::view(text).to_vec());
		}
		if Window::shown(cx, id) != 0 {
			dispatch::draw_frame_surfaces(cx, id, 0);
			dispatch::paint_frame(cx, id, None, 0);
		}
	}
}

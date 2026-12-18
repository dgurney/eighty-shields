//! The window that the game's own (host) window takes its frame from
//! (0x00cad30c), set by `set_main_window`, which moves the host window over
//! its outer rectangle; and the pointer's conversion to a window's
//! coordinates, which subtracts the host window's corner for that window.

use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::JglSystem;

use crate::engine::form::Window;
use crate::state::UiCx;

impl Window {
	/// (0x00604500) The pointer's screen point in the window's coordinates:
	/// converted through jgl, less the host window's corner for the host
	/// window. Shutdown leaves no jgl, so the corner remains zero there.
	pub fn from_pointer(cx: &mut UiCx<'_>, id: WindowId, x: &mut i32, y: &mut i32) {
		if cx.es.window_graphics().is_some() {
			JglSystem::get_cursor_pos(cx, x, y);
		}
		Window::from_screen(cx, id, x, y);
		if Some(id) != cx.ui.main_window {
			return;
		}
		let corner = if cx.es.window_graphics().is_some() {
			JglSystem::window_rect().unwrap_or_default()
		} else {
			UiRect::default()
		};
		*x = (*x as u32 - corner.left as u32) as i32;
		*y = (*y as u32 - corner.top as u32) as i32;
	}
}

/// (0x00609d90) The host window set: the game's window placed over its
/// outer rectangle, then the host moved to the game window's origin.
pub fn set_main_window(cx: &mut UiCx<'_>, window: Option<WindowId>) {
	cx.ui.main_window = window;
	let Some(window) = window else {
		return;
	};
	let window_data = cx.ui.windows.window(window);
	let mut bounds = UiRect {
		left: window_data.area_left,
		top: window_data.area_top,
		right: window_data.area_right,
		bottom: window_data.area_bottom,
	};
	Window::outer_rect(cx, window, &mut bounds);
	let window_data = cx.ui.windows.window(window);
	let left = bounds.left as u32 + window_data.left as u32;
	let right = bounds.right as u32 + window_data.left as u32;
	let top = bounds.top as u32 + window_data.top as u32;
	let bottom = bounds.bottom as u32 + window_data.top as u32;
	if cx.es.window_graphics().is_some() {
		JglSystem::set_window_pos(cx, left, top, right - left, bottom - top);
	}
	let host = cx.ui.main_window.expect("the host just set");
	Window::r#move(cx, host, 0, 0);
}

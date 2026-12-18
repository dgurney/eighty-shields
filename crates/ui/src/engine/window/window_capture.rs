//! The pointer captured by a window, and the primary button's test.

use civ3_engine::regions::{UiRect, WindowId};
use civ3_window::input;

use crate::engine::form::Window;
use crate::state::UiCx;

impl Window {
	/// (0x006033e0) The pointer captured by the window, in `requested`, or
	/// in its area: confined while the window's host has the focus.
	pub fn set_mouse_confines(
		cx: &mut UiCx<'_>,
		id: WindowId,
		requested: Option<&mut UiRect>,
	) -> u32 {
		match requested {
			Some(requested) => cx.ui.mouse_confines_rect = *requested,
			None => {
				let window = cx.ui.windows.window(id);
				let mut bounds = UiRect {
					left: window.area_left,
					top: window.area_top,
					right: window.area_right,
					bottom: window.area_bottom,
				};
				Window::invalidate(cx, id, &mut bounds);
				cx.ui.mouse_confines_rect = bounds;
			}
		}
		cx.ui.mouse_confines_window = Some(id);
		if Window::shown(cx, id) == 0 {
			return 0;
		}
		// The original compares the foreground window with the game's; it
		// answers the foreground window, none, where they differ.
		if civ3_window::has_focus() {
			u32::from(input::confine_cursor(true))
		} else {
			0
		}
	}
}

impl Window {
	pub fn clear_mouse_confines(cx: &mut UiCx<'_>, id: WindowId) {
		if cx.ui.mouse_confines_window == Some(id) {
			input::confine_cursor(false);
			cx.ui.mouse_confines_window = None;
		}
	}
}

/// (0x00604570) The primary button held: all bits set, or none. The
/// original asks for the left button and flips it where the buttons are
/// swapped, which the host never reports.
pub fn engine_primary_mouse_down(cx: &mut UiCx<'_>) -> u32 {
	if input::is_mouse_button_down(cx, input::button::LEFT) {
		0xffffffff
	} else {
		0
	}
}

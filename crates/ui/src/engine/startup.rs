//! The interface's part of the engine's start-up: a window shown.

use civ3_engine::regions::WindowId;

use crate::engine::form::Window;
use crate::state::UiCx;

impl Window {
	/// The window made the one that takes the input where no window holds
	/// it (window_system+0x98).
	pub fn set_default_focus(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.window_system.default_focus_window = Some(id);
	}
}

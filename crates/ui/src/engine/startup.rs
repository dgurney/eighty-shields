//! The interface's part of the engine's start-up: a window shown.

use civ3_engine::regions::WindowId;

use crate::engine::form::Window;
use crate::state::UiCx;

impl Window {
	/// The window made the one that takes the input where no window holds
	/// it (ui_defaults+0x98).
	pub fn show(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.ui_defaults.fallback_input = Some(id);
	}
}

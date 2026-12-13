//! The interface's part of the folded methods: the one-line methods that
//! the forms' vtables share and the interface defines.

use civ3_engine::regions::WindowId;

use crate::engine::form::GraphicWindow;
use crate::state::UiCx;

/// A form's slot 0x128, present: the whole form drawn again, 0.
pub fn form_slot_present(cx: &mut UiCx<'_>, form: WindowId) {
	GraphicWindow::present_window(cx, form);
}

/// A screen's poll that has nothing of its own: the network's messages
/// handled, and 1.
pub fn form_poll_network(cx: &mut UiCx<'_>) -> u32 {
	crate::net::poll::poll(cx);
	1
}

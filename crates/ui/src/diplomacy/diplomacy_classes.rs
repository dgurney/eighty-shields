//! The diplomacy screen's class (diplomacy_window_vtable, 0x0066c0d8,
//! diplomacy_window_surface_vtable, 0x0066c0c4) and the methods called through
//! its vtable, each the function its vtable's slot holds.

use civ3_engine::regions::WindowId;

use crate::diplomacy_form::DiplomacyWindow;
use crate::engine::form::Window;
use crate::state::UiCx;

impl DiplomacyWindow {
	/// `uint32_t attach_window(Window*)`: the slot holds DiplomacyWindow::leave,
	/// which takes the window's pointer's low byte as its flag. No window is
	/// made with the screen as the window it refreshes, and a window has no
	/// address here; a window is taken as 1 and none as 0.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, window: Option<WindowId>) -> u32 {
		DiplomacyWindow::leave(cx, id, window.is_some());
		0
	}
	/// `uint32_t on_modal()`, slot 0x118: its poll; 1.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		DiplomacyWindow::poll(cx, id);
		1
	}
	/// `void on_key(uint32_t, uint32_t)` (0x00507290, slot 0x148): a
	/// key's press or release, the window's. Tab, the original's voice chat
	/// key, first starts the player's transmission to the other or ends it,
	/// which does nothing as voice is never up in the remaster.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: u32, down: u32) {
		Window::route_key(cx, id, key, down);
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		DiplomacyWindow::r#move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		DiplomacyWindow::left_click(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c; 1.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
		DiplomacyWindow::handle_key_click(cx, id, character as i32, key);
		1
	}
	/// `uint32_t show(uint32_t)`, slot 0x4.
	pub fn show(cx: &mut UiCx<'_>, id: WindowId, how: u32) -> u32 {
		DiplomacyWindow::open_form(cx, id, how);
		0
	}
	/// `void reset()`, slot 0x170: the slot holds DiplomacyWindow::leave, of
	/// one argument more than the call gives.
	pub fn reset() {
		civ3_base::diagnostics::vtable_short_call_trap("DiplomacyWindow::leave", 1, 2)
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		DiplomacyWindow::right_click(cx, id, x as i32, y as i32);
	}
}

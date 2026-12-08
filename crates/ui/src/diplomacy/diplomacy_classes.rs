//! The diplomacy screen's class (diplomacy_form_vtable, 0x0066c0d8,
//! diplomacy_form_surface_vtable, 0x0066c0c4) and the methods called through
//! its vtable, each the function its vtable's slot holds.

use civ3_engine::regions::WindowId;

use crate::diplomacy_form::DiplomacyForm;
use crate::engine::form::Window;
use crate::state::UiCx;

impl DiplomacyForm {
	/// `uint32_t attach_window(Window*)`: the slot holds DiplomacyForm::leave,
	/// which takes the window's pointer's low byte as its flag. No window is
	/// made with the screen as the window it refreshes, and a window has no
	/// address here; a window is taken as 1 and none as 0.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, window: Option<WindowId>) -> u32 {
		DiplomacyForm::leave(cx, id, window.is_some());
		0
	}
	/// `uint32_t is_running_modal()`, slot 0x118: its poll; 1.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		DiplomacyForm::poll(cx, id);
		1
	}
	/// `void input_key(uint32_t, uint32_t)` (0x00507290, slot 0x148): a
	/// key's press or release, the window's. Tab, the original's voice chat
	/// key, first starts the player's transmission to the other or ends it,
	/// which does nothing as voice is never up in the remaster.
	pub fn input_key(cx: &mut UiCx<'_>, id: WindowId, key: u32, down: u32) {
		Window::route_key(cx, id, key, down);
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		DiplomacyForm::r#move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		DiplomacyForm::left_click(cx, id, x, y);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c; 1.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
		DiplomacyForm::on_key(cx, id, character as i32, key);
		1
	}
	/// `uint32_t open(uint32_t)`, slot 0x4.
	pub fn open(cx: &mut UiCx<'_>, id: WindowId, how: u32) -> u32 {
		DiplomacyForm::open_form(cx, id, how);
		0
	}
	/// `void reset()`, slot 0x170: the slot holds DiplomacyForm::leave, of
	/// one argument more than the call gives.
	pub fn reset(_cx: &mut UiCx<'_>, _id: WindowId) {
		civ3_base::diagnostics::vtable_short_call_trap("DiplomacyForm::leave", 1, 2)
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		DiplomacyForm::right_click(cx, id, x as i32, y as i32);
	}
}

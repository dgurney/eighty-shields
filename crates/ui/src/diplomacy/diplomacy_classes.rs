//! The diplomacy screen's class (diplomacy_form_vtable, 0x0066c0d8,
//! diplomacy_form_surface_vtable, 0x0066c0c4) and the methods called through
//! its vtable, each the function its vtable's slot holds.

use civ3_engine::regions::WindowId;

use crate::diplomacy_form::DiplomacyForm;
use crate::dispatch;
use crate::state::UiCx;

impl DiplomacyForm {
	/// `uint32_t attach_window(Window*)`: the slot holds DiplomacyForm::leave,
	/// which takes the window's pointer's low byte as its flag. No window is
	/// made with the screen as the window it refreshes, and a window has no
	/// address here; a window is taken as 1 and none as 0.
	pub fn attach_window(cx: &mut UiCx<'_>, id: WindowId, a0: Option<WindowId>) -> u32 {
		dispatch::leave(cx, id, u8::from(a0.is_some()));
		0
	}
	/// `uint32_t is_running_modal()`, slot 0x118: its poll.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		DiplomacyForm::poll(cx, id) as u32
	}
	/// `void input_key(uint32_t, uint32_t)`.
	pub fn input_key(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		DiplomacyForm::route_key(cx, id, a0 as i32, a1);
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		DiplomacyForm::r#move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		DiplomacyForm::left_click(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		DiplomacyForm::on_key(cx, id, a0 as i32, a1) as u32
	}
	/// `uint32_t open(uint32_t)`, slot 0x4.
	pub fn open(cx: &mut UiCx<'_>, id: WindowId, a0: u32) -> u32 {
		DiplomacyForm::open_form(cx, id, a0);
		0
	}
	/// `void reset()`, slot 0x170: the slot holds DiplomacyForm::leave, of
	/// one argument more than the call gives.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_base::diagnostics::vtable_short_call_trap("DiplomacyForm::leave", 1, 2)
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		DiplomacyForm::right_click(cx, id, a0 as i32, a1 as i32);
	}
}

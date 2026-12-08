//! The city's windows' classes' methods called through their vtables,
//! each the function its vtable's slot holds (their identities, the
//! vtables, are the windows' fields).

use civ3_engine::regions::WindowId;

use crate::advisors::advisor_foreign::window_scroll_tracked;
use crate::aerial_view::AerialView;
use crate::city::city_form_life::{
	improvements_list_slot_74, improvements_list_slot_80, improvements_list_slot_84,
};
use crate::city_form::{CityForm, ImprovementsList};
use crate::game::folded_methods::form_poll_network;
use crate::governor::Governor;
use crate::state::UiCx;

impl AerialView {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, _id: WindowId) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		AerialView::command(cx, id, button);
		0
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		AerialView::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t left_button_down(int32_t, int32_t)`, slot 0x78: nothing.
	pub fn left_button_down(_cx: &mut UiCx<'_>, _id: WindowId, _x: i32, _y: i32) -> u32 {
		0
	}
	/// `uint32_t left_released(int32_t, int32_t)`: nothing.
	pub fn left_released(_cx: &mut UiCx<'_>, _id: WindowId, _x: i32, _y: i32) -> u32 {
		0
	}
}

impl CityForm {
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		CityForm::wheel(cx, id, delta, x, y);
		0
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		CityForm::button(cx, id, button);
		0
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		CityForm::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		window_scroll_tracked(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		CityForm::units_scroll(cx, id, bar, position);
		0
	}
}

impl Governor {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, _id: WindowId) -> u32 {
		form_poll_network(cx)
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		Governor::on_move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		Governor::on_left(cx, id, x, y);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c: 1, the key taken.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		Governor::on_key(cx, id, key);
		1
	}
}

impl ImprovementsList {
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		improvements_list_slot_74(cx, id, x as u32, y as u32)
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		improvements_list_slot_80(cx, id, x, y);
	}
	/// `void right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn right_down(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		improvements_list_slot_84(cx, id, x, y);
	}
}

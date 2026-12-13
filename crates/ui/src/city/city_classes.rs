//! The city's windows' classes' methods called through their vtables,
//! each the function its vtable's slot holds (their identities, the
//! vtables, are the windows' fields).

use civ3_engine::regions::WindowId;

use crate::advisors::advisor_foreign::window_scroll_tracked;
use crate::aerial_view::CityView;
use crate::city::city_form_life::{
	improvements_list_left_button_up, improvements_list_right_down, improvements_list_right_up,
};
use crate::city_form::{CityManagementWindow, ImprovementList};
use crate::game::folded_methods::form_poll_network;
use crate::governor::Governor;
use crate::state::UiCx;

impl CityView {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		CityView::command(cx, id, button);
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		CityView::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78: nothing.
	pub fn on_left_down() -> u32 {
		0
	}
	/// `uint32_t on_left_up(int32_t, int32_t)`: nothing.
	pub fn on_left_up() -> u32 {
		0
	}
}

impl CityManagementWindow {
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		CityManagementWindow::wheel(cx, id, delta, x, y);
		0
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		CityManagementWindow::button(cx, id, button);
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		CityManagementWindow::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		window_scroll_tracked(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		CityManagementWindow::units_scroll(cx, id, bar, position);
		0
	}
}

impl Governor {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		form_poll_network(cx)
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		Governor::on_move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		Governor::on_left(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c: 1, the key taken.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		Governor::on_key(cx, id, key);
		1
	}
}

impl ImprovementList {
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		improvements_list_left_button_up(cx, id, x as u32, y as u32);
		0
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		improvements_list_right_up(cx, id, x, y);
	}
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn on_right_down(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		improvements_list_right_down(cx, id, x, y);
	}
}

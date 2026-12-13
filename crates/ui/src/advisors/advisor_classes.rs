//! The advisors' and their screens' slots, each the function its original
//! vtable's slot holds.

use civ3_base::diagnostics::vtable_purecall_trap;
use civ3_engine::regions::WindowId;

use crate::advisor_base::AdvisorChild;
use crate::advisor_demographics::Demographics;
use crate::advisor_espionage::EspionageWindow;
use crate::advisor_spaceship::SpaceShipView;
use crate::advisor_tree::TechChooser;
use crate::advisor_wonders::WonderWindow;
use crate::advisors::advisor_espionage::window_scroll_notice;
use crate::advisors_form::AdvisorWindow;
use crate::game::folded_methods::form_poll_network;
use crate::state::UiCx;

// Advisor: advisor_child_vtable, 0x0066bd60, advisor_child_part_vtable, 0x0066bd4c
impl AdvisorChild {
	/// `uint32_t attach_window(Window*)`.
	pub fn attach_window() -> u32 {
		vtable_purecall_trap("advisor_child_vtable", 0x170, "_purecall")
	}
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AdvisorChild::poll_words(cx, id);
		1
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen() {}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, _id: WindowId, x: u32, y: u32) {
		AdvisorChild::word_box_move(cx, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		AdvisorChild::word_box_click(cx, id, x, y);
		0
	}
	/// `void reset()`, slot 0x170.
	pub fn reset() {
		vtable_purecall_trap("advisor_child_vtable", 0x170, "_purecall")
	}
	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent() -> u32 {
		0
	}
	/// `void on_advisor_close()`.
	pub fn on_advisor_close() {}
	/// `void on_advisor_reload()`.
	pub fn on_advisor_reload() {}
	/// `int32_t advisor_type()`.
	pub fn advisor_type() -> i32 {
		vtable_purecall_trap("advisor_child_vtable", 0x170, "_purecall")
	}
	/// `uint8_t on_advisor_hide()`.
	pub fn on_advisor_hide() -> u8 {
		1
	}
}

// TechChooser: tech_chooser_vtable, 0x0066f420, tech_chooser_part_vtable, 0x0066f408
impl TechChooser {
	/// `uint32_t attach_window(Window*)`: the science advisor's index.
	pub fn attach_window() -> u32 {
		TechChooser::ADVISOR_INDEX as u32
	}
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AdvisorChild::poll_words(cx, id);
		1
	}
	/// `void menu_to_screen(int32_t*, int32_t*)`, slot 0x180.
	pub fn menu_to_screen(cx: &mut UiCx<'_>, id: WindowId) {
		TechChooser::free_tree_art(cx, id);
	}
	/// `void on_advisor_init()`, slot 0x184.
	pub fn on_advisor_init(cx: &mut UiCx<'_>, id: WindowId) {
		TechChooser::reset_tree(cx, id);
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		TechChooser::button(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		TechChooser::r#move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		TechChooser::click(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
		TechChooser::on_key(cx, id, character as i32, key) as u32
	}
	/// `void reset()`, slot 0x170.
	pub fn reset() {}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		TechChooser::right_click(cx, id, x as i32, y as i32);
	}
	/// `void on_advisor_close()`.
	pub fn on_advisor_close(cx: &mut UiCx<'_>, id: WindowId) {
		TechChooser::free_tree_art(cx, id);
	}
	/// `int32_t advisor_type()`.
	pub fn advisor_type() -> i32 {
		TechChooser::ADVISOR_INDEX
	}
	/// `uint8_t on_advisor_hide()`.
	pub fn on_advisor_hide(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		u8::from(TechChooser::can_close(cx, id))
	}
	/// `uint8_t on_advisor_show()`.
	pub fn on_advisor_show(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		u8::from(TechChooser::show(cx, id))
	}
	/// `void on_advisor_reload()`.
	pub fn on_advisor_reload(cx: &mut UiCx<'_>, id: WindowId) {
		TechChooser::build(cx, id);
	}
}

// AdvisorWindow: advisor_window_vtable, 0x006688b8, advisor_window_part_vtable, 0x006688a0
impl AdvisorWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AdvisorWindow::poll_shown(cx, id);
		1
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		AdvisorWindow::pass_on(cx, id, delta as u32, x as u32, y as u32);
		0
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		AdvisorWindow::button(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		AdvisorWindow::r#move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		AdvisorWindow::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t hide()`, slot 0x8.
	pub fn hide(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		AdvisorWindow::close_form(cx, id);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: i32) -> u32 {
		AdvisorWindow::on_key(cx, id, character as i32, key) as u32
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		AdvisorWindow::right_click(cx, id, x as i32, y as i32);
	}
}

// Demographics: demographics_vtable, 0x0066bf10, demographics_part_vtable, 0x0066bef8
impl Demographics {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		Demographics::button(cx, id, button);
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click() -> u32 {
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		Demographics::on_key(cx, id, key);
		1
	}
}

// EspionageWindow: espionage_window_vtable, 0x0066c5e0, espionage_window_part_vtable, 0x0066c5cc
impl EspionageWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		EspionageWindow::on_wheel(cx, id, delta, x, y);
		0
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		EspionageWindow::on_button(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		EspionageWindow::on_move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		EspionageWindow::on_left(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		EspionageWindow::scrolled(cx, id, bar, position);
		0
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		window_scroll_notice(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t hide()`, slot 0x8.
	pub fn hide(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		EspionageWindow::close_screen(cx, id);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		EspionageWindow::on_key(cx, id, key);
		1
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		EspionageWindow::on_right(cx, id, x as i32, y as i32);
	}
}

// Spaceship: space_ship_view_vtable, 0x0066ee48, space_ship_view_part_vtable, 0x0066ee34
impl SpaceShipView {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		SpaceShipView::button(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		SpaceShipView::r#move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_number_link_clicked(uint32_t, int32_t)`, slot 0x160.
	pub fn on_number_link_clicked(cx: &mut UiCx<'_>, entry: i32) -> u32 {
		SpaceShipView::show_entry(cx, entry);
		0
	}
	/// `uint32_t on_name_link_clicked(uint32_t, const char*)`, slot 0x164.
	pub fn on_name_link_clicked(cx: &mut UiCx<'_>, page: &[u8]) -> u32 {
		SpaceShipView::open_page(cx, page);
		0
	}
	/// `uint32_t on_left_down(int32_t, int32_t)`, slot 0x78.
	pub fn on_left_down(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		SpaceShipView::click(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		u32::from(SpaceShipView::on_key(cx, id, key))
	}
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84.
	pub fn on_right_down(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		SpaceShipView::right_click(cx, id, x as i32, y as i32);
	}
}

// WonderWindow: wonder_window_vtable, 0x0066ff98, wonder_window_part_vtable, 0x0066ff80
impl WonderWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		form_poll_network(cx)
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		WonderWindow::wheel(cx, id, delta, x as u32, y as u32);
		0
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		WonderWindow::button(cx, id, button);
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		WonderWindow::click(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, _bar: i32, position: i32) -> u32 {
		WonderWindow::scrolled(cx, id, position);
		0
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, _bar: i32, position: i32) -> u32 {
		WonderWindow::scrolled(cx, id, position);
		0
	}
}

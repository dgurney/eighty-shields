//! The multiplayer windows' slots, each the function its vtable's slot
//! holds. The classes' identities (their vtables and their surfaces') are
//! the fields their constructors write.

use civ3_base::diagnostics::vtable_dropped_trap;
use civ3_engine::regions::WindowId;

use crate::advisors::advisor_foreign::window_scroll_tracked;
use crate::game_popup::SessionBeginWaitPopup;
use crate::gamespy_connecting::GameSpyWindow;
use crate::gamespy_staging::NetStagingWindow;
use crate::mp::mp_setup_start::{mp_waiting_popup_delete, mp_waiting_popup_surface_delete};
use crate::mp_filters::FiltersWindow;
use crate::mp_joining::ConnectionWindow;
use crate::mp_lobby::NetLobbyWindow;
use crate::mp_setup_screen::NetSetupWindow;
use crate::mp_waiting::LinkLossWindow;
use crate::state::UiCx;

// SessionBeginWaitPopup: session_begin_wait_popup_vtable, 0x00667378,
// session_begin_wait_popup_part_vtable, 0x00667364
impl SessionBeginWaitPopup {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		mp_waiting_popup_delete(cx, id, free);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		mp_waiting_popup_surface_delete(cx, id, free);
	}
}

// GameSpyWindow: game_spy_window_vtable, 0x0066ccf0,
// game_spy_window_surface_vtable, 0x0066ccdc
impl GameSpyWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		GameSpyWindow::poll(cx, id) as u32
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		GameSpyWindow::on_button(cx, id, button);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		GameSpyWindow::on_key(cx, id, key) as u32
	}
}

// NetStagingWindow: net_staging_window_vtable, 0x006676d8,
// net_staging_window_surface_vtable, 0x006676c0. Its slots but the scroll
// bar's tracking are the dropped room's.
impl NetStagingWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal() -> u32 {
		vtable_dropped_trap("net_staging_window_vtable", 0x118, "gamespy_staging")
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel() -> u32 {
		vtable_dropped_trap("net_staging_window_vtable", 0x64, "gamespy_staging")
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked() -> u32 {
		vtable_dropped_trap("net_staging_window_vtable", 0xd4, "gamespy_staging")
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move() {
		vtable_dropped_trap("net_staging_window_vtable", 0x6c, "gamespy_staging")
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click() -> u32 {
		vtable_dropped_trap("net_staging_window_vtable", 0x74, "gamespy_staging")
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		window_scroll_tracked(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling() -> u32 {
		vtable_dropped_trap("net_staging_window_vtable", 0xe8, "gamespy_staging")
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click() -> u32 {
		vtable_dropped_trap("net_staging_window_vtable", 0x8c, "gamespy_staging")
	}
	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw() {
		vtable_dropped_trap("net_staging_window_vtable", 0x58, "gamespy_staging")
	}
}

// FiltersWindow: filters_window_vtable, 0x00666ce0, filters_window_surface_vtable,
// 0x00666cc8
impl FiltersWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		FiltersWindow::poll(cx) as u32
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		FiltersWindow::on_button(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		FiltersWindow::handle_mouse_move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		FiltersWindow::handle_left_click(cx, id, x, y);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		FiltersWindow::on_key(cx, id, key) as u32
	}
}

// ConnectionWindow: connection_window_vtable, 0x00666b50, connection_window_surface_vtable,
// 0x00666b3c
impl ConnectionWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		ConnectionWindow::poll(cx, id) as u32
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		ConnectionWindow::on_button(cx, id, button);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		ConnectionWindow::on_key(cx, id, key) as u32
	}
}

// NetLobbyWindow: net_lobby_window_vtable, 0x00667000, net_lobby_window_surface_vtable, 0x00666fec
impl NetLobbyWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		NetLobbyWindow::poll(cx, id) as u32
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		NetLobbyWindow::on_wheel(cx, id, delta, x, y);
		0
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		NetLobbyWindow::on_button(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		NetLobbyWindow::handle_mouse_move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		NetLobbyWindow::handle_left_click(cx, id, x, y);
		0
	}
	/// `uint32_t on_left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn on_left_double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		NetLobbyWindow::on_double_click(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		window_scroll_tracked(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		NetLobbyWindow::on_scroll(cx, id, bar, position);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		NetLobbyWindow::on_key(cx, id, key) as u32
	}
}

// NetSetupWindow: net_setup_window_vtable, 0x00667540, net_setup_window_surface_vtable,
// 0x00667528
impl NetSetupWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		NetSetupWindow::poll(cx, id) as u32
	}
	/// `uint32_t on_mouse_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn on_mouse_wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) -> u32 {
		NetSetupWindow::wheel(cx, id, delta, x, y);
		0
	}
	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId) {
		NetSetupWindow::mouse_leave(cx, id);
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		NetSetupWindow::command(cx, id, button);
		0
	}
	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		NetSetupWindow::r#move(cx, id, x as i32, y as i32);
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		NetSetupWindow::left_up(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		window_scroll_tracked(cx, id, bar as u32, position as u32)
	}
	/// `uint32_t on_scrolling(int32_t, int32_t)`, slot 0xe8.
	pub fn on_scrolling(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		NetSetupWindow::scrolled(cx, id, bar, position);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click(cx: &mut UiCx<'_>, id: WindowId, key: i32) -> u32 {
		NetSetupWindow::on_key(cx, id, key)
	}
	/// `void on_right_click(uint32_t, uint32_t)`.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		NetSetupWindow::handle_right_click(cx, id, x as i32, y as i32);
	}
}

// LinkLossWindow: link_loss_window_vtable, 0x00666e78, link_loss_window_surface_vtable,
// 0x00666e60
impl LinkLossWindow {
	/// `uint32_t on_modal()`, slot 0x118.
	pub fn on_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		LinkLossWindow::poll(cx, id) as u32
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		LinkLossWindow::on_button(cx, id, button);
		0
	}
	/// `uint32_t on_key_click(uint32_t, int32_t)`, slot 0x8c.
	pub fn on_key_click() -> u32 {
		LinkLossWindow::on_key() as u32
	}
}

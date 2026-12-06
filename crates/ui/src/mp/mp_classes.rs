//! The multiplayer windows' slots, each the function its vtable's slot
//! holds. The classes' identities (their vtables and their surfaces') are
//! the fields their constructors write.

use civ3_base::diagnostics::vtable_dropped_trap;
use civ3_engine::regions::WindowId;

use crate::advisors::advisor_foreign::window_scroll_tracked;
use crate::game_popup::MpWaitingPopup;
use crate::gamespy_connecting::GamespyConnecting;
use crate::gamespy_staging::GamespyStaging;
use crate::mp::mp_setup_start::{mp_waiting_popup_delete, mp_waiting_popup_surface_delete};
use crate::mp_filters::MpFilters;
use crate::mp_joining::MpJoining;
use crate::mp_lobby::MpLobby;
use crate::mp_setup_screen::MpSession;
use crate::mp_waiting::MpWaiting;
use crate::state::UiCx;

// MpWaitingPopup: mp_waiting_popup_vtable, 0x00667378,
// mp_waiting_popup_part_vtable, 0x00667364
impl MpWaitingPopup {
	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		mp_waiting_popup_delete(cx, id, flags as i32);
	}
	/// `void delete_owned(uint32_t)`.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		mp_waiting_popup_surface_delete(cx, id, flags as i32);
	}
}

// GamespyConnecting: gamespy_connecting_vtable, 0x0066ccf0,
// gamespy_connecting_surface_vtable, 0x0066ccdc
impl GamespyConnecting {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		GamespyConnecting::poll(cx, id) as u32
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		GamespyConnecting::on_button(cx, id, a0);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		GamespyConnecting::on_key(cx, id, a0 as i32, a1) as u32
	}
}

// GamespyStaging: gamespy_staging_vtable, 0x006676d8,
// gamespy_staging_surface_vtable, 0x006676c0. Its slots but the scroll
// bar's tracking are the dropped room's.
impl GamespyStaging {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		vtable_dropped_trap("gamespy_staging_vtable", 0x118, "gamespy_staging")
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		vtable_dropped_trap("gamespy_staging_vtable", 0x64, "gamespy_staging")
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		vtable_dropped_trap("gamespy_staging_vtable", 0xd4, "gamespy_staging")
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		vtable_dropped_trap("gamespy_staging_vtable", 0x6c, "gamespy_staging")
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		vtable_dropped_trap("gamespy_staging_vtable", 0x74, "gamespy_staging")
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		window_scroll_tracked(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		vtable_dropped_trap("gamespy_staging_vtable", 0xe8, "gamespy_staging")
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		vtable_dropped_trap("gamespy_staging_vtable", 0x8c, "gamespy_staging")
	}
	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		vtable_dropped_trap("gamespy_staging_vtable", 0x58, "gamespy_staging")
	}
}

// MpFilters: mp_filters_vtable, 0x00666ce0, mp_filters_surface_vtable,
// 0x00666cc8
impl MpFilters {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		MpFilters::poll(cx, id) as u32
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		MpFilters::on_button(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		MpFilters::on_mouse_move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MpFilters::on_left_click(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		MpFilters::on_key(cx, id, a0 as i32, a1) as u32
	}
}

// MpJoining: mp_joining_vtable, 0x00666b50, mp_joining_surface_vtable,
// 0x00666b3c
impl MpJoining {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		MpJoining::poll(cx, id) as u32
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		MpJoining::on_button(cx, id, a0);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		MpJoining::on_key(cx, id, a0 as i32, a1) as u32
	}
}

// MpLobby: mp_lobby_vtable, 0x00667000, mp_lobby_surface_vtable, 0x00666fec
impl MpLobby {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		MpLobby::poll(cx, id) as u32
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		MpLobby::on_wheel(cx, id, a0, a1, a2);
		0
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		MpLobby::on_button(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		MpLobby::on_mouse_move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MpLobby::on_left_click(cx, id, a0, a1);
		0
	}
	/// `uint32_t left_double_click(int32_t, int32_t)`, slot 0x98.
	pub fn left_double_click(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MpLobby::on_double_click(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		window_scroll_tracked(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MpLobby::on_scroll(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		MpLobby::on_key(cx, id, a0 as i32, a1) as u32
	}
}

// MpSession: mp_session_vtable, 0x00667540, mp_session_surface_vtable,
// 0x00667528
impl MpSession {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		MpSession::poll(cx, id) as u32
	}
	/// `uint32_t input_wheel(int32_t, int32_t, int32_t)`, slot 0x64.
	pub fn input_wheel(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32, a2: i32) -> u32 {
		MpSession::wheel(cx, id, a0, a1, a2);
		0
	}
	/// `void input_leave(int32_t, int32_t)`, slot 0x70.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) {
		MpSession::mouse_leave(cx, id, a0, a1);
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		MpSession::command(cx, id, a0);
		0
	}
	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		MpSession::r#move(cx, id, a0 as i32, a1 as i32);
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MpSession::left_up(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		window_scroll_tracked(cx, id, a0 as u32, a1 as u32)
	}
	/// `uint32_t scroll_moved(int32_t, int32_t)`, slot 0xe8.
	pub fn scroll_moved(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		MpSession::scrolled(cx, id, a0, a1);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		MpSession::on_key(cx, id, a0 as i32, a1)
	}
	/// `void right_up(uint32_t, uint32_t)`.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		MpSession::on_right_up(cx, id, a0 as i32, a1 as i32);
	}
}

// MpWaiting: mp_waiting_vtable, 0x00666e78, mp_waiting_surface_vtable,
// 0x00666e60
impl MpWaiting {
	/// `uint32_t is_running_modal()`, slot 0x118.
	pub fn is_running_modal(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		MpWaiting::poll(cx, id) as u32
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		MpWaiting::on_button(cx, id, a0);
		0
	}
	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: i32) -> u32 {
		MpWaiting::on_key(cx, id, a0 as i32, a1) as u32
	}
}

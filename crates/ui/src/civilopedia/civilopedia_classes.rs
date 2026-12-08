//! The Civilopedia's class (civilopedia_vtable, 0x0066b0a8,
//! civilopedia_surface_vtable, 0x0066b094) and the methods called through
//! its vtable, each the function its vtable's slot holds.

use civ3_engine::regions::WindowId;

use crate::civilopedia::Civilopedia;
use crate::state::UiCx;

impl Civilopedia {
	/// `uint32_t is_running_modal()`, slot 0x118: the network's poll.
	pub fn is_running_modal(cx: &mut UiCx<'_>, _id: WindowId) -> u32 {
		crate::game::folded_methods::form_poll_network(cx)
	}
	/// `uint32_t invoke_button(int32_t)`, slot 0xd4.
	pub fn invoke_button(cx: &mut UiCx<'_>, id: WindowId, a0: i32) -> u32 {
		Civilopedia::button(cx, id, a0);
		0
	}
	/// `uint32_t left_button_up(int32_t, int32_t)`, slot 0x74.
	pub fn left_button_up(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		Civilopedia::click(cx, id, a0, a1);
		0
	}
	/// `uint32_t scroll_tracked(int32_t, int32_t)`, slot 0xe4.
	pub fn scroll_tracked(cx: &mut UiCx<'_>, id: WindowId, a0: i32, a1: i32) -> u32 {
		crate::advisors::advisor_foreign::window_scroll_tracked(cx, id, a0 as u32, a1 as u32)
	}
}

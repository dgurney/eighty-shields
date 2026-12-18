//! The Civilopedia's class (civilopedia_vtable, 0x0066b0a8,
//! civilopedia_surface_vtable, 0x0066b094) and the methods called through
//! its vtable, each the function its vtable's slot holds.

use civ3_engine::regions::WindowId;

use crate::civilopedia::Civilopedia;
use crate::state::UiCx;

impl Civilopedia {
	/// `uint32_t on_modal()`, slot 0x118: the network's poll.
	pub fn on_modal(cx: &mut UiCx<'_>) -> u32 {
		crate::game::folded_methods::form_poll_network(cx)
	}
	/// `uint32_t on_button_clicked(int32_t)`, slot 0xd4.
	pub fn on_button_clicked(cx: &mut UiCx<'_>, id: WindowId, button: i32) -> u32 {
		Civilopedia::button(cx, id, button);
		0
	}
	/// `uint32_t on_left_click(int32_t, int32_t)`, slot 0x74.
	pub fn on_left_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> u32 {
		Civilopedia::click(cx, id, x, y);
		0
	}
	/// `uint32_t on_scrolled(int32_t, int32_t)`, slot 0xe4.
	pub fn on_scrolled(cx: &mut UiCx<'_>, id: WindowId, bar: i32, position: i32) -> u32 {
		crate::advisors::advisor_foreign::window_scroll_tracked(cx, id, bar as u32, position as u32)
	}
}

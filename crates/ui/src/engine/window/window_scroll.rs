//! A window's scroll bars' positions, ranges and pages.

use civ3_engine::regions::WindowId;

use crate::engine::form::Window;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

impl Window {
	pub fn scroll_v_to(cx: &mut UiCx<'_>, id: WindowId, position: i32) {
		if let Some(bar) = cx.ui.windows.window(id).scroll_v {
			ScrollBar::set_position(cx, bar, position);
		}
	}

	pub fn scroll_v_range(cx: &mut UiCx<'_>, id: WindowId, minimum: i32, maximum: i32) {
		if let Some(bar) = cx.ui.windows.window(id).scroll_v {
			ScrollBar::set_range(cx, bar, minimum, maximum);
		}
	}

	pub fn scroll_h_to(cx: &mut UiCx<'_>, id: WindowId, position: i32) {
		if let Some(bar) = cx.ui.windows.window(id).scroll_h {
			ScrollBar::set_position(cx, bar, position);
		}
	}

	pub fn scroll_h_range(cx: &mut UiCx<'_>, id: WindowId, minimum: i32, maximum: i32) {
		if let Some(bar) = cx.ui.windows.window(id).scroll_h {
			ScrollBar::set_range(cx, bar, minimum, maximum);
		}
	}

	pub fn scroll_v_page(cx: &mut UiCx<'_>, id: WindowId, page: i32) {
		if let Some(bar) = cx.ui.windows.window(id).scroll_v {
			cx.ui.windows.part_mut::<ScrollBar>(bar).page = page;
		}
	}

	pub fn scroll_h_page(cx: &mut UiCx<'_>, id: WindowId, page: i32) {
		if let Some(bar) = cx.ui.windows.window(id).scroll_h {
			cx.ui.windows.part_mut::<ScrollBar>(bar).page = page;
		}
	}
}

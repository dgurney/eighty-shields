//! GraphicWindow fills its buffer with a colour unless flag 0x80000
//! tells it to copy the area behind it from the parent. It then passes
//! the clear table, when present, to Buffer::map_colors.

use civ3_engine::pcx::BufferOwner;
use civ3_engine::regions::{UiRect, WindowId};

use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt};
use crate::engine::window::WindowFrameMetrics;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::state::UiCx;

const THROUGH_PARENT: u32 = 0x80000;

/// The form's parent that it draws into: one of a drawing surface (slot
/// 0x120, which a plain window answers false), for a form of flag 0x80000.
fn drawing_parent(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
	let window = cx.ui.windows.window(id);
	if window.flags & THROUGH_PARENT == 0 {
		return None;
	}
	let parent = window.parent?;
	dispatch::is_graphic_window(cx, parent).then_some(parent)
}

impl GraphicWindow {
	pub fn fill_area(cx: &mut UiCx<'_>, id: WindowId, area: &mut UiRect, colour: u32) -> u32 {
		let surface = SurfaceAt::Form(id);
		let Some(parent) = drawing_parent(cx, id) else {
			let area = *area;
			return cx.with_surface(surface, |calls, s| {
				s.fill_rect(calls.es(), Some(&area), colour)
			});
		};
		let window = cx.ui.windows.window(id);
		let x = area.left as u32 + window.left as u32 + window.area_left as u32;
		let y = area.top as u32 + window.top as u32 + window.area_top as u32;
		let a = *area;
		cx.with_surfaces(SurfaceAt::Form(parent), surface, |calls, parent, s| {
			parent.copy_area(
				calls.es(),
				Some(s),
				x,
				y,
				a.left as u32,
				a.top as u32,
				a.right as u32 - a.left as u32,
				a.bottom as u32 - a.top as u32,
			);
		});
		let table = cx.ui.window_clear_table;
		if table != 0 {
			cx.with_surface(surface, |calls, s| {
				s.map_colors(calls.es(), table);
			});
		}
		0
	}

	pub fn fill(cx: &mut UiCx<'_>, id: WindowId, colour: u32) -> u32 {
		let surface = SurfaceAt::Form(id);
		let Some(parent) = drawing_parent(cx, id) else {
			cx.with_surface(surface, |calls, s| s.clear(calls.es(), colour));
			return 0;
		};
		let window = cx.ui.windows.window(id);
		let x = window.area_left as u32 + window.left as u32;
		let y = window.area_top as u32 + window.top as u32;
		let height = surface_height(cx, surface);
		let width = surface_width(cx, surface);
		cx.with_surfaces(SurfaceAt::Form(parent), surface, |calls, parent, s| {
			parent.copy_area(calls.es(), Some(s), x, y, 0, 0, width, height);
		});
		let table = cx.ui.window_clear_table;
		if table == 0 {
			return 0;
		}
		cx.with_surface(surface, |calls, s| s.map_colors(calls.es(), table))
	}

	/// The form made at `rect` (`GraphicWindow::init`'s other arguments): 0x10
	/// without one.
	#[expect(clippy::too_many_arguments)]
	pub fn set_rect(
		cx: &mut UiCx<'_>,
		id: WindowId,
		rect: Option<&mut UiRect>,
		title: Option<&[u8]>,
		flags: u32,
		parent: Option<WindowId>,
		refreshed: Option<WindowId>,
		frame: Option<&WindowFrameMetrics>,
	) -> u32 {
		let Some(area) = rect else {
			return 0x10;
		};
		let area = *area;
		GraphicWindow::init(
			cx,
			id,
			area.left,
			area.top,
			area.right - area.left,
			area.bottom - area.top,
			title,
			flags,
			parent,
			refreshed,
			frame,
		)
	}
}

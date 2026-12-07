//! A form's surface cleared or a rectangle of it filled (`Form::clear`,
//! `Form::fill_area`), and its making at a rectangle (`Form::set_rect`). A
//! form of flag 0x80000 inside another form instead has its surface copied
//! into its parent's at its place, and outlined in the debug colour where
//! one is set.

use civ3_engine::pcx::SurfaceOwner;
use civ3_engine::regions::{UiRect, WindowId};

use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt};
use crate::engine::window::WindowFrameMetrics;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::state::UiCx;

const THROUGH_PARENT: u32 = 0x80000;

/// The form's parent that it draws into: one of a drawing surface (slot
/// 0x120, which a plain window answers false), for a form of flag 0x80000.
fn drawing_parent(cx: &mut UiCx<'_>, id: WindowId) -> Option<WindowId> {
	let w = cx.ui.windows.window(id);
	if w.flags & THROUGH_PARENT == 0 {
		return None;
	}
	let parent = w.parent?;
	dispatch::has_drawing_surface(cx, parent).then_some(parent)
}

impl Form {
	pub fn fill_area(cx: &mut UiCx<'_>, id: WindowId, area: &mut UiRect, colour: u32) -> u32 {
		let surface = SurfaceAt::Form(id);
		let Some(parent) = drawing_parent(cx, id) else {
			let area = *area;
			return cx.with_surface(surface, |calls, s| {
				s.fill_rect(calls.es(), Some(&area), colour)
			});
		};
		let w = cx.ui.windows.window(id);
		let x = area.left as u32 + w.left as u32 + w.area_left as u32;
		let y = area.top as u32 + w.top as u32 + w.area_top as u32;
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
		let debug = cx.ui.window_debug_outline;
		if debug != 0 {
			cx.with_surface(surface, |calls, s| {
				s.outline(
					calls.es(),
					a.left as u32,
					a.top as u32,
					a.right as u32 - 1,
					a.bottom as u32 - 1,
					debug,
				);
			});
		}
		0
	}

	pub fn clear(cx: &mut UiCx<'_>, id: WindowId, colour: u32) -> u32 {
		let surface = SurfaceAt::Form(id);
		let Some(parent) = drawing_parent(cx, id) else {
			cx.with_surface(surface, |calls, s| s.clear(calls.es(), colour));
			return 0;
		};
		let w = cx.ui.windows.window(id);
		let x = w.area_left as u32 + w.left as u32;
		let y = w.area_top as u32 + w.top as u32;
		let height = surface_height(cx, surface);
		let width = surface_width(cx, surface);
		cx.with_surfaces(SurfaceAt::Form(parent), surface, |calls, parent, s| {
			parent.copy_area(calls.es(), Some(s), x, y, 0, 0, width, height);
		});
		let debug = cx.ui.window_debug_outline;
		if debug == 0 {
			return 0;
		}
		let h = surface_height(cx, surface);
		let w = surface_width(cx, surface);
		cx.with_surface(surface, |calls, s| {
			s.outline(calls.es(), 0, 0, w - 1, h - 1, debug)
		})
	}

	/// The form made at `rect` (`Form::create`'s other arguments): 0x10
	/// without one.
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
		Form::create(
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

//! A form's area drawn again and shown: the windows over it redrawn into
//! the screen, back to front, the software cursor's background saved
//! under it, and the rectangle presented.

use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::Graphsy;

use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::window::window_helpers::surface_bounds;
use crate::engine::window::window_tooltip::window_present_rectangle;
use crate::state::UiCx;

/// The form's surface's clip (its jgl surface's slot 0xd4), which a shown
/// form has: `Form::create` fails without its surface.
fn clip(cx: &mut UiCx<'_>, id: WindowId) -> UiRect {
	surface_bounds(cx, SurfaceAt::Form(id)).expect("a shown form has its jgl surface")
}

impl Window {
	/// The form's rectangle (x, y, width, height) drawn again with what is
	/// over it, invalidated and presented; a hidden form does nothing.
	pub fn redraw(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		width: i32,
		height: i32,
		unused: u32,
	) {
		if Window::shown(cx, id) == 0 {
			return;
		}
		let mut area = UiRect {
			left: x,
			top: y,
			right: x + width,
			bottom: y + height,
		};
		Window::redraw_area(cx, id, Some(&mut area));
		Window::invalidate(cx, id, &mut area);
		window_present_rectangle(cx, Some(&mut area));
	}

	/// The window's rectangle, in its own coordinates (none: everything),
	/// drawn again by `windows_redraw`.
	pub fn redraw_area(cx: &mut UiCx<'_>, id: WindowId, from: Option<&mut UiRect>) {
		let Some(from) = from else {
			windows_redraw(cx, None, Some(id));
			return;
		};
		let (mut x, mut y) = (0, 0);
		Window::to_screen(cx, id, &mut x, &mut y);
		let (dx, dy) = (x, y);
		let mut screen = UiRect {
			left: from.left + dx,
			top: from.top + dy,
			right: from.right + dx,
			bottom: from.bottom + dy,
		};
		windows_redraw(cx, Some(&mut screen), Some(id));
	}
}

impl Form {
	/// The form's rectangle, or all of its surface's clip, drawn again.
	pub fn redraw_rect(
		cx: &mut UiCx<'_>,
		id: WindowId,
		rect: Option<&mut UiRect>,
		unused: u32,
	) -> u32 {
		let r = match rect {
			Some(rect) => *rect,
			None => clip(cx, id),
		};
		Window::redraw(cx, id, r.left, r.top, r.right - r.left, r.bottom - r.top, 0);
		0
	}

	/// A shown form's surface clip, moved to the screen, presented by jgl
	/// (slot 0x30). A form without a jgl surface leaves the rectangle unset
	/// in the original; a shown form always has one (`Form::create`).
	pub fn blit(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		if Window::shown(cx, id) == 0 {
			return 0;
		}
		let r = surface_bounds(cx, SurfaceAt::Form(id)).unwrap_or_default();
		let (mut x, mut y) = (0, 0);
		Window::to_screen(cx, id, &mut x, &mut y);
		let (dx, dy) = (x, y);
		let r = UiRect {
			left: r.left + dx,
			top: r.top + dy,
			right: r.right + dx,
			bottom: r.bottom + dy,
		};
		cx.es
			.window_graphics()
			.expect("a shown form is presented through the graphics object");
		Graphsy::invalidate_window(Some(&r))
	}

	/// The whole form drawn again: its clip's width (of the second read) and
	/// height (of the first).
	pub fn present_window(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32) {
		let first = clip(cx, id);
		let second = clip(cx, id);
		Window::redraw(
			cx,
			id,
			0,
			0,
			second.right - second.left,
			first.bottom - first.top,
			0,
		);
	}
}

/// The screen's rectangle (none: everything) drawn again: each window of
/// the drawing order from the top down asked to draw it (a framed one's
/// frame, slot 0x140 with -1, then its drawing owner's slot 0x13c), then
/// the software cursor's background saved again where the rectangle covers
/// it. The original would start from the window named at ui_defaults+0x18
/// and stop at `from`'s owner, but nothing sets that cell.
pub fn windows_redraw(cx: &mut UiCx<'_>, rect: Option<&mut UiRect>, from: Option<WindowId>) {
	let count = cx.ui.window_drawing_count as i32;
	if count == 0 {
		return;
	}
	let mut rect = rect;
	let mut i = count - 1;
	while i >= 0 {
		let window = cx.ui.window_drawing_order[i as usize]
			.expect("a window below the drawing count is set");
		i -= 1;
		if Window::shown(cx, window) == 0 {
			continue;
		}
		if cx.ui.windows.window(window).style & Window::child != 0 {
			dispatch::paint_frame(cx, window, rect.as_deref_mut(), -1);
		}
		let root = cx.ui.windows.window(window).routing_root;
		let root = root.expect("a window has its drawing owner");
		dispatch::paint_surface(cx, root, rect.as_deref_mut());
	}
	if cx.ui.window_cursor_sprite.is_none() {
		return;
	}
	let (cx_, cy) = (cx.ui.window_cursor_x, cx.ui.window_cursor_y);
	let mut r = UiRect {
		left: cx_,
		top: cy,
		right: cx_ + cx.ui.window_cursor_width as i32,
		bottom: cy + cx.ui.window_cursor_height as i32,
	};
	if let Some(rect) = rect {
		r = r.intersect(*rect);
		if r.empty() {
			return;
		}
	}
	let screen = SurfaceAt::Engine(cx.ui.window_screen_surface);
	let pending = SurfaceAt::Engine(cx.ui.window_pending_surface);
	cx.with_surfaces(screen, pending, |calls, screen, pending| {
		screen.copy_area(
			civ3_engine::pcx::SurfaceOwner::es(calls),
			Some(pending),
			r.left as u32,
			r.top as u32,
			(r.left - cx_) as u32,
			(r.top - cy) as u32,
			(r.right - r.left) as u32,
			(r.bottom - r.top) as u32,
		);
	});
}

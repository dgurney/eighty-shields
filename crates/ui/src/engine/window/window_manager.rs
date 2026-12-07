//! The window manager: the root windows, front to back, the drawing order
//! that `windows_update` makes of the shown windows, back to front, and
//! each window's clipping rectangle, its frame's on the screen cut by its
//! parents'.

use civ3_engine::regions::{UiRect, WindowId};

use crate::dispatch;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::window::window_geometry::descendant;
use crate::engine::window::window_helpers::jgl_surface_of;
use crate::engine::window::window_statics::screen_surface_ended;
use crate::state::UiCx;

/// A root of flag 0x2000000 stays at the back.
const STAYS_BACK: u32 = 0x2000000;
/// A child of flag 0x20 is drawn after its siblings, over them, and takes
/// its parent's clip as its own; one of 0x8000 is clipped by its parent's
/// outer rectangle rather than its client area.
const OVER_SIBLINGS: u32 = 0x20;
const CLIPPED_BY_FRAME: u32 = 0x8000;

fn root(cx: &UiCx<'_>, i: i32) -> Option<WindowId> {
	cx.ui.window_roots[i as usize]
}

/// The roots 0..i-1 moved one place back, and the window at the front.
fn to_front(cx: &mut UiCx<'_>, mut i: i32, window: WindowId) {
	while i > 0 {
		cx.ui.window_roots[i as usize] = cx.ui.window_roots[i as usize - 1];
		i -= 1;
	}
	cx.ui.window_roots[0] = Some(window);
}

/// The screen surface's clip (its jgl surface's bounds, slot 0xd4). The exit
/// destroys the surface before the roots that are still open, whose ends
/// refresh the clips; its destructor's release has cleared the field the
/// original reads then, so none.
fn screen_bounds(cx: &mut UiCx<'_>) -> Option<UiRect> {
	if screen_surface_ended(cx) {
		return None;
	}
	let screen = SurfaceAt::Engine(cx.ui.window_screen_surface);
	let surface = jgl_surface_of(cx, screen)?;
	Some(*cx.es.jgl_state.surfaces[surface].bounds_rect())
}

/// A rectangle's size from its origin, as the original subtracts: 32-bit.
fn extent(left: i32, top: i32, right: i32, bottom: i32) -> UiRect {
	UiRect {
		left: 0,
		top: 0,
		right: right - left,
		bottom: bottom - top,
	}
}

impl Window {
	/// A window put at the top: in its parent's children, or of the roots.
	pub fn register_window(cx: &mut UiCx<'_>, id: WindowId) {
		match cx.ui.windows.window(id).parent {
			Some(parent) => {
				Window::raise_child(cx, parent, Some(id));
			}
			None => window_raise_root(cx, Some(id)),
		}
	}
}

/// A new root, at the front unless it stays at the back.
pub fn window_register_root(cx: &mut UiCx<'_>, window: Option<WindowId>) {
	let Some(window) = window else {
		return;
	};
	let count = cx.ui.window_root_count;
	if cx.ui.windows.window(window).flags & STAYS_BACK != 0 {
		cx.ui.window_roots[count as usize] = Some(window);
	} else {
		to_front(cx, count, window);
	}
	cx.ui.window_root_count = count + 1;
}

/// A root taken out of the roots, then closed (its slot 8); the count goes
/// down before the close, the array closes up after it.
pub fn window_unregister_root(cx: &mut UiCx<'_>, window: Option<WindowId>) {
	let Some(window) = window else {
		return;
	};
	let mut i = 0;
	while i < cx.ui.window_root_count && root(cx, i) != Some(window) {
		i += 1;
	}
	if i >= cx.ui.window_root_count {
		return;
	}
	cx.ui.window_root_count -= 1;
	dispatch::close(cx, window);
	while i < cx.ui.window_root_count {
		cx.ui.window_roots[i as usize] = cx.ui.window_roots[i as usize + 1];
		i += 1;
	}
}

/// A root brought to the front, then the drawing order made again.
pub fn window_raise_root(cx: &mut UiCx<'_>, window: Option<WindowId>) {
	let Some(window) = window else {
		return;
	};
	if cx.ui.windows.window(window).flags & STAYS_BACK != 0 {
		return;
	}
	for i in 0..cx.ui.window_root_count {
		if root(cx, i) == Some(window) {
			to_front(cx, i, window);
			break;
		}
	}
	windows_update(cx);
}

impl Window {
	/// The shown windows under `window`, then it, appended to the drawing
	/// order: its children last to first as the array holds them, those
	/// over their siblings after the others (where the window owns its
	/// drawing). The original also stops at a window named at
	/// ui_defaults+0x18, which nothing sets.
	pub fn append_drawing_order(cx: &mut UiCx<'_>, id: WindowId) {
		let count = cx.ui.windows.window(id).descendant_count;
		for i in 0..count {
			let child = descendant(cx.ui.windows.window(id), i);
			if cx.ui.windows.window(child).flags & OVER_SIBLINGS == 0
				&& Window::is_shown(cx, child) != 0
			{
				Window::append_drawing_order(cx, child);
			}
		}
		let count = cx.ui.windows.window(id).descendant_count;
		for i in 0..count {
			let window = cx.ui.windows.window(id);
			if window.routing_root != Some(id) {
				continue;
			}
			let child = descendant(window, i);
			if cx.ui.windows.window(child).flags & OVER_SIBLINGS != 0
				&& Window::is_shown(cx, child) != 0
			{
				Window::append_drawing_order(cx, child);
			}
		}
		if Window::is_shown(cx, id) != 0 {
			let count = cx.ui.window_drawing_count;
			cx.ui.window_drawing_order[count as i32 as usize] = Some(id);
			cx.ui.window_drawing_count = count + 1;
		}
	}
}

/// Every open root's clip from the screen's (its surface's slot 0xd0).
/// With no screen surface, which only the shutdown's release of jgl leaves
/// (the exit's destruction of open roots), the original passes a rectangle
/// it never set; this one passes an empty one. Only the roots being
/// destroyed get that clip, and nothing draws them again: every
/// presentation goes through jgl (`Form::blit`'s slot 0x30).
pub fn windows_refresh_clips(cx: &mut UiCx<'_>) {
	let mut screen = screen_bounds(cx).unwrap_or_default();
	for i in 0..cx.ui.window_root_count {
		let window = root(cx, i).expect("a root below the count is set");
		if cx.ui.windows.window(window).style & Window::OPEN_STYLE != 0 {
			Window::update_clip(cx, window, &mut screen);
		}
	}
}

/// The drawing order made anew from the open roots, back to front, then
/// the clips.
pub fn windows_update(cx: &mut UiCx<'_>) {
	cx.ui.window_drawing_count = 0;
	for i in 0..cx.ui.window_root_count {
		let window = root(cx, i).expect("a root below the count is set");
		if cx.ui.windows.window(window).style & Window::OPEN_STYLE != 0 {
			Window::append_drawing_order(cx, window);
		}
	}
	windows_refresh_clips(cx);
}

impl Window {
	/// The window's frame and client area invalidated, then cut by
	/// `enclosing` for its children; a shown window keeps `enclosing` as its
	/// clip if it is drawn over its siblings, the screen surface's clip
	/// otherwise.
	pub fn update_clip(cx: &mut UiCx<'_>, id: WindowId, enclosing: &mut UiRect) {
		let window = cx.ui.windows.window(id);
		let mut outer = extent(window.left, window.top, window.right, window.bottom);
		Window::invalidate_child(cx, id, &mut outer);
		let window = cx.ui.windows.window(id);
		let mut inner = extent(
			window.area_left,
			window.area_top,
			window.area_right,
			window.area_bottom,
		);
		Window::invalidate(cx, id, &mut inner);
		let mut inner = inner.intersect(*enclosing);
		let mut outer = outer.intersect(*enclosing);
		let count = cx.ui.windows.window(id).descendant_count;
		for i in 0..count {
			let child = descendant(cx.ui.windows.window(id), i);
			if Window::shown(cx, child) == 0 {
				continue;
			}
			if cx.ui.windows.window(child).flags & CLIPPED_BY_FRAME != 0 {
				Window::update_clip(cx, child, &mut outer);
			} else {
				Window::update_clip(cx, child, &mut inner);
			}
		}
		if Window::shown(cx, id) == 0 {
			return;
		}
		if cx.ui.windows.window(id).flags & OVER_SIBLINGS != 0 {
			cx.ui.windows.window_mut(id).clip_area = *enclosing;
			return;
		}
		let Some(bounds) = screen_bounds(cx) else {
			return;
		};
		cx.ui.windows.window_mut(id).clip_area = bounds;
	}

	/// The window moved to (x, y), its frame's corner if it has one, else
	/// its client area's, then its clip made again.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) -> u32 {
		let window = cx.ui.windows.window_mut(id);
		if window.style & Window::CHILD != 0 {
			let dx = x as i32 - window.left;
			let dy = y as i32 - window.top;
			window.left += dx;
			window.right += dx;
			window.top += dy;
			window.bottom += dy;
		} else {
			let dx = x as i32 - window.area_left;
			let dy = y as i32 - window.area_top;
			window.area_left += dx;
			window.area_right += dx;
			window.area_top += dy;
			window.area_bottom += dy;
		}
		let mut clip = cx.ui.windows.window(id).clip_area;
		Window::update_clip(cx, id, &mut clip);
		0
	}

	/// The window moved to the middle of the screen, in its parent's
	/// coordinates where it has one.
	pub fn center(cx: &mut UiCx<'_>, id: WindowId) {
		let window = cx.ui.windows.window(id);
		let framed = window.style & Window::CHILD != 0;
		let (left, right, top, bottom) = if framed {
			(window.left, window.right, window.top, window.bottom)
		} else {
			(
				window.area_left,
				window.area_right,
				window.area_top,
				window.area_bottom,
			)
		};
		let width = crate::controls::window::screen_width(cx);
		let x = (left as u32 - right as u32 + width as u32) as i32 / 2;
		let height = crate::controls::window::screen_height(cx);
		let y = (top as u32 - bottom as u32 + height as u32) as i32 / 2;
		let (mut target_x, mut target_y) = (x, y);
		if let Some(parent) = cx.ui.windows.window(id).parent {
			Window::from_screen(cx, parent, &mut target_x, &mut target_y);
		}
		Window::r#move(cx, id, target_x as u32, target_y as u32);
	}
}

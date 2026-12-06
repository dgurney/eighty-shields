//! The pointer: the window it is over, found from the windows that hold it,
//! the modal window or the roots by a hit test of each window's tree (its
//! frame's transparent pixels excluded), and the cursor that window shows:
//! a sprite of its own drawn by the engine over the hidden system cursor, a
//! system cursor, or a resize cursor over its frame's edges.

use civ3_base::Fields;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::ui::map::regions::rect_contains;
use civ3_jgl::graphsy::Graphsy;
use civ3_window::input::{self, cursor};

use crate::dispatch;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::window::window_geometry::descendant;
use crate::engine::window::window_helpers::{jgl_surface_of, surface_height, surface_width};
use crate::engine::window::window_tooltip::{window_cursor_erase, window_present_rectangle};
use crate::state::UiCx;

/// A screen point the window system keeps (`pointer_screen`,
/// `window_cursor_hotspot`).
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct PointerPosition {
	pub x: i32,
	pub y: i32,
}

const titled: u32 = 0x10;
const untitled: u32 = 0x400000;

fn open(cx: &UiCx<'_>, w: WindowId) -> bool {
	cx.ui.windows.window(w).style & Window::open_style != 0
}

fn key(cx: &UiCx<'_>) -> u32 {
	cx.es.color_key & 0x7fffffff
}

fn pixel(cx: &mut UiCx<'_>, surface: SurfaceAt, x: i32, y: i32) -> u32 {
	cx.with_surface(surface, |calls, s| {
		s.get_pixel(
			civ3_engine::pcx::SurfaceOwner::es(calls),
			x as u32,
			y as u32,
		)
	})
}

/// The window under the screen point (*x, *y), which it converts to that
/// window's coordinates: the windows that hold the pointer first (the
/// hovered ones, then those that hold the input; one that has closed is
/// forgotten), then the modal window and its companion, or else the roots,
/// front first, by `Window::hit_test`. A window found in its frame is
/// answered as itself, one found in its client area as its drawing owner.
pub fn window_at_pointer(cx: &mut UiCx<'_>, px: &mut i32, py: &mut i32) -> Option<WindowId> {
	cx.ui.pointer_screen = PointerPosition { x: *px, y: *py };
	let saved = cx.ui.pointer_screen;
	let state = &cx.ui.ui_defaults;
	let (mut held2, mut input1, mut input2) = (
		state.secondary_hovered_window,
		state.input_holder,
		state.secondary_input_holder,
	);
	loop {
		if let Some(held) = cx.ui.ui_defaults.hovered_window {
			if open(cx, held) {
				Window::from_screen(cx, held, px, py);
				cx.ui.ui_defaults.pointer_in_frame = 0;
				if let Some(result) = cx.ui.ui_defaults.hovered_window {
					return Some(result);
				}
				break;
			}
			cx.ui.ui_defaults.hovered_window = None;
			continue;
		}
		if let Some(held) = held2 {
			if open(cx, held) {
				Window::origin_from_screen(cx, held, px, py);
				cx.ui.ui_defaults.pointer_in_frame = 1;
				if let Some(result) = cx.ui.ui_defaults.secondary_hovered_window {
					return Some(result);
				}
				break;
			}
			held2 = None;
			cx.ui.ui_defaults.secondary_hovered_window = None;
			continue;
		}
		if let Some(holder) = input1 {
			if open(cx, holder) {
				Window::from_screen(cx, holder, px, py);
				cx.ui.ui_defaults.pointer_in_frame = 0;
				if let Some(result) = cx.ui.ui_defaults.input_holder {
					return Some(result);
				}
				break;
			}
			input1 = None;
			cx.ui.ui_defaults.input_holder = None;
			continue;
		}
		if let Some(holder) = input2 {
			if open(cx, holder) {
				Window::origin_from_screen(cx, holder, px, py);
				cx.ui.ui_defaults.pointer_in_frame = 1;
				if let Some(result) = cx.ui.ui_defaults.secondary_input_holder {
					return Some(result);
				}
				break;
			}
			input2 = None;
			cx.ui.ui_defaults.secondary_input_holder = None;
			continue;
		}
		break;
	}
	let mut found = None;
	if let Some(modal) = cx.ui.ui_defaults.modal_window {
		Window::origin_from_screen(cx, modal, px, py);
		let modal = cx.ui.ui_defaults.modal_window.expect("the modal window");
		found = Window::hit_test(cx, modal, px, py);
		if found.is_none()
			&& let Some(other) = cx.ui.ui_defaults.modal_other
		{
			*px = saved.x;
			*py = saved.y;
			Window::origin_from_screen(cx, other, px, py);
			let other = cx.ui.ui_defaults.modal_other.expect("the modal companion");
			found = Window::hit_test(cx, other, px, py);
		}
		if found.is_none() {
			*px = saved.x;
			*py = saved.y;
			let modal = cx.ui.ui_defaults.modal_window.expect("the modal window");
			Window::from_screen(cx, modal, px, py);
			cx.ui.ui_defaults.pointer_in_frame = 0;
			found = cx.ui.ui_defaults.modal_window;
		}
	} else {
		let mut i = 0;
		while i < cx.ui.window_root_count {
			let root = cx.ui.window_roots[i as usize].expect("a root below the count is set");
			found = Window::hit_test(cx, root, px, py);
			if found.is_some() {
				break;
			}
			i += 1;
		}
	}
	if let Some(window) = found
		&& cx.ui.ui_defaults.pointer_in_frame == 0
	{
		found = cx.ui.windows.window(window).routing_root;
	}
	found
}

/// The window's outer rectangle or client area.
fn outer(w: &Window) -> UiRect {
	UiRect {
		left: w.left,
		top: w.top,
		right: w.right,
		bottom: w.bottom,
	}
}

fn area(w: &Window) -> UiRect {
	UiRect {
		left: w.area_left,
		top: w.area_top,
		right: w.area_right,
		bottom: w.area_bottom,
	}
}

impl Window {
	/// The window of `window`'s tree that the point (*x, *y) is over, in
	/// its parent's coordinates (those of the screen for a window not drawn
	/// in its parent, flag 0x20), converted to the found window's own: its
	/// children drawn in it first (back to front as they are listed), then
	/// its frame (in_frame set; a frame of sprites is not hit where its pixel
	/// is the colour key), its children drawn over it and itself, unless it
	/// lets the pointer through (flag 2) or, as a form of flag 0x1000000
	/// (not 0x100), its surface's pixel there is the colour key, or 0 where
	/// it is blended. Where nothing is hit the point is put back.
	pub fn hit_test(
		cx: &mut UiCx<'_>,
		id: WindowId,
		px: &mut i32,
		py: &mut i32,
	) -> Option<WindowId> {
		if Window::shown(cx, id) == 0 {
			return None;
		}
		let (sx, sy) = (*px, *py);
		let restore = |px: &mut i32, py: &mut i32| {
			*px = sx;
			*py = sy;
			None
		};
		let shift = |px: &mut i32, py: &mut i32, dx: i32, dy: i32| {
			*px -= dx;
			*py -= dy;
		};
		if cx.ui.windows.window(id).flags & 0x20 == 0 {
			let point = cx.ui.pointer_screen;
			*px = point.x;
			*py = point.y;
		}
		let count = cx.ui.windows.window(id).descendant_count;
		for i in 0..count {
			let child = descendant(cx.ui.windows.window(id), i);
			if cx.ui.windows.window(child).flags & 0x20 != 0 {
				continue;
			}
			if let Some(hit) = Window::hit_test(cx, child, px, py) {
				return Some(hit);
			}
		}
		// The children drawn over the window: those clipped by its frame
		// (flag 0x8000) as its frame is tested, the others after it.
		let over = |cx: &mut UiCx<'_>, px: &mut i32, py: &mut i32, framed: bool| {
			let count = cx.ui.windows.window(id).descendant_count;
			for i in 0..count {
				let w = cx.ui.windows.window(id);
				if Some(id) != w.routing_root {
					continue;
				}
				let child = descendant(w, i);
				let f = cx.ui.windows.window(child).flags;
				if (f & 0x8000 != 0) == framed
					&& f & 0x20 != 0
					&& let Some(hit) = Window::hit_test(cx, child, px, py)
				{
					return Some(hit);
				}
			}
			None
		};
		let w = cx.ui.windows.window(id);
		if w.style & Window::child == 0 {
			if !rect_contains(*px, *py, &area(w)) {
				return restore(px, py);
			}
			shift(px, py, w.area_left, w.area_top);
		} else {
			if !rect_contains(*px, *py, &outer(w)) {
				return restore(px, py);
			}
			shift(px, py, w.left, w.top);
			if let Some(r) = over(cx, px, py, true) {
				return Some(r);
			}
			let w = cx.ui.windows.window(id);
			if !rect_contains(*px, *py, &area(w)) {
				if dispatch::has_drawing_surface(cx, id)
					&& cx.ui.windows.window(id).flags & 0x10000000 != 0
				{
					let w = cx.ui.windows.window(id);
					let top = if w.flags & titled != 0 && w.flags & untitled == 0 {
						w.frame_width
					} else {
						w.frame_top
					};
					let bottom = if w.frame_bottom == -1 {
						w.frame_top
					} else {
						w.frame_bottom
					};
					let at_y = *py;
					let x = *px;
					let surfaces = w.frame_surfaces;
					let (wl, wt, wr, wb, frame_top) =
						(w.left, w.top, w.right, w.bottom, w.frame_top);
					let surface = |i: usize| {
						SurfaceAt::Engine(
							surfaces[i].expect("a made window has its frame's surfaces"),
						)
					};
					let p = if at_y < top {
						pixel(cx, surface(0), x, at_y)
					} else if at_y > wb - wt - bottom {
						pixel(cx, surface(3), x, wt - wb + at_y + bottom)
					} else if x < frame_top {
						pixel(cx, surface(2), x, at_y - top)
					} else {
						pixel(cx, surface(1), frame_top - wr + wl + x, at_y - top)
					};
					if p == key(cx) {
						shift(px, py, 0 - wl, 0 - wt);
						return restore(px, py);
					}
				}
				cx.ui.ui_defaults.pointer_in_frame = 1;
				return Some(id);
			}
			let w = cx.ui.windows.window(id);
			shift(px, py, w.area_left, w.area_top);
		}
		cx.ui.ui_defaults.pointer_in_frame = 0;
		if let Some(r) = over(cx, px, py, false) {
			return Some(r);
		}
		let flags = cx.ui.windows.window(id).flags;
		if flags & 2 != 0 {
			return restore(px, py);
		}
		if !dispatch::has_drawing_surface(cx, id) || flags & 0x1000000 == 0 || flags & 0x100 != 0 {
			return Some(id);
		}
		let p = pixel(cx, SurfaceAt::Form(id), *px, *py);
		if p == key(cx) {
			return restore(px, py);
		}
		if cx.ui.windows.window(id).blit_alpha == 0 || p != 0 {
			return Some(id);
		}
		restore(px, py)
	}
}

/// The cursor at the pointer's place (x, y, or where jgl says the pointer
/// is for -1) over `window` (none: the window at the pointer): the arrow
/// over no window; a window's sprite drawn by the engine, the system cursor
/// hidden, its background saved and the rectangle joined to the dirty one,
/// presented at once where `present` is set; or its system cursor. Over a
/// window's frame (or anywhere on one of flag 0x4000000) its slot 0x144
/// says which part, and the frame's edges and corners show the resize
/// cursors, its caption the arrow.
pub fn window_cursor_update(
	cx: &mut UiCx<'_>,
	window: Option<WindowId>,
	present: u32,
	x: i32,
	y: i32,
) {
	let (mut lx, mut ly) = (0, 0);
	if x != -1 && y != -1 {
		lx = x;
		ly = y;
	} else if cx.es.window_graphics().is_some() {
		Graphsy::screen_to_client(cx, &mut lx, &mut ly);
	} else {
		// With no graphics object the original leaves the point unset.
		lx = 0;
		ly = 0;
	}
	let (mut xs, mut ys) = (lx, ly);
	let window = match window {
		None => window_at_pointer(cx, &mut xs, &mut ys),
		Some(window) => {
			Window::origin_from_screen(cx, window, &mut xs, &mut ys);
			Some(window)
		}
	};
	let system = |cx: &mut UiCx<'_>, name: u32| {
		cx.ui.window_cursor_sprite = None;
		input::set_cursor(name);
	};
	let Some(w) = window else {
		window_cursor_erase(cx, 1);
		system(cx, cursor::ARROW);
		return;
	};
	if cx.ui.ui_defaults.pointer_in_frame == 0 && cx.ui.windows.window(w).flags & 0x4000000 == 0 {
		if let Some(image) = cx.ui.windows.window(w).cursor_image {
			if cx.ui.window_cursor_sprite.is_none() {
				while input::show_cursor(false) >= 0 {}
			} else {
				window_cursor_erase(cx, 0);
			}
			if Some(image) != cx.ui.window_cursor_sprite {
				let sprite = &cx.es.sprites[image];
				cx.ui.window_cursor_width = sprite.width as u32;
				cx.ui.window_cursor_height = sprite.height as u32;
				let window = cx.ui.windows.window(w);
				cx.ui.window_cursor_hotspot = PointerPosition {
					x: window.cursor_x,
					y: window.cursor_y,
				};
				let pending = SurfaceAt::Engine(cx.ui.window_pending_surface);
				let (cw, ch) = (cx.ui.window_cursor_width, cx.ui.window_cursor_height);
				let before_width = if jgl_surface_of(cx, pending).is_some() {
					surface_width(cx, pending)
				} else {
					0
				};
				let mut same = before_width == cw;
				if same {
					let height = if jgl_surface_of(cx, pending).is_some() {
						surface_height(cx, pending)
					} else {
						0
					};
					same = height == ch;
				}
				if !same {
					cx.with_surface(pending, |calls, s| {
						s.init(calls, cw, ch, 0, 1, 0, 0);
					});
				}
			}
			let hotspot = cx.ui.window_cursor_hotspot;
			let cx_ = lx - hotspot.x;
			let cy = ly - hotspot.y;
			cx.ui.window_cursor_x = cx_;
			cx.ui.window_cursor_y = cy;
			cx.ui.window_cursor_sprite = Some(image);
			let (cw, ch) = (cx.ui.window_cursor_width, cx.ui.window_cursor_height);
			let screen = SurfaceAt::Engine(cx.ui.window_screen_surface);
			let pending = SurfaceAt::Engine(cx.ui.window_pending_surface);
			cx.with_surfaces(screen, pending, |calls, screen, pending| {
				screen.copy_area(
					civ3_engine::pcx::SurfaceOwner::es(calls),
					Some(pending),
					cx_ as u32,
					cy as u32,
					0,
					0,
					cw,
					ch,
				);
			});
			let r = UiRect {
				left: cx_,
				top: cy,
				right: (cw + cx_ as u32) as i32,
				bottom: (ch + cy as u32) as i32,
			};
			cx.ui.window_cursor_dirty = r.united(cx.ui.window_cursor_dirty);
			if present == 0 {
				return;
			}
			let was = cx.ui.ui_defaults.presenting;
			cx.ui.ui_defaults.presenting = 1;
			let mut dirty = cx.ui.window_cursor_dirty;
			window_present_rectangle(cx, Some(&mut dirty));
			cx.ui.window_cursor_dirty = dirty;
			cx.ui.ui_defaults.presenting = was;
			cx.ui.window_cursor_dirty.left = cx.ui.window_cursor_dirty.right;
			return;
		}
		if cx.ui.window_cursor_sprite.is_some() {
			window_cursor_erase(cx, 1);
			while input::show_cursor(true) < 1 {}
		}
		cx.ui.window_cursor_sprite = None;
		if let Some(handle) = cx.ui.windows.window(w).cursor_214 {
			match handle {}
		}
		let name = cx.ui.windows.window(w).system_cursor;
		input::set_cursor(if name != 0 { name } else { cursor::ARROW });
		return;
	}
	let part = dispatch::hit_frame(cx, w, xs, ys);
	let name = match part {
		-2 | -1 | 1 => return,
		0 | 2 => {
			window_cursor_erase(cx, 1);
			cx.ui.window_resize_cursor = 1;
			system(cx, cursor::ARROW);
			return;
		}
		10 | 11 => cursor::SIZE_WE,
		12 | 15 => cursor::SIZE_NS,
		13 | 17 => cursor::SIZE_NWSE,
		14 | 16 => cursor::SIZE_NESW,
		_ => {
			window_cursor_erase(cx, 1);
			system(cx, cursor::ARROW);
			return;
		}
	};
	window_cursor_erase(cx, 1);
	cx.ui.window_cursor_sprite = None;
	cx.ui.window_resize_cursor = 1;
	input::set_cursor(name);
}

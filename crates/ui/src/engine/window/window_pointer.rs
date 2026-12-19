//! The pointer: the window it is over, found from the windows that hold it,
//! the modal window or the roots by a hit test of each window's tree (its
//! frame's transparent pixels excluded), and the cursor that window shows:
//! a sprite drawn by SDL or by the engine over the hidden system cursor, a
//! system cursor, or a resize cursor over its frame's edges.

use civ3_base::Fields;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::ui::map::regions::rect_contains;
use civ3_jgl::graphsy::JglSystem;
use civ3_window::input::{self, cursor};

use crate::dispatch;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::window::window_drawing::{frame_bottom, frame_top};
use crate::engine::window::window_geometry::descendant;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::engine::window::window_tooltip::{window_cursor_erase, window_present_rectangle};
use crate::engine::window_state::WindowSystemState;
use crate::state::UiCx;

/// A screen point the window system keeps (`pointer_screen`,
/// `current_cursor_hotspot`).
#[derive(Fields, Clone, Copy, Debug, Default, PartialEq, Eq)]
#[save(none)]
pub struct PointerPosition {
	pub x: i32,
	pub y: i32,
}

/// The windows that hold the pointer, in the order they are asked (the
/// hovered ones, then those that hold the input), each with whether it
/// takes the point in its frame's coordinates.
type Holder = fn(&mut WindowSystemState) -> &mut Option<WindowId>;
const HOLDERS: [(Holder, bool); 4] = [
	(|state| &mut state.internal_capture, false),
	(|state| &mut state.nc_internal_capture, true),
	(|state| &mut state.mouse_capture, false),
	(|state| &mut state.nc_mouse_capture, true),
];

fn open(cx: &UiCx<'_>, w: WindowId) -> bool {
	cx.ui.windows.window(w).style & Window::OPEN_STYLE != 0
}

fn key(cx: &UiCx<'_>) -> u32 {
	cx.es.color_key & 0x7fffffff
}

fn pixel(cx: &mut UiCx<'_>, surface: SurfaceAt, x: i32, y: i32) -> u32 {
	cx.with_surface(surface, |calls, s| {
		s.get_pixel(civ3_engine::pcx::BufferOwner::es(calls), x as u32, y as u32)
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
	for (slot, in_frame) in HOLDERS {
		let Some(held) = *slot(&mut cx.ui.window_system) else {
			continue;
		};
		if !open(cx, held) {
			*slot(&mut cx.ui.window_system) = None;
			continue;
		}
		if in_frame {
			Window::origin_from_screen(cx, held, px, py);
		} else {
			Window::from_screen(cx, held, px, py);
		}
		cx.ui.window_system.mouse_nonclient = u32::from(in_frame);
		return Some(held);
	}
	let found = match cx.ui.window_system.modal_window {
		Some(modal) => {
			Window::origin_from_screen(cx, modal, px, py);
			let mut found = Window::hit_test(cx, modal, px, py);
			if found.is_none()
				&& let Some(other) = cx.ui.window_system.co_modal
			{
				*px = saved.x;
				*py = saved.y;
				Window::origin_from_screen(cx, other, px, py);
				found = Window::hit_test(cx, other, px, py);
			}
			if found.is_none() {
				*px = saved.x;
				*py = saved.y;
				Window::from_screen(cx, modal, px, py);
				cx.ui.window_system.mouse_nonclient = 0;
				found = Some(modal);
			}
			found
		}
		// A hit test reads the windows and draws nothing, so the roots stay
		// as they are while it looks.
		None => (0..cx.ui.num_parents).find_map(|i| {
			let root = cx.ui.parents[i as usize].expect("a root below the count is set");
			Window::hit_test(cx, root, px, py)
		}),
	};
	match found {
		Some(window) if cx.ui.window_system.mouse_nonclient == 0 => {
			cx.ui.windows.window(window).routing_root
		}
		found => found,
	}
}

/// The window's outer rectangle or client area.
fn outer(window: &Window) -> UiRect {
	UiRect {
		left: window.left,
		top: window.top,
		right: window.right,
		bottom: window.bottom,
	}
}

fn area(window: &Window) -> UiRect {
	UiRect {
		left: window.area_left,
		top: window.area_top,
		right: window.area_right,
		bottom: window.area_bottom,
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
		if cx.ui.windows.window(id).flags & Window::OVER_SIBLINGS == 0 {
			let point = cx.ui.pointer_screen;
			*px = point.x;
			*py = point.y;
		}
		let count = cx.ui.windows.window(id).descendant_count;
		for i in 0..count {
			let child = descendant(cx.ui.windows.window(id), i);
			if cx.ui.windows.window(child).flags & Window::OVER_SIBLINGS != 0 {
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
				let window = cx.ui.windows.window(id);
				if Some(id) != window.routing_root {
					continue;
				}
				let child = descendant(window, i);
				let window_data = cx.ui.windows.window(child).flags;
				if (window_data & 0x8000 != 0) == framed
					&& window_data & 0x20 != 0
					&& let Some(hit) = Window::hit_test(cx, child, px, py)
				{
					return Some(hit);
				}
			}
			None
		};
		let window = cx.ui.windows.window(id);
		if window.style & Window::CHILD == 0 {
			if !rect_contains(*px, *py, &area(window)) {
				return restore(px, py);
			}
			shift(px, py, window.area_left, window.area_top);
		} else {
			if !rect_contains(*px, *py, &outer(window)) {
				return restore(px, py);
			}
			shift(px, py, window.left, window.top);
			if let Some(r) = over(cx, px, py, true) {
				return Some(r);
			}
			let w = cx.ui.windows.window(id);
			if !rect_contains(*px, *py, &area(w)) {
				if dispatch::is_graphic_window(cx, id)
					&& cx.ui.windows.window(id).flags & 0x10000000 != 0
				{
					let window = cx.ui.windows.window(id);
					let (top, bottom) = (frame_top(window), frame_bottom(window));
					let at_y = *py;
					let x = *px;
					let surfaces = window.frame_surfaces;
					let (wl, wt, wr, wb, frame_top) = (
						window.left,
						window.top,
						window.right,
						window.bottom,
						window.frame_top,
					);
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
						shift(px, py, -wl, -wt);
						return restore(px, py);
					}
				}
				cx.ui.window_system.mouse_nonclient = 1;
				return Some(id);
			}
			let window = cx.ui.windows.window(id);
			shift(px, py, window.area_left, window.area_top);
		}
		cx.ui.window_system.mouse_nonclient = 0;
		if let Some(r) = over(cx, px, py, false) {
			return Some(r);
		}
		let flags = cx.ui.windows.window(id).flags;
		if flags & 2 != 0 {
			return restore(px, py);
		}
		if !dispatch::is_graphic_window(cx, id) || flags & 0x1000000 == 0 || flags & 0x100 != 0 {
			return Some(id);
		}
		let p = pixel(cx, SurfaceAt::Form(id), *px, *py);
		if p == key(cx) {
			return restore(px, py);
		}
		if cx.ui.windows.window(id).dest_table == 0 || p != 0 {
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
	present: bool,
	x: i32,
	y: i32,
) {
	if civ3_window::display::is_phone() {
		return;
	}
	let (lx, ly) = if x != -1 && y != -1 {
		(x, y)
	} else {
		// With no graphics object the original leaves the point unset; it
		// stays (0, 0) here.
		let (mut lx, mut ly) = (0, 0);
		if cx.es.window_graphics().is_some() {
			JglSystem::get_cursor_pos(cx, &mut lx, &mut ly);
		}
		(lx, ly)
	};
	let (mut xs, mut ys) = (lx, ly);
	let window = match window {
		None => window_at_pointer(cx, &mut xs, &mut ys),
		Some(window) => {
			Window::origin_from_screen(cx, window, &mut xs, &mut ys);
			Some(window)
		}
	};
	let system = |cx: &mut UiCx<'_>, name: u32| {
		if let Some(rect) = cx.ui.native_cursor_rect.take() {
			input::clear_color_cursor();
			civ3_window::display::charge_cursor_blit(rect.into());
			while input::show_cursor(true) < 1 {}
		}
		cx.ui.current_cursor_sprite = None;
		input::set_cursor(name);
	};
	let Some(w) = window else {
		window_cursor_erase(cx, true);
		system(cx, cursor::ARROW);
		return;
	};
	if cx.ui.window_system.mouse_nonclient == 0 && cx.ui.windows.window(w).flags & 0x4000000 == 0 {
		if let Some(image) = cx.ui.windows.window(w).cursor_image {
			let window = cx.ui.windows.window(w);
			let hotspot = PointerPosition {
				x: window.cursor_x,
				y: window.cursor_y,
			};
			let (cx_, cy) = (lx - hotspot.x, ly - hotspot.y);
			let sprite = &cx.es.sprites[image];
			let (cw, ch) = (sprite.width as u32, sprite.height as u32);
			let pointer_rect = UiRect {
				left: cx_,
				top: cy,
				right: cx_ + cw as i32,
				bottom: cy + ch as i32,
			};
			if cx.ui.current_cursor_sprite.is_none() && cx.ui.native_cursor_rect.is_none() {
				while input::show_cursor(false) >= 0 {}
			}
			if present
				&& !civ3_core::clock::deterministic()
				&& let Some(index) = cx.ui.cursor_sprites.iter().position(|&s| s == image)
				&& input::use_color_cursor(index, (hotspot.x, hotspot.y))
			{
				if cx.ui.current_cursor_sprite.is_some() {
					window_cursor_erase(cx, true);
					cx.ui.current_cursor_sprite = None;
				}
				let old = cx
					.ui
					.native_cursor_rect
					.replace(pointer_rect)
					.unwrap_or_default();
				JglSystem::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
				civ3_window::display::charge_cursor_blit(pointer_rect.united(old).into());
				return;
			}
			if let Some(old) = cx.ui.native_cursor_rect.take() {
				input::clear_color_cursor();
				cx.ui.cursor_dirty_rect = cx.ui.cursor_dirty_rect.united(old);
			}
			// A repeated motion or wheel event can land on the same game
			// pixel. Keep dispatching it, but leave the saved background alone.
			if present
				&& cx.ui.current_cursor_sprite == Some(image)
				&& cx.ui.current_cursor_hotspot == hotspot
				&& (cx.ui.current_cursor_x, cx.ui.current_cursor_y) == (cx_, cy)
				&& cx.ui.cursor_dirty_rect.empty()
				&& cx.ui.bubble_text.is_none()
			{
				JglSystem::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
				civ3_window::display::charge_cursor_blit(pointer_rect.into());
				return;
			}
			window_cursor_erase(cx, false);
			if Some(image) != cx.ui.current_cursor_sprite {
				cx.ui.current_cursor_width = cw;
				cx.ui.current_cursor_height = ch;
				let pending = SurfaceAt::Engine(cx.ui.window_pending_surface);
				let same = surface_width(cx, pending) == cw && surface_height(cx, pending) == ch;
				if !same {
					cx.with_surface(pending, |calls, s| {
						s.init(calls, cw, ch, 0, 1, 0);
					});
				}
			}
			cx.ui.current_cursor_hotspot = hotspot;
			cx.ui.current_cursor_x = cx_;
			cx.ui.current_cursor_y = cy;
			cx.ui.current_cursor_sprite = Some(image);
			let screen = SurfaceAt::Engine(cx.ui.window_screen_surface);
			let pending = SurfaceAt::Engine(cx.ui.window_pending_surface);
			cx.with_surfaces(screen, pending, |calls, screen, pending| {
				screen.copy_area(
					civ3_engine::pcx::BufferOwner::es(calls),
					Some(pending),
					cx_ as u32,
					cy as u32,
					0,
					0,
					cw,
					ch,
				);
			});
			cx.ui.cursor_dirty_rect = pointer_rect.united(cx.ui.cursor_dirty_rect);
			if !present {
				return;
			}
			let was = cx.ui.window_system.animation_mode;
			cx.ui.window_system.animation_mode = 1;
			let dirty = cx.ui.cursor_dirty_rect;
			window_present_rectangle(cx, Some(&dirty));
			cx.ui.window_system.animation_mode = was;
			cx.ui.cursor_dirty_rect.left = cx.ui.cursor_dirty_rect.right;
			return;
		}
		if cx.ui.current_cursor_sprite.is_some() {
			window_cursor_erase(cx, true);
			while input::show_cursor(true) < 1 {}
		}
		let name = cx.ui.windows.window(w).system_cursor;
		system(cx, if name != 0 { name } else { cursor::ARROW });
		return;
	}
	let part = dispatch::on_nc_hit_test(cx, w, xs, ys);
	let name = match part {
		-2 | -1 | 1 => return,
		0 | 2 => {
			window_cursor_erase(cx, true);
			cx.ui.window_resize_cursor = 1;
			system(cx, cursor::ARROW);
			return;
		}
		10 | 11 => cursor::SIZE_WE,
		12 | 15 => cursor::SIZE_NS,
		13 | 17 => cursor::SIZE_NWSE,
		14 | 16 => cursor::SIZE_NESW,
		_ => {
			window_cursor_erase(cx, true);
			system(cx, cursor::ARROW);
			return;
		}
	};
	window_cursor_erase(cx, true);
	cx.ui.window_resize_cursor = 1;
	system(cx, name);
}

//! Small window methods: the cursor a window shows, its caption buttons'
//! release, its frame's surfaces, and the form's forwarders to its
//! surface and to the window's frame. With them, the reads of a surface's
//! jgl surface that the window system makes everywhere (`drawing_surface`
//! and its slots).

use civ3_engine::flc::SpriteRef;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::surface::SurfaceRef as JglSurfaceRef;

use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::window::window_pointer::window_cursor_update;
use crate::engine::window::window_tooltip::window_present_rectangle;
use crate::state::UiCx;

/// The surface's jgl surface (`drawing_surface`), where it has one that
/// jgl still holds.
pub(crate) fn jgl_surface_of(cx: &mut UiCx<'_>, at: SurfaceAt) -> Option<JglSurfaceRef> {
	let surface = at.get(cx).jgl_surface?;
	cx.es
		.jgl_state
		.surfaces
		.contains(surface)
		.then_some(surface)
}

/// Its jgl surface's width (slot 0xd8), or 0 without one.
pub(crate) fn surface_width(cx: &mut UiCx<'_>, at: SurfaceAt) -> u32 {
	match jgl_surface_of(cx, at) {
		Some(surface) => cx.es.jgl_state.surfaces[surface].get_width(),
		None => 0,
	}
}

/// Its jgl surface's height (slot 0xdc), or 0 without one.
pub(crate) fn surface_height(cx: &mut UiCx<'_>, at: SurfaceAt) -> u32 {
	match jgl_surface_of(cx, at) {
		Some(surface) => cx.es.jgl_state.surfaces[surface].get_height(),
		None => 0,
	}
}

/// Its jgl surface's bounds (slot 0xd4's RECT), or none without one.
pub(crate) fn surface_bounds(cx: &mut UiCx<'_>, at: SurfaceAt) -> Option<UiRect> {
	let surface = jgl_surface_of(cx, at)?;
	Some(*cx.es.jgl_state.surfaces[surface].bounds_rect())
}

/// Its jgl surface's clip (slot 0xc8), or none without one.
pub(crate) fn surface_clip(cx: &mut UiCx<'_>, at: SurfaceAt) -> Option<UiRect> {
	let surface = jgl_surface_of(cx, at)?;
	let mut clip = UiRect::default();
	cx.es.jgl_state.surfaces[surface].get_clip(&mut clip);
	Some(clip)
}

/// Its jgl surface's clip reset to the whole surface (slot 0xc4), where it
/// has one.
pub(crate) fn reset_clip(cx: &mut UiCx<'_>, at: SurfaceAt) {
	if let Some(surface) = jgl_surface_of(cx, at) {
		cx.es.jgl_state.surfaces[surface].reset_clip();
	}
}

/// The cursor's refresh at the pointer's place: cdecl (0, 1, -1, -1).
fn update_cursor(cx: &mut UiCx<'_>) {
	window_cursor_update(cx, None, 1, -1, -1);
}

impl Window {
	/// `int32_t hit_frame(int32_t, int32_t)`: which part of the window's
	/// frame the point (x, y) of its frame's coordinates is on, for the
	/// pointer's resize and move: a corner (13 top left, 14 top right, 16
	/// bottom left, 17 bottom right) or an edge (10 left, 11 right, 12 top,
	/// 15 bottom) within its resize width; else 2 for its caption (all of a
	/// window of flag 1, the title's height of one of flag 0x10, the caption
	/// height of one of flag 0x4000000), or 0.
	pub fn hit_frame(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
		let window = cx.ui.windows.window(id);
		if window.style & Window::CHILD != 0 {
			let edge = window.resize_hit_width;
			let right = (window.right as u32 - window.left as u32 - edge as u32) as i32;
			let bottom = (window.bottom as u32 - window.top as u32 - edge as u32) as i32;
			if x < edge && y < edge {
				return 13;
			}
			if x < edge && y > bottom {
				return 16;
			}
			if x > right && y < edge {
				return 14;
			}
			if x > right && y > bottom {
				return 17;
			}
			if x < edge {
				return 10;
			}
			if y < edge {
				return 12;
			}
			if x > right {
				return 11;
			}
			if y > bottom {
				return 15;
			}
		}
		let flags = window.flags;
		if flags & 1 != 0 {
			return 2;
		}
		if flags & 0x10 != 0 {
			return if y < window.frame_width { 2 } else { 0 };
		}
		if flags & 0x4000000 != 0 {
			return if y < window.caption_hit_height { 2 } else { 0 };
		}
		0
	}
}

impl Form {
	/// `void draw_frame()`: a form's slot 0x134, which the window's frame
	/// drawing is.
	pub fn draw_frame(cx: &mut UiCx<'_>, id: WindowId) {
		Window::draw_frame(cx, id);
	}
}

impl Window {
	/// A sprite as the window's cursor, with its hotspot. A null image
	/// keeps the old image and hotspot but still refreshes the cursor.
	pub fn set_cursor_image(
		cx: &mut UiCx<'_>,
		id: WindowId,
		image: Option<SpriteRef>,
		x: i32,
		y: i32,
	) -> u32 {
		let window = cx.ui.windows.window_mut(id);
		if window.cursor_image == image {
			return 0;
		}
		if image.is_some() {
			window.cursor_image = image;
			window.cursor_y = y;
			window.cursor_x = x;
		}
		update_cursor(cx);
		0
	}

	/// One of the system's cursors (the arrow's 0x7f00 on), in place of a
	/// sprite. Every caller passes a constant of that range; others are
	/// refused with 3.
	pub fn set_cursor(cx: &mut UiCx<'_>, id: WindowId, cursor: i32) -> u32 {
		if !(0x7f00..=0x7f8a).contains(&cursor) {
			return 3;
		}
		let window = cx.ui.windows.window_mut(id);
		window.cursor_image = None;
		window.system_cursor = cursor as u32;
		window.cursor_214 = None;
		update_cursor(cx);
		0
	}

	/// The caption's buttons deleted (their scalar deleting destructor, slot
	/// 0).
	pub fn clear_caption_buttons(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		for i in 0..3 {
			if let Some(button) = cx.ui.windows.window(id).caption_buttons[i] {
				dispatch::delete_instance(cx, button, 1);
				cx.ui.windows.window_mut(id).caption_buttons[i] = None;
			}
		}
		0
	}

	/// The frame's surfaces are drawn first (slot 0x138, with `which`), then
	/// the one of `which` is given: top, left, bottom, right in that order
	/// of the array's 0, 1, 3 and 2; none for another value, such as the -1
	/// of the progress dialog, its only caller.
	pub fn frame_surface(cx: &mut UiCx<'_>, id: WindowId, which: u32) -> Option<SurfaceAt> {
		dispatch::draw_frame_surfaces(cx, id, which as i32);
		const SLOTS: [usize; 4] = [0, 1, 3, 2];
		if which < 4 {
			cx.ui.windows.window(id).frame_surfaces[SLOTS[which as usize]].map(SurfaceAt::Engine)
		} else {
			None
		}
	}
}

impl Form {
	/// A form's fill of a rectangle of its surface.
	pub fn fill_rect(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: u32,
		y: u32,
		width: u32,
		height: u32,
		colour: u32,
	) -> u32 {
		let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
		surface.fill(cx.es, x, y, width, height, colour)
	}
}

/// The tooltip's rectangle presented again while one is shown.
pub fn window_present_pending(cx: &mut UiCx<'_>) -> u32 {
	if cx.ui.window_tooltip_text.is_some() {
		let mut box_ = cx.ui.window_pending_rectangle;
		window_present_rectangle(cx, Some(&mut box_));
		cx.ui.window_pending_rectangle = box_;
	}
	0
}

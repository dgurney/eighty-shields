//! The window's drawing: its frame's four surfaces made at its size and
//! drawn (bevelled edges, a background and the title), its background
//! drawn into the screen, and its frame's surfaces copied into the screen
//! around it.

use civ3_engine::pcx::{Clip, SurfaceRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::Graphsy;

use crate::dispatch;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::{
	reset_clip, surface_bounds, surface_clip, surface_height, surface_width,
};
use crate::state::UiCx;

const TITLED: u32 = 0x10;
const UNTITLED: u32 = 0x400000;

/// The frame's height above the client area: the title's for a window of
/// a title (flag 0x10, unless 0x400000), else the border's.
fn frame_top(w: &Window) -> i32 {
	if w.flags & TITLED != 0 && w.flags & UNTITLED == 0 {
		w.frame_width
	} else {
		w.frame_top
	}
}

/// And below it: the bottom border's, unless it is -1.
fn frame_bottom(w: &Window) -> i32 {
	if w.frame_bottom == -1 {
		w.frame_top
	} else {
		w.frame_bottom
	}
}

fn part(which: i32, n: i32) -> bool {
	which == -1 || which == n
}

fn rect(left: i32, top: i32, right: i32, bottom: i32) -> UiRect {
	UiRect {
		left,
		top,
		right,
		bottom,
	}
}

/// The screen surface's place.
fn screen(cx: &UiCx<'_>) -> SurfaceAt {
	SurfaceAt::Engine(cx.ui.window_screen_surface)
}

impl Window {
	/// `void draw_frame()`, slot 0x134: a framed window's four frame
	/// surfaces made again at its outer size (the top's and bottom's its
	/// width by the frame's heights, at least 1, the sides' the border's
	/// width by what is between), each in the default palette and cleared to
	/// the colour key, then drawn (slot 0x138 with -1).
	pub fn draw_frame(cx: &mut UiCx<'_>, id: WindowId) {
		civ3_engine::debug_trace::debug_trace();
		let w = cx.ui.windows.window(id);
		if w.style & Window::CHILD == 0 {
			return;
		}
		let top = frame_top(w).max(1);
		let bottom = frame_bottom(w).max(1);
		let make = |cx: &mut UiCx<'_>, at: Option<SurfaceRef>, width: i32, height: i32| {
			let at = SurfaceAt::Engine(at.expect("a made window has its frame's surfaces"));
			let palette = cx.ui.window_palette;
			let key = cx.es.color_key;
			cx.with_surface(at, |calls, surface| {
				surface.init(calls, width as u32, height as u32, 0, 1, 0, 0);
				let es = civ3_engine::pcx::SurfaceOwner::es(calls);
				surface.set_palette(es, palette);
				surface.clear(es, key);
			});
		};
		let w = cx.ui.windows.window(id);
		let (surfaces, width) = (w.frame_surfaces, w.right - w.left);
		make(cx, surfaces[0], width, top);
		let w = cx.ui.windows.window(id);
		if w.frame_bottom != 0 {
			make(cx, surfaces[3], width, bottom);
		}
		let w = cx.ui.windows.window(id);
		if w.frame_top != 0 {
			let side = w.bottom - w.top - bottom - top;
			let border = w.frame_top;
			make(cx, surfaces[2], border, side);
			make(cx, surfaces[1], border, side);
		}
		dispatch::draw_frame_surfaces(cx, id, -1);
	}

	/// `void draw_frame_surfaces(int32_t)`, slot 0x138 (which: -1 for all,
	/// or 0 top, 1 right, 2 bottom, 3 left): a framed window of a title or of
	/// flag 1 draws each of its frame surfaces as the part of its outer
	/// rectangle that the surface covers: the background sprite tiled, or
	/// the background colour; the outer bevel (light over dark) and the inner
	/// one around the client area, `margin` lines each; on the top the
	/// title, within the border, in the title's style and font, left, right
	/// or centred; each then given to slot 0x11c. The surfaces' clips are
	/// fetched into a local nothing reads.
	pub fn draw_frame_surfaces(cx: &mut UiCx<'_>, id: WindowId, which: i32) {
		let w = cx.ui.windows.window(id);
		if w.style & Window::CHILD == 0 || w.flags & 0x11 == 0 {
			return;
		}
		let top = frame_top(w);
		let bottom = frame_bottom(w);
		let width = w.right - w.left;
		let height = w.bottom - w.top;
		let inner_left = w.frame_top - 1;
		let inner_top = top - 1;
		let inner_right = w.area_right - w.area_left + 2 + inner_left;
		let inner_bottom = height - bottom - top + 2 + inner_top;
		let (margin, light, dark) = (w.frame_margin, w.frame_light, w.frame_dark);
		let surfaces = w.frame_surfaces;

		let fetch_clip = |cx: &mut UiCx<'_>, f: SurfaceAt| {
			surface_clip(cx, f);
		};
		// No window has a background sprite: each takes the windows'
		// defaults' one, which nothing sets. The original passes one to the
		// surface tiler, which would read the sprite as a surface; we abort
		// instead.
		let background = |cx: &mut UiCx<'_>, f: SurfaceAt| {
			let w = cx.ui.windows.window(id);
			if w.background_sprite.is_some() {
				civ3_core::log::fatal(format_args!(
					"a window's background sprite given to the surface tiler"
				));
			}
			let colour = w.background_color;
			cx.with_surface(f, |calls, s| {
				s.clear(civ3_engine::pcx::SurfaceOwner::es(calls), colour)
			});
		};
		// The bevels: `margin` rectangles from the outer one inwards in
		// light over dark, then from the inner one outwards in dark over
		// light.
		let bevels = |cx: &mut UiCx<'_>, f: SurfaceAt, dx: i32, dy: i32| {
			cx.with_surface(f, |calls, s| {
				let es = civ3_engine::pcx::SurfaceOwner::es(calls);
				let mut b = rect(dx, dy, width + dx, height + dy);
				for _ in 0..margin {
					s.draw_frame_rect(es, Some(&b), light, dark);
					b = rect(b.left + 1, b.top + 1, b.right - 1, b.bottom - 1);
				}
				let mut b = rect(
					inner_left + dx,
					inner_top + dy,
					inner_right + dx,
					inner_bottom + dy,
				);
				for _ in 0..margin {
					s.draw_frame_rect(es, Some(&b), dark, light);
					b = rect(b.left - 1, b.top - 1, b.right + 1, b.bottom + 1);
				}
			});
		};

		if let Some(f) = surfaces[0]
			&& part(which, 0)
		{
			let f = SurfaceAt::Engine(f);
			fetch_clip(cx, f);
			background(cx, f);
			bevels(cx, f, 0, 0);
			if let Some(title) = cx.ui.windows.window(id).title.clone() {
				let mut r = surface_bounds(cx, f).unwrap_or_default();
				let w = cx.ui.windows.window(id);
				let m = w.frame_margin;
				r = rect(r.left + m, r.top + m, r.right - m, r.bottom - m);
				let colors = w.title_colors;
				let (font, indent, flags) = (w.title_font, w.title_indent, w.flags);
				cx.with_surface(f, |calls, s| {
					s.set_style0(
						colors[0] as u32,
						colors[1] as u32,
						colors[2] as u32,
						colors[3] as u32,
					);
					let es = civ3_engine::pcx::SurfaceOwner::es(calls);
					s.set_font(es, font, None, None, None);
					s.set_clip(es, Some(&r));
				});
				r.left += indent;
				let length = title.len() as i32;
				if flags & 0x10000 != 0 {
					civ3_engine::pcx::Surface::draw_text_left_in_rect(
						cx, f, &title, &mut r, length,
					);
				} else if flags & 0x40000 != 0 {
					civ3_engine::pcx::Surface::draw_text_right_in_rect(
						cx, f, &title, &mut r, length,
					);
				} else {
					civ3_engine::pcx::Surface::draw_text_in_rect(cx, f, &title, &mut r, length);
				}
			}
			reset_clip(cx, f);
			dispatch::present_frame_part(cx, id, f, 0);
		}
		if let Some(f) = surfaces[3]
			&& part(which, 2)
		{
			let f = SurfaceAt::Engine(f);
			fetch_clip(cx, f);
			background(cx, f);
			bevels(cx, f, 0, bottom - height);
			reset_clip(cx, f);
			dispatch::present_frame_part(cx, id, f, 2);
		}
		if let Some(f) = surfaces[2]
			&& part(which, 3)
		{
			let f = SurfaceAt::Engine(f);
			fetch_clip(cx, f);
			reset_clip(cx, f);
			background(cx, f);
			bevels(cx, f, 0, 0 - top);
			reset_clip(cx, f);
			dispatch::present_frame_part(cx, id, f, 3);
		}
		if let Some(f) = surfaces[1]
			&& part(which, 1)
		{
			let f = SurfaceAt::Engine(f);
			fetch_clip(cx, f);
			let w = cx.ui.windows.window(id);
			let dx = w.left - w.right + w.frame_top;
			background(cx, f);
			bevels(cx, f, dx, 0 - top);
			reset_clip(cx, f);
			dispatch::present_frame_part(cx, id, f, 1);
		}
	}

	/// `void paint_surface(UiRect*)`, slot 0x13c: the window's client area
	/// drawn into the screen, within `rect` where one is given: the
	/// background colour, or the background surface (+0x19c) tiled from its
	/// centred place or, with +0x1a0, centred with the colour around it. The
	/// original's fills around a centred surface take its place as their
	/// sizes, which is right only at the screen's corner; the rewrite keeps
	/// them.
	pub fn paint_surface(cx: &mut UiCx<'_>, id: WindowId, rect: Option<&mut UiRect>) {
		let screen = screen(cx);
		let w = cx.ui.windows.window(id);
		let image = w.client_background_surface;
		let a = UiRect {
			left: w.area_left + w.left,
			top: w.area_top + w.top,
			right: w.area_right + w.left,
			bottom: w.area_bottom + w.top,
		};
		let (colour, centre) = (w.client_background_color, w.center_client_background);
		let Some(image) = image else {
			let area = match rect {
				Some(rect) => a.intersect(*rect),
				None => a,
			};
			cx.with_surface(screen, |calls, s| {
				s.fill_rect(
					civ3_engine::pcx::SurfaceOwner::es(calls),
					Some(&area),
					colour,
				);
			});
			return;
		};
		let image = SurfaceAt::Engine(image);
		let saved_clip = surface_clip(cx, screen).unwrap_or_default();
		let cut = match rect {
			Some(rect) => a.intersect(*rect),
			None => a,
		};
		cx.with_surface(screen, |calls, s| {
			s.set_clip(civ3_engine::pcx::SurfaceOwner::es(calls), Some(&cut));
		});
		let iw = surface_width(cx, image) as i32;
		let ih = surface_height(cx, image) as i32;
		let aw = a.right - a.left;
		let ah = a.bottom - a.top;
		let mut x = (aw - iw) / 2 + a.left;
		let mut y = (ah - ih) / 2 + a.top;
		if centre == 0 {
			// The tiling's offset, so that a tile lies at the centred place.
			let offset = |at: i32, size: i32| {
				if at <= 0 {
					return 0 - at;
				}
				let magnitude = if at < 0 { 0 - at } else { at };
				size - magnitude % size
			};
			x = offset(x, iw);
			y = offset(y, ih);
			cx.with_surfaces(screen, image, |calls, s, image| {
				s.tile(
					civ3_engine::pcx::SurfaceOwner::es(calls),
					Some(image),
					x as u32,
					y as u32,
					a.left as u32,
					a.top as u32,
					aw as u32,
					ah as u32,
				);
			});
		} else {
			cx.with_surface(screen, |calls, s| {
				let es = civ3_engine::pcx::SurfaceOwner::es(calls);
				s.fill(es, a.left as u32, a.top as u32, aw as u32, y as u32, colour);
				s.fill(
					es,
					a.left as u32,
					(a.top + y) as u32,
					x as u32,
					ih as u32,
					colour,
				);
				s.fill(
					es,
					(a.left + x + iw) as u32,
					(a.top + y) as u32,
					(aw - x - iw) as u32,
					ih as u32,
					colour,
				);
				s.fill(
					es,
					a.left as u32,
					(a.top + y + ih) as u32,
					aw as u32,
					(a.bottom - y - ih) as u32,
					colour,
				);
			});
			let h = surface_height(cx, image);
			let wd = surface_width(cx, image);
			cx.with_surfaces(image, screen, |calls, image, s| {
				image.copy_area(
					civ3_engine::pcx::SurfaceOwner::es(calls),
					Some(s),
					0,
					0,
					(a.left + x) as u32,
					(a.top + y) as u32,
					wd,
					h,
				);
			});
		}
		cx.with_surface(screen, |calls, s| {
			s.set_clip(civ3_engine::pcx::SurfaceOwner::es(calls), Some(&saved_clip));
		});
	}

	/// `void paint_frame(UiRect*, int32_t)`, slot 0x140 (rect, which): a
	/// shown framed window's frame surfaces copied into the screen around
	/// it, within `rect` (then all four of them) or the screen's clip; a
	/// child drawn over its parent (flag 0x20) within its parent's area, or
	/// outer rectangle (flag 0x8000), on the screen. The original would draw
	/// into the surface at ui_defaults+0x14 instead where one is set, which
	/// nothing sets.
	pub fn paint_frame(cx: &mut UiCx<'_>, id: WindowId, rect: Option<&mut UiRect>, which: i32) {
		let mut which = which;
		if cx.ui.windows.window(id).flags & 0x11 == 0 {
			return;
		}
		if Window::shown(cx, id) == 0 {
			return;
		}
		if cx.es.jgl.is_some() {
			Graphsy::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
		}
		let (mut px, mut py) = (0, 0);
		Window::origin_to_screen(cx, id, &mut px, &mut py);
		let screen = screen(cx);
		let w = cx.ui.windows.window(id);
		let mut r;
		match w.parent {
			Some(parent) if w.flags & 0x20 != 0 => {
				let p = cx.ui.windows.window(parent);
				if w.flags & 0x8000 != 0 {
					r = rect_of(0, 0, p.right - p.left, p.bottom - p.top);
					Window::invalidate_child(cx, parent, &mut r);
				} else {
					r = rect_of(0, 0, p.area_right - p.area_left, p.area_bottom - p.area_top);
					Window::invalidate(cx, parent, &mut r);
				}
				if let Some(rect) = rect {
					let cut = r.intersect(*rect);
					r = cut;
					if cut.empty() {
						return;
					}
					which = -1;
				}
			}
			_ => {
				if let Some(rect) = rect {
					r = *rect;
					which = -1;
				} else {
					// Without the screen's jgl surface the original leaves
					// the rectangle unset, and the clip and the copies then
					// do nothing.
					r = surface_bounds(cx, screen).unwrap_or_default();
				}
			}
		}
		cx.with_surface(screen, |calls, s| {
			s.set_clip(civ3_engine::pcx::SurfaceOwner::es(calls), Some(&r));
		});
		let w = cx.ui.windows.window(id);
		let top = frame_top(w);
		let (x, y) = (px as u32, py as u32);
		let surfaces = w.frame_surfaces;
		let bottom_y = (w.bottom - w.top - frame_bottom(w)) as u32 + y;
		let right_x = (w.right - w.left - w.frame_top) as u32 + x;
		let copy = |cx: &mut UiCx<'_>, f: SurfaceRef, x: u32, y: u32| {
			cx.with_surfaces(SurfaceAt::Engine(f), screen, |calls, f, s| {
				f.copy_at(civ3_engine::pcx::SurfaceOwner::es(calls), Some(s), x, y);
			});
		};
		if let Some(f) = surfaces[0]
			&& part(which, 0)
		{
			copy(cx, f, x, y);
		}
		if let Some(f) = surfaces[3]
			&& part(which, 2)
		{
			copy(cx, f, x, bottom_y);
		}
		if let Some(f) = surfaces[2]
			&& part(which, 3)
		{
			copy(cx, f, x, y + top as u32);
		}
		if let Some(f) = surfaces[1]
			&& part(which, 1)
		{
			copy(cx, f, right_x, y + top as u32);
		}
		reset_clip(cx, screen);
	}
}

fn rect_of(left: i32, top: i32, right: i32, bottom: i32) -> Clip {
	rect(left, top, right, bottom)
}

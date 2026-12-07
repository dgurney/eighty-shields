//! The form's drawing: a rectangle of it shown, its surface made again at a
//! new size, its frame's four surfaces drawn from its sprites, and its
//! surface copied into the screen as the drawing order reaches it.

use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{SurfaceOwner, SurfaceRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::Graphsy;

use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::window::window_helpers::{
	jgl_surface_of, reset_clip, surface_bounds, surface_height, surface_width,
};
use crate::state::UiCx;

fn lock_screen(cx: &mut UiCx<'_>) {
	if cx.es.jgl.is_some() {
		Graphsy::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
	}
}

const TITLED: u32 = 0x10;
const UNTITLED: u32 = 0x400000;

fn frame_top(w: &Window) -> i32 {
	if w.flags & TITLED != 0 && w.flags & UNTITLED == 0 {
		w.frame_width
	} else {
		w.frame_top
	}
}

fn frame_bottom(w: &Window) -> i32 {
	if w.frame_bottom == -1 {
		w.frame_top
	} else {
		w.frame_bottom
	}
}

/// The form's frame sprites (`Form::frame_sprites`) by their index.
mod sprite {
	pub const TITLE_LEFT: usize = 0;
	pub const BOTTOM_LEFT: usize = 1;
	pub const TITLE_RIGHT: usize = 2;
	pub const BOTTOM_RIGHT: usize = 3;
	pub const LEFT_EDGE: usize = 4;
	pub const RIGHT_EDGE: usize = 5;
	pub const BOTTOM_EDGE: usize = 6;
	pub const TITLE_EDGE: usize = 7;
	pub const TOP_LEFT: usize = 8;
	pub const TOP_RIGHT: usize = 9;
	pub const TOP_EDGE: usize = 10;
}

/// A sprite drawn at (x, y) of the frame surface.
fn draw(cx: &mut UiCx<'_>, sprite: SpriteRef, surface: SurfaceRef, x: i32, y: i32) {
	cx.engine(|calls, _| {
		calls.with_sprite(sprite, |calls, sprite| {
			calls.with_surface(surface, |calls, s| {
				sprite.draw(calls, Some(s), x as u32, y as u32, None);
			});
		});
	});
}

/// A sprite tiled over (x, y, w, h) of the frame surface.
fn tile(cx: &mut UiCx<'_>, surface: SurfaceRef, sprite: SpriteRef, x: i32, y: i32, w: i32, h: i32) {
	cx.engine(|calls, _| {
		calls.with_sprite(sprite, |calls, sprite| {
			calls.with_surface(surface, |calls, s| {
				s.tile_sprite(
					calls,
					Some(sprite),
					0,
					0,
					x as u32,
					y as u32,
					w as u32,
					h as u32,
				);
			});
		});
	});
}

/// The frame surface cleared to its jgl surface's clear colour (0xff
/// without one).
fn clear(cx: &mut UiCx<'_>, surface: SurfaceRef) {
	let at = SurfaceAt::Engine(surface);
	let colour = match jgl_surface_of(cx, at) {
		Some(jgl) => cx.es.jgl_state.surfaces[jgl].get_clear_colour(),
		None => 0xff,
	};
	cx.with_surface(at, |calls, s| s.clear(calls.es(), colour));
}

fn part(which: i32, n: i32) -> bool {
	which == -1 || which == n
}

impl Form {
	/// A rectangle of a shown form (none: all of it), cut to its surface's
	/// clip, given to jgl (slot 0x30) at its place on the screen. A shown
	/// form has its surface (`Form::create` fails without it), whose clip
	/// the original passes to IntersectRect unchecked.
	pub fn blit_rect(cx: &mut UiCx<'_>, id: WindowId, rectangle: Option<&mut UiRect>) {
		if Window::shown(cx, id) == 0 {
			return;
		}
		let Some(rectangle) = rectangle else {
			Form::blit(cx, id);
			return;
		};
		let Some(bounds) = surface_bounds(cx, SurfaceAt::Form(id)) else {
			return;
		};
		let cut = rectangle.intersect(bounds);
		if cut.empty() {
			return;
		}
		let (mut x, mut y) = (0, 0);
		Window::to_screen(cx, id, &mut x, &mut y);
		let (dx, dy) = (x as u32, y as u32);
		let r = UiRect {
			left: (cut.left as u32 + dx) as i32,
			top: (cut.top as u32 + dy) as i32,
			right: (cut.right as u32 + dx) as i32,
			bottom: (cut.bottom as u32 + dy) as i32,
		};
		cx.es
			.window_graphics()
			.expect("a shown form is presented through the graphics object");
		Graphsy::invalidate_window(Some(&r));
	}

	/// `void paint_surface(UiRect*)`, slot 0x13c: the form's surface copied
	/// into the screen at its place, within its clip, blended, shaded or
	/// filtered where its blit fields say so (flag 0x1000000), else its
	/// area's size from its corner. The rectangle it is given is unused.
	/// The original would draw into the surface at ui_defaults+0x14 instead
	/// where one is set, which nothing sets.
	pub fn paint_surface(cx: &mut UiCx<'_>, id: WindowId, unused: Option<&mut UiRect>) {
		lock_screen(cx);
		let r = cx.ui.windows.window(id).clip_area;
		let screen = SurfaceAt::Engine(cx.ui.window_screen_surface);
		cx.with_surface(screen, |calls, s| {
			s.set_clip(calls.es(), Some(&r));
		});
		let (mut px, mut py) = (0, 0);
		Window::to_screen(cx, id, &mut px, &mut py);
		let (x, y) = (px as u32, py as u32);
		let w = cx.ui.windows.window(id);
		let (flags, alpha, filter, shade) = (w.flags, w.blit_alpha, w.blit_filter, w.blit_shade);
		let (width, height) = (
			w.area_right as u32 - w.area_left as u32,
			w.area_bottom as u32 - w.area_top as u32,
		);
		cx.with_surfaces(SurfaceAt::Form(id), screen, |calls, surface, s| {
			let es = calls.es();
			if flags & 0x1000000 != 0 {
				if alpha != 0 {
					surface.copy_blended(es, Some(s), x, y, alpha);
				} else if shade != 0 {
					surface.copy_shaded(es, Some(s), x, y, shade);
				} else if filter != 0 {
					surface.copy_filtered(es, Some(s), x, y, filter);
				} else {
					surface.copy_at(es, Some(s), x, y);
				}
			} else {
				surface.copy_area(es, Some(s), 0, 0, x, y, width, height);
			}
		});
		reset_clip(cx, screen);
	}

	/// A form's slot 0x16c (how, width, height): unless `how` is 1, its
	/// surface made again at the size (none: the surface's own) less its
	/// scroll bars, in the default palette, its background surface too (flag
	/// 0x40000000), then its frame made (slot 0x134) and drawn (0x140), the
	/// window fitted to the surface's clip and refreshed where shown
	/// (0x124).
	pub fn resize_surface(
		cx: &mut UiCx<'_>,
		id: WindowId,
		how: u32,
		width: u32,
		height: u32,
	) -> u32 {
		if how == 1 {
			return 1;
		}
		let (mut wd, mut ht) = (width, height);
		let surface = SurfaceAt::Form(id);
		if wd == 0 || ht == 0 {
			wd = surface_width(cx, surface);
			ht = surface_height(cx, surface);
		}
		let bar = cx.es.scroll_bar_width as u32;
		let flags = cx.ui.windows.window(id).flags;
		if flags & 8 != 0 {
			wd -= bar;
		}
		if flags & 4 != 0 {
			ht -= bar;
		}
		let palette = cx.ui.window_palette;
		cx.with_surface(surface, |calls, s| {
			let kind = s.kind;
			s.init(calls, wd, ht, kind, 1, 0, 0);
			s.set_palette(calls.es(), palette);
		});
		let background = cx.ui.windows.part::<Form>(id).background_surface;
		if flags & 0x40000000 != 0
			&& let Some(background) = background
		{
			cx.with_surface(SurfaceAt::Engine(background), |calls, s| {
				s.create(calls, wd, ht, 0);
				s.set_palette(calls.es(), palette);
			});
		}
		dispatch::draw_frame(cx, id);
		dispatch::paint_frame(cx, id, None, -1);
		let first = surface_bounds(cx, surface).expect("a made form has its jgl surface");
		let second = surface_bounds(cx, surface).expect("a made form has its jgl surface");
		Window::fit(
			cx,
			id,
			second.right as u32 - second.left as u32,
			first.bottom as u32 - first.top as u32,
		);
		if Window::shown(cx, id) != 0 {
			dispatch::refresh(cx, id);
		}
		0
	}

	/// A form's slot 0x138 (which: -1 for all, or 0 top, 1 right, 2 bottom,
	/// 3 left): a framed form of flag 0x10000000 draws its frame's surfaces
	/// from its sprites (corners drawn, edges tiled between them), the top's
	/// with its title through the background hook and slot 0x168, each given
	/// to slot 0x11c; any other draws the window's frame
	/// (`Window::draw_frame_surfaces`).
	pub fn draw_frame_parts(cx: &mut UiCx<'_>, id: WindowId, which: i32) -> u32 {
		if cx.ui.windows.window(id).style & Window::CHILD == 0 {
			return 0;
		}
		lock_screen(cx);
		let (w, form) = (cx.ui.windows.window(id), cx.ui.windows.part::<Form>(id));
		let title = w.flags & TITLED != 0 && w.flags & UNTITLED == 0;
		let top = frame_top(w);
		let sprites = form.frame_sprites;
		let edge = sprites[if title {
			sprite::TITLE_EDGE
		} else {
			sprite::TOP_EDGE
		}];
		let left = sprites[if title {
			sprite::TITLE_LEFT
		} else {
			sprite::TOP_LEFT
		}];
		let right = sprites[if title {
			sprite::TITLE_RIGHT
		} else {
			sprite::TOP_RIGHT
		}];
		let bottom = frame_bottom(w);
		if w.flags & 0x10000000 == 0 {
			Window::draw_frame_surfaces(cx, id, which);
			return 0;
		}
		let sw = |cx: &UiCx<'_>, art: SpriteRef| cx.es.sprites[art].width;
		let sh = |cx: &UiCx<'_>, art: SpriteRef| cx.es.sprites[art].height;
		let width =
			|cx: &mut UiCx<'_>, f: SurfaceRef| surface_width(cx, SurfaceAt::Engine(f)) as i32;
		let height =
			|cx: &mut UiCx<'_>, f: SurfaceRef| surface_height(cx, SurfaceAt::Engine(f)) as i32;
		let surfaces = w.frame_surfaces;
		if let Some(f) = surfaces[0]
			&& part(which, 0)
		{
			clear(cx, f);
			if let Some(left) = left {
				draw(cx, left, f, 0, 0);
			}
			if let Some(right) = right {
				let x = (width(cx, f) as u32 - sw(cx, right) as u32) as i32;
				draw(cx, right, f, x, 0);
			}
			if let (Some(edge), Some(right), Some(left)) = (edge, right, left) {
				let w = cx.ui.windows.window(id);
				let span =
					(w.right as u32 - w.left as u32 - sw(cx, right) as u32 - sw(cx, left) as u32)
						as i32;
				let h = height(cx, f);
				let x = sw(cx, left);
				tile(cx, f, edge, x, 0, span, h);
			}
			let w = cx.ui.windows.window(id);
			if let Some(text) = w.title.clone()
				&& w.flags & TITLED != 0
			{
				if let Some(hook) = cx.ui.windows.part::<Form>(id).background_hook {
					hook.call(cx, id, &text, SurfaceAt::Engine(f));
				}
				dispatch::draw_caption(cx, id, &text, SurfaceAt::Engine(f));
			}
			dispatch::present_frame_part(cx, id, SurfaceAt::Engine(f), 0);
		}
		if let Some(f) = surfaces[3]
			&& part(which, 2)
		{
			clear(cx, f);
			if let Some(bl) = sprites[sprite::BOTTOM_LEFT] {
				let y = (height(cx, f) as u32 - sh(cx, bl) as u32) as i32;
				draw(cx, bl, f, 0, y);
			}
			if let Some(br) = sprites[sprite::BOTTOM_RIGHT] {
				let h = height(cx, f);
				let x = (width(cx, f) as u32 - sw(cx, br) as u32) as i32;
				draw(cx, br, f, x, (h as u32 - sh(cx, br) as u32) as i32);
			}
			if let (Some(be), Some(bl), Some(br)) = (
				sprites[sprite::BOTTOM_EDGE],
				sprites[sprite::BOTTOM_LEFT],
				sprites[sprite::BOTTOM_RIGHT],
			) {
				let x = sw(cx, bl);
				let h = height(cx, f);
				let y = (h as u32 - sh(cx, be) as u32) as i32;
				let span = (width(cx, f) as u32 - sw(cx, br) as u32 - sw(cx, bl) as u32) as i32;
				let be_h = sh(cx, be);
				tile(cx, f, be, x, y, span, be_h);
			}
			dispatch::present_frame_part(cx, id, SurfaceAt::Engine(f), 2);
		}
		if let Some(f) = surfaces[2]
			&& part(which, 3)
		{
			clear(cx, f);
			if let Some(left) = left {
				draw(cx, left, f, 0, (0u32 - top as u32) as i32);
			}
			if let Some(bl) = sprites[sprite::BOTTOM_LEFT] {
				let y = (height(cx, f) as u32 - sh(cx, bl) as u32 + bottom as u32) as i32;
				draw(cx, bl, f, 0, y);
			}
			if let (Some(le), Some(left), Some(bl)) = (
				sprites[sprite::LEFT_EDGE],
				left,
				sprites[sprite::BOTTOM_LEFT],
			) {
				let y = (sh(cx, left) as u32 - top as u32) as i32;
				let h = height(cx, f);
				let span = (h as u32 - sh(cx, bl) as u32 - sh(cx, left) as u32
					+ bottom as u32
					+ top as u32) as i32;
				let border = cx.ui.windows.window(id).frame_top;
				tile(cx, f, le, 0, y, border, span);
			}
			dispatch::present_frame_part(cx, id, SurfaceAt::Engine(f), 3);
		}
		if let Some(f) = surfaces[1]
			&& part(which, 1)
		{
			clear(cx, f);
			if let Some(right) = right {
				let x = (width(cx, f) as u32 - sw(cx, right) as u32) as i32;
				draw(cx, right, f, x, (0u32 - top as u32) as i32);
			}
			if let Some(br) = sprites[sprite::BOTTOM_RIGHT] {
				let x = (width(cx, f) as u32 - sw(cx, br) as u32) as i32;
				let h = height(cx, f);
				let y = (h as u32 - sh(cx, br) as u32 + bottom as u32) as i32;
				draw(cx, br, f, x, y);
			}
			if let (Some(re), Some(right), Some(br)) = (
				sprites[sprite::RIGHT_EDGE],
				right,
				sprites[sprite::BOTTOM_RIGHT],
			) {
				let x = (width(cx, f) as u32 - sw(cx, re) as u32) as i32;
				let y = (sh(cx, right) as u32 - top as u32) as i32;
				let h = height(cx, f);
				let span = (h as u32 - sh(cx, br) as u32 - sh(cx, right) as u32
					+ bottom as u32
					+ top as u32) as i32;
				let re_w = sw(cx, re);
				tile(cx, f, re, x, y, re_w, span);
			}
			dispatch::present_frame_part(cx, id, SurfaceAt::Engine(f), 1);
		}
		0
	}
}

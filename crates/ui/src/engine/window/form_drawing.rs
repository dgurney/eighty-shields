//! The form's drawing: a rectangle of it shown, its surface made again at a
//! new size, its frame's four surfaces drawn from its sprites, and its
//! surface copied into the screen as the drawing order reaches it.

use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{BufferOwner, BufferRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::JglSystem;

use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::window::window_drawing::{TITLED, frame_bottom, frame_top, part, titled};
use crate::engine::window::window_helpers::{
	jgl_surface_of, reset_clip, surface_bounds, surface_height, surface_width,
};
use crate::state::UiCx;

fn lock_screen(cx: &mut UiCx<'_>) {
	if cx.es.jgl.is_some() {
		JglSystem::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
	}
}

/// The form's frame sprites (`GraphicWindow::frame_sprites`) by their index.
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
fn draw(cx: &mut UiCx<'_>, sprite: SpriteRef, surface: BufferRef, x: i32, y: i32) {
	cx.engine(|calls, _| {
		calls.with_sprite(sprite, |calls, sprite| {
			calls.with_surface(surface, |calls, s| {
				sprite.draw(calls, Some(s), x as u32, y as u32, None);
			});
		});
	});
}

/// A sprite tiled over (x, y, w, h) of the frame surface.
fn tile(cx: &mut UiCx<'_>, surface: BufferRef, sprite: SpriteRef, x: i32, y: i32, w: i32, h: i32) {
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
fn clear(cx: &mut UiCx<'_>, surface: BufferRef) {
	let at = SurfaceAt::Engine(surface);
	let colour = match jgl_surface_of(cx, at) {
		Some(jgl) => cx.es.jgl_state.surfaces[jgl].clear_colour(),
		None => 0xff,
	};
	cx.with_surface(at, |calls, s| s.clear(calls.es(), colour));
}

impl GraphicWindow {
	/// A rectangle of a shown form (none: all of it), cut to its surface's
	/// clip, given to jgl (slot 0x30) at its place on the screen. A shown
	/// form has its surface (`GraphicWindow::init` fails without it), whose clip
	/// the original passes to IntersectRect unchecked.
	pub fn blit_rect(cx: &mut UiCx<'_>, id: WindowId, rectangle: Option<&mut UiRect>) {
		if Window::shown(cx, id) == 0 {
			return;
		}
		let Some(rectangle) = rectangle else {
			GraphicWindow::blit(cx, id);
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
		let rect = UiRect {
			left: (cut.left as u32 + dx) as i32,
			top: (cut.top as u32 + dy) as i32,
			right: (cut.right as u32 + dx) as i32,
			bottom: (cut.bottom as u32 + dy) as i32,
		};
		cx.es
			.window_graphics()
			.expect("a shown form is presented through the graphics object");
		JglSystem::invalidate_rect(Some(&rect));
	}

	/// With flag 0x1000000, GraphicWin::on_paint chooses a draw method
	/// by the first non-null table, preferring the 16-bit table over the
	/// 8-bit one. JGL returns unsupported for all three table variants.
	/// Otherwise the form copies its client area to the clipped screen.
	pub fn on_paint(cx: &mut UiCx<'_>, id: WindowId) {
		lock_screen(cx);
		let r = cx.ui.windows.window(id).clip_area;
		let screen = SurfaceAt::Engine(cx.ui.window_screen_surface);
		cx.with_surface(screen, |calls, s| {
			s.set_clip(calls.es(), Some(&r));
		});
		let (mut px, mut py) = (0, 0);
		Window::to_screen(cx, id, &mut px, &mut py);
		let (x, y) = (px as u32, py as u32);
		let window = cx.ui.windows.window(id);
		let (flags, dest_table, table_8, table_16) = (
			window.flags,
			window.dest_table,
			window.multi_table_dest_8,
			window.multi_table_dest_16,
		);
		let (width, height) = (
			window.area_right as u32 - window.area_left as u32,
			window.area_bottom as u32 - window.area_top as u32,
		);
		cx.with_surfaces(SurfaceAt::Form(id), screen, |calls, surface, s| {
			let es = calls.es();
			if flags & 0x1000000 != 0 {
				if dest_table != 0 {
					surface.draw_dest(es, Some(s), x, y, dest_table);
				} else if table_16 != 0 {
					surface.draw_multi_table_dest_16(es, Some(s), x, y, table_16);
				} else if table_8 != 0 {
					surface.draw_multi_table_dest_8(es, Some(s), x, y, table_8);
				} else {
					surface.draw(es, Some(s), x, y);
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
		let surface = SurfaceAt::Form(id);
		let (mut wd, mut ht) = if width == 0 || height == 0 {
			(surface_width(cx, surface), surface_height(cx, surface))
		} else {
			(width, height)
		};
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
			s.init(calls, wd, ht, kind, 1, 0);
			s.sync_to_palette(calls.es(), palette);
		});
		let background = cx.ui.windows.part::<GraphicWindow>(id).background_surface;
		if flags & 0x40000000 != 0
			&& let Some(background) = background
		{
			cx.with_surface(SurfaceAt::Engine(background), |calls, s| {
				s.resize(calls, wd, ht, 0);
				s.sync_to_palette(calls.es(), palette);
			});
		}
		dispatch::set_rects(cx, id);
		dispatch::on_nc_paint(cx, id, None, -1);
		let first = surface_bounds(cx, surface).expect("a made form has its jgl surface");
		let second = surface_bounds(cx, surface).expect("a made form has its jgl surface");
		Window::fit(
			cx,
			id,
			second.right as u32 - second.left as u32,
			first.bottom as u32 - first.top as u32,
		);
		if Window::shown(cx, id) != 0 {
			dispatch::redraw(cx, id);
		}
		0
	}

	/// A form's slot 0x138 (which: -1 for all, or 0 top, 1 right, 2 bottom,
	/// 3 left): a framed form of flag 0x10000000 draws its frame's surfaces
	/// from its sprites (corners drawn, edges tiled between them), the top's
	/// with its title through the background hook and slot 0x168, each given
	/// to slot 0x11c; any other draws the window's frame
	/// (`Window::on_redraw_nc`).
	pub fn draw_frame_parts(cx: &mut UiCx<'_>, id: WindowId, which: i32) {
		if cx.ui.windows.window(id).style & Window::CHILD == 0 {
			return;
		}
		lock_screen(cx);
		let (window, form) = (
			cx.ui.windows.window(id),
			cx.ui.windows.part::<GraphicWindow>(id),
		);
		let title = titled(window);
		let top = frame_top(window);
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
		let bottom = frame_bottom(window);
		if window.flags & 0x10000000 == 0 {
			Window::on_redraw_nc(cx, id, which);
			return;
		}
		let sw = |cx: &UiCx<'_>, art: SpriteRef| cx.es.sprites[art].width;
		let sh = |cx: &UiCx<'_>, art: SpriteRef| cx.es.sprites[art].height;
		let width =
			|cx: &mut UiCx<'_>, f: BufferRef| surface_width(cx, SurfaceAt::Engine(f)) as i32;
		let height =
			|cx: &mut UiCx<'_>, f: BufferRef| surface_height(cx, SurfaceAt::Engine(f)) as i32;
		let surfaces = window.frame_surfaces;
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
				let window = cx.ui.windows.window(id);
				let span = (window.right as u32
					- window.left as u32
					- sw(cx, right) as u32
					- sw(cx, left) as u32) as i32;
				let h = height(cx, f);
				let x = sw(cx, left);
				tile(cx, f, edge, x, 0, span, h);
			}
			let window = cx.ui.windows.window(id);
			if let Some(text) = window.title.clone()
				&& window.flags & TITLED != 0
			{
				if let Some(hook) = cx.ui.windows.part::<GraphicWindow>(id).background_hook {
					hook.call(cx, id, &text, SurfaceAt::Engine(f));
				}
				dispatch::on_caption_draw(cx, id, &text, SurfaceAt::Engine(f));
			}
			dispatch::on_post_redraw_nc_buffer(cx, id);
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
			dispatch::on_post_redraw_nc_buffer(cx, id);
		}
		if let Some(f) = surfaces[2]
			&& part(which, 3)
		{
			clear(cx, f);
			if let Some(left) = left {
				draw(cx, left, f, 0, -top);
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
			dispatch::on_post_redraw_nc_buffer(cx, id);
		}
		if let Some(f) = surfaces[1]
			&& part(which, 1)
		{
			clear(cx, f);
			if let Some(right) = right {
				let x = (width(cx, f) as u32 - sw(cx, right) as u32) as i32;
				draw(cx, right, f, x, -top);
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
			dispatch::on_post_redraw_nc_buffer(cx, id);
		}
	}
}

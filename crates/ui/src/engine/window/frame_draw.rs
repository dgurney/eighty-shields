//! A frame of sprites drawn around a rectangle: the windows', buttons' and
//! list boxes' borders. It is a method of the engine's surface that the
//! interface defines (`SurfaceSpriteFrame`, on the surface as the window
//! system passes one).

use civ3_engine::flc::SpriteRef;
use civ3_engine::frame::SurfaceFrameRef;
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::UiRect;
use civ3_jgl::graphsy::JglSystem;

use crate::engine::form::SurfaceAt;
use crate::state::UiCx;

/// The engine surface's frame of sprites.
pub trait SurfaceSpriteFrame {
	/// draw_sprite_frame(rect, frame): the corners drawn at the rectangle's
	/// corners, the edges tiled between them, and the pattern over the
	/// inside; each part's area also tiled from the pattern, masked, where
	/// the frame has one.
	fn draw_sprite_frame(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		rect: Option<&UiRect>,
		frame: Option<SurfaceFrameRef>,
	) -> u32;
}

impl SurfaceSpriteFrame for Buffer {
	fn draw_sprite_frame(
		cx: &mut UiCx<'_>,
		surface: SurfaceAt,
		rect: Option<&UiRect>,
		frame: Option<SurfaceFrameRef>,
	) -> u32 {
		let (Some(rect), Some(frame)) = (rect, frame) else {
			return 0;
		};
		if cx.es.jgl.is_some() {
			JglSystem::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
		}
		let (left, top, right, bottom) = (rect.left, rect.top, rect.right, rect.bottom);
		let frame = cx.es.surface_frames[frame];
		let masked = |cx: &mut UiCx<'_>, x: i32, y: i32, w: i32, h: i32| {
			if let Some(pattern) = frame.background {
				let key = frame.key;
				cx.with_surfaces(surface, SurfaceAt::Engine(pattern), |calls, s, pattern| {
					s.tile_mask(
						calls.es(),
						Some(pattern),
						x as u32,
						y as u32,
						x as u32,
						y as u32,
						w as u32,
						h as u32,
						key,
					);
				});
			}
		};
		let size = |cx: &UiCx<'_>, sprite: SpriteRef| {
			let s = &cx.es.sprites[sprite];
			(s.width, s.height)
		};
		let corner = |cx: &mut UiCx<'_>, sprite: Option<SpriteRef>, x: i32, y: i32| {
			let Some(sprite) = sprite else {
				return;
			};
			cx.engine(|calls, ui| {
				calls.with_sprite(sprite, |calls, sprite| match surface {
					SurfaceAt::Engine(s) => calls.with_surface(s, |calls, s| {
						sprite.draw(calls, Some(s), x as u32, y as u32, None);
					}),
					SurfaceAt::Form(form) => {
						let s = &ui
							.windows
							.part::<crate::engine::form::GraphicWindow>(form)
							.surface;
						sprite.draw(calls, Some(s), x as u32, y as u32, None);
					}
				});
			});
			let (w, h) = size(cx, sprite);
			masked(cx, x, y, w, h);
		};
		let edge = |cx: &mut UiCx<'_>, sprite: SpriteRef, x: i32, y: i32, w: i32, h: i32| {
			cx.engine(|calls, ui| {
				calls.with_sprite(sprite, |calls, sprite| match surface {
					SurfaceAt::Engine(s) => calls.with_surface(s, |calls, s| {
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
					}),
					SurfaceAt::Form(form) => {
						let s = &mut ui
							.windows
							.part_mut::<crate::engine::form::GraphicWindow>(form)
							.surface;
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
					}
				});
			});
			masked(cx, x, y, w, h);
		};
		corner(cx, frame.corners[0], left, top);
		if let Some(s) = frame.corners[1] {
			corner(cx, Some(s), right - size(cx, s).0, top);
		}
		if let Some(s) = frame.corners[2] {
			corner(cx, Some(s), left, bottom - size(cx, s).1);
		}
		if let Some(s) = frame.corners[3] {
			let (w, h) = size(cx, s);
			corner(cx, Some(s), right - w, bottom - h);
		}
		if let Some(s) = frame.horizontal[0] {
			let (mut x, mut w) = (left, right - left);
			if let Some(c) = frame.corners[0] {
				x += size(cx, c).0;
				w -= size(cx, c).0;
			}
			if let Some(c) = frame.corners[1] {
				w -= size(cx, c).0;
			}
			let h = size(cx, s).1;
			edge(cx, s, x, top, w, h);
		}
		if let Some(s) = frame.horizontal[1] {
			let h = size(cx, s).1;
			let (mut x, mut w) = (left, right - left);
			if let Some(c) = frame.corners[2] {
				w -= size(cx, c).0;
				x += size(cx, c).0;
			}
			if let Some(c) = frame.corners[3] {
				w -= size(cx, c).0;
			}
			edge(cx, s, x, bottom - h, w, h);
		}
		if let Some(s) = frame.vertical[0] {
			let (mut y, mut h) = (top, bottom - top);
			if let Some(c) = frame.corners[0] {
				y += size(cx, c).1;
				h -= size(cx, c).1;
			}
			if let Some(c) = frame.corners[2] {
				h -= size(cx, c).1;
			}
			let w = size(cx, s).0;
			edge(cx, s, left, y, w, h);
		}
		if let Some(s) = frame.vertical[1] {
			let w = size(cx, s).0;
			let (mut y, mut h) = (top, bottom - top);
			if let Some(c) = frame.corners[1] {
				y += size(cx, c).1;
				h -= size(cx, c).1;
			}
			if let Some(c) = frame.corners[3] {
				h -= size(cx, c).1;
			}
			edge(cx, s, right - w, y, w, h);
		}
		let Some(pattern) = frame.background else {
			return 0;
		};
		let (mut x, mut y, mut w, mut h) = (left, top, right - left, bottom - top);
		if let Some(v) = frame.vertical[0] {
			x += size(cx, v).0;
			w -= size(cx, v).0;
		}
		if let Some(s) = frame.horizontal[0] {
			y += size(cx, s).1;
			h -= size(cx, s).1;
		}
		if let Some(v) = frame.vertical[1] {
			w -= size(cx, v).0;
		}
		if let Some(s) = frame.horizontal[1] {
			h -= size(cx, s).1;
		}
		cx.with_surfaces(surface, SurfaceAt::Engine(pattern), |calls, s, pattern| {
			s.tile(
				calls.es(),
				Some(pattern),
				x as u32,
				y as u32,
				x as u32,
				y as u32,
				w as u32,
				h as u32,
			)
		})
	}
}

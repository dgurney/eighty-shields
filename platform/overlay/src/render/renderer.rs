use std::collections::HashMap;
use std::ptr;

use egui::TextureId;
use egui::epaint::{ImageDelta, Primitive};
use sdl3_sys::everything::*;

use super::{Frame, error, rgba, texture_bytes};
use crate::bridge::ffi;

pub(crate) struct Renderer {
	renderer: *mut SDL_Renderer,
	textures: HashMap<TextureId, *mut SDL_Texture>,
	premultiplied: bool,
	warned: bool,
}

impl Renderer {
	pub fn new(renderer: *mut SDL_Renderer) -> Self {
		Self {
			renderer,
			textures: HashMap::new(),
			premultiplied: true,
			warned: false,
		}
	}

	fn texture(&mut self, id: TextureId, delta: &ImageDelta) -> bool {
		let [w, h] = delta.image.size().map(|n| n as i32);
		let (texture, area) = if let Some([x, y]) = delta.pos {
			(
				self.textures[&id],
				Some(SDL_Rect {
					x: x as i32,
					y: y as i32,
					w,
					h,
				}),
			)
		} else {
			let texture = unsafe {
				SDL_CreateTexture(
					self.renderer,
					SDL_PIXELFORMAT_RGBA32,
					SDL_TEXTUREACCESS_STATIC,
					w,
					h,
				)
			};
			if texture.is_null() {
				return false;
			}
			let filter = if delta.options.magnification == egui::TextureFilter::Linear {
				SDL_SCALEMODE_LINEAR
			} else {
				SDL_SCALEMODE_NEAREST
			};
			unsafe {
				SDL_SetTextureScaleMode(texture, filter);
				if self.premultiplied
					&& !SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND_PREMULTIPLIED)
				{
					// SDL's software driver only supports the straight-alpha blend.
					self.premultiplied = false;
				}
				if !self.premultiplied {
					SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
				}
			}
			(texture, None)
		};
		let pixels = texture_bytes(delta, self.premultiplied);
		let rect = area.as_ref().map_or(ptr::null(), |rect| rect);
		// SDL copies the complete patch before returning.
		let ok = unsafe { SDL_UpdateTexture(texture, rect, pixels.as_ptr().cast(), w * 4) };
		if area.is_none() {
			if ok {
				if let Some(old) = self.textures.insert(id, texture) {
					unsafe { SDL_DestroyTexture(old) };
				}
			} else {
				unsafe { SDL_DestroyTexture(texture) };
			}
		}
		ok
	}

	pub fn draw(&mut self, frame: &mut Frame) {
		while let Some((id, delta)) = frame.updates.front() {
			if !self.texture(*id, delta) {
				if !self.warned {
					self.warned = true;
					ffi::render_warning(&error());
				}
				return;
			}
			frame.updates.pop_front();
		}
		let mut previous_clip = SDL_Rect::default();
		let was_clipped = unsafe {
			SDL_GetRenderClipRect(self.renderer, &mut previous_clip);
			SDL_RenderClipEnabled(self.renderer)
		};
		for mesh in &frame.meshes {
			let Primitive::Mesh(data) = &mesh.primitive else {
				continue;
			};
			let clip = frame.clip(mesh.clip_rect);
			if clip.w == 0 || clip.h == 0 || data.indices.is_empty() {
				continue;
			}
			let vertices: Vec<_> = data
				.vertices
				.iter()
				.map(|v| {
					let [r, g, b, a] =
						rgba(v.color, self.premultiplied).map(|c| f32::from(c) / 255.0);
					SDL_Vertex {
						position: SDL_FPoint {
							x: v.pos.x * frame.scale,
							y: v.pos.y * frame.scale,
						},
						color: SDL_FColor { r, g, b, a },
						tex_coord: SDL_FPoint {
							x: v.uv.x,
							y: v.uv.y,
						},
					}
				})
				.collect();
			// Geometry and its clip use framebuffer pixels, like the game quad.
			unsafe {
				SDL_SetRenderClipRect(self.renderer, &clip);
				SDL_RenderGeometry(
					self.renderer,
					self.textures[&data.texture_id],
					vertices.as_ptr(),
					vertices.len() as i32,
					bytemuck::cast_slice::<u32, i32>(&data.indices).as_ptr(),
					data.indices.len() as i32,
				);
			}
		}
		unsafe {
			SDL_SetRenderClipRect(
				self.renderer,
				if was_clipped {
					&previous_clip
				} else {
					ptr::null()
				},
			)
		};
		for id in frame.free.drain(..) {
			if let Some(texture) = self.textures.remove(&id) {
				unsafe { SDL_DestroyTexture(texture) };
			}
		}
	}
}

impl Drop for Renderer {
	fn drop(&mut self) {
		for (_, texture) in self.textures.drain() {
			unsafe { SDL_DestroyTexture(texture) };
		}
	}
}

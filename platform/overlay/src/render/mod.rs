mod gpu;
mod renderer;

pub(crate) use gpu::Gpu;
pub(crate) use renderer::Renderer;

use std::collections::VecDeque;
use std::ffi::CStr;

use egui::epaint::{ClippedPrimitive, ImageDelta};
use egui::{Color32, Context, Rect, TextureId, TexturesDelta};
use sdl3_sys::everything::*;

#[derive(Default)]
pub(crate) struct Frame {
	meshes: Vec<ClippedPrimitive>,
	updates: VecDeque<(TextureId, ImageDelta)>,
	free: Vec<TextureId>,
	pixels: [i32; 2],
	scale: f32,
}

impl Frame {
	pub fn update(
		&mut self,
		ctx: &Context,
		shapes: Vec<egui::epaint::ClippedShape>,
		scale: f32,
		pixels: [i32; 2],
		mut textures: TexturesDelta,
	) {
		self.meshes = ctx.tessellate(shapes, scale);
		for (id, deltas) in textures.set.drain() {
			self.updates
				.extend(deltas.into_iter().map(|delta| (id, delta)));
		}
		self.free.extend(textures.free.drain());
		self.pixels = pixels;
		self.scale = scale;
	}

	pub fn has_work(&self) -> bool {
		!self.meshes.is_empty() || !self.updates.is_empty() || !self.free.is_empty()
	}

	fn clip(&self, rect: Rect) -> SDL_Rect {
		let x = ((rect.min.x * self.scale).round() as i32).clamp(0, self.pixels[0]);
		let y = ((rect.min.y * self.scale).round() as i32).clamp(0, self.pixels[1]);
		let right = ((rect.max.x * self.scale).round() as i32).clamp(x, self.pixels[0]);
		let bottom = ((rect.max.y * self.scale).round() as i32).clamp(y, self.pixels[1]);
		SDL_Rect {
			x,
			y,
			w: right - x,
			h: bottom - y,
		}
	}
}

fn error() -> String {
	// SDL always returns a NUL-terminated thread-local error string.
	unsafe { CStr::from_ptr(SDL_GetError()) }
		.to_string_lossy()
		.into_owned()
}

fn texture_bytes(delta: &ImageDelta, premultiplied: bool) -> Vec<u8> {
	let egui::ImageData::Color(image) = &delta.image;
	image
		.pixels()
		.iter()
		.flat_map(|&color| rgba(color, premultiplied))
		.collect()
}

fn rgba(color: Color32, premultiplied: bool) -> [u8; 4] {
	if premultiplied {
		color.to_array()
	} else {
		color.to_srgba_unmultiplied()
	}
}

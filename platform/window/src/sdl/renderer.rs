use std::ptr::{self, NonNull};

use civ3_core::log::{Level, fatal, log};
use sdl3_sys::{
	hints::SDL_HINT_RENDER_DRIVER, pixels::SDL_PIXELFORMAT_XRGB8888, rect::SDL_FRect, render::*,
	surface::SDL_SCALEMODE_PIXELART,
};

use crate::geometry::{Layout, Size};
use crate::presenter::Frame;

use super::{Surface, Window, error, string, video::hint};

pub struct Renderer {
	renderer: NonNull<SDL_Renderer>,
	texture: Option<NonNull<SDL_Texture>>,
	#[cfg(target_os = "emscripten")]
	upscaled: Option<NonNull<SDL_Texture>>,
}

impl Renderer {
	pub fn new(window: Window) -> Option<Self> {
		hint(
			SDL_HINT_RENDER_DRIVER,
			if cfg!(target_os = "emscripten") {
				c"opengles2,software"
			} else {
				c"vulkan,metal,direct3d12,opengl,software"
			},
		);
		let renderer = unsafe { SDL_CreateRenderer(window.raw(), ptr::null()) };
		let Some(renderer) = NonNull::new(renderer) else {
			log(Level::Warn, format_args!("SDL_CreateRenderer: {}", error()));
			return None;
		};
		// Refresh pacing lives on the display. SDL's vsync would block here.
		unsafe { SDL_SetRenderVSync(renderer.as_ptr(), SDL_RENDERER_VSYNC_DISABLED) };
		let api = format!(
			"SDL_Renderer {}",
			string(unsafe { SDL_GetRendererName(renderer.as_ptr()) })
		);
		let mode = "paced to the refresh rate, no waiting for vblank";
		log(Level::Info, format_args!("presentation: {api}, {mode}"));
		#[cfg(feature = "debug-overlay")]
		crate::overlay::register_display();
		#[cfg(feature = "debug-overlay")]
		unsafe {
			civ3_overlay::init_renderer(
				window.raw(),
				renderer.as_ptr(),
				civ3_overlay::Presenter {
					api,
					device: String::new(),
					mode: mode.into(),
				},
			);
		}
		Some(Self {
			renderer,
			texture: None,
			#[cfg(target_os = "emscripten")]
			upscaled: None,
		})
	}

	pub fn resize(&mut self, size: Size) {
		if let Some(texture) = self.texture.take() {
			unsafe { SDL_DestroyTexture(texture.as_ptr()) };
		}
		let texture = unsafe {
			SDL_CreateTexture(
				self.renderer.as_ptr(),
				SDL_PIXELFORMAT_XRGB8888,
				SDL_TEXTUREACCESS_STREAMING,
				size.width as i32,
				size.height as i32,
			)
		};
		let Some(texture) = NonNull::new(texture) else {
			fatal(format_args!("SDL_CreateTexture: {}", error()));
		};
		unsafe { SDL_SetTextureScaleMode(texture.as_ptr(), SDL_SCALEMODE_PIXELART) };
		self.texture = Some(texture);
		#[cfg(target_os = "emscripten")]
		self.prepare_scaling(size);
	}

	// SDL's GLES2 pixel-art filter falls back to nearest sampling. At 1.5x,
	// adjacent strokes can end up one or two pixels wide. Enlarge by the
	// nearest whole factor first, then blend only at the pixel boundaries.
	#[cfg(target_os = "emscripten")]
	fn prepare_scaling(&mut self, size: Size) {
		use sdl3_sys::surface::{SDL_SCALEMODE_LINEAR, SDL_SCALEMODE_NEAREST};
		let renderer = self.renderer.as_ptr();
		if let Some(old) = self.upscaled.take() {
			unsafe { SDL_DestroyTexture(old.as_ptr()) };
		}
		let (mut w, mut h) = (0, 0);
		unsafe { SDL_GetRenderOutputSize(renderer, &mut w, &mut h) };
		let scale = (w as f32 / size.width as f32).min(h as f32 / size.height as f32);
		if scale.fract() == 0.0 {
			return;
		}
		let factor = scale.round() as i32;
		if factor > 1 {
			self.upscaled = NonNull::new(unsafe {
				SDL_CreateTexture(
					renderer,
					SDL_PIXELFORMAT_XRGB8888,
					SDL_TEXTUREACCESS_TARGET,
					size.width as i32 * factor,
					size.height as i32 * factor,
				)
			});
		}
		// Downscaling and devices without a large enough render target use
		// linear sampling directly on the original texture.
		let source = self.texture.unwrap().as_ptr();
		if let Some(target) = self.upscaled {
			unsafe {
				SDL_SetTextureScaleMode(source, SDL_SCALEMODE_NEAREST);
				SDL_SetTextureScaleMode(target.as_ptr(), SDL_SCALEMODE_LINEAR);
			}
		} else {
			unsafe { SDL_SetTextureScaleMode(source, SDL_SCALEMODE_LINEAR) };
		}
	}

	fn upload(&self, frame: &Frame<'_>) {
		if let Some(damage) = frame.damage {
			let width = frame.layout.screen.width as usize;
			let offset = damage.top as usize * width + damage.left as usize;
			let rect = super::video::rect(damage);
			// SAFETY: the rectangle is clipped to the framebuffer, with full
			// screen pitch between its rows.
			unsafe {
				SDL_UpdateTexture(
					self.texture.unwrap().as_ptr(),
					&rect,
					frame.pixels[offset..].as_ptr().cast(),
					(width * 4) as i32,
				);
			}
		}
	}

	fn draw(&self, layout: Layout, width: i32, height: i32) {
		let renderer = self.renderer.as_ptr();
		let rect = layout.rect(width, height);
		let source = self.texture.unwrap().as_ptr();
		#[cfg(target_os = "emscripten")]
		let source = if let Some(target) = self.upscaled {
			unsafe {
				let destination = SDL_GetRenderTarget(renderer);
				SDL_SetRenderTarget(renderer, target.as_ptr());
				SDL_RenderTexture(renderer, source, ptr::null(), ptr::null());
				SDL_SetRenderTarget(renderer, destination);
			}
			target.as_ptr()
		} else {
			source
		};
		let dst = SDL_FRect {
			x: rect.left as f32,
			y: rect.top as f32,
			w: rect.width() as f32,
			h: rect.height() as f32,
			..SDL_FRect::default()
		};
		unsafe {
			SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
			SDL_RenderClear(renderer);
			SDL_RenderTexture(renderer, source, ptr::null(), &dst);
		}
	}

	pub fn present(&self, frame: &Frame<'_>) {
		self.upload(frame);
		let renderer = self.renderer.as_ptr();
		let (mut w, mut h) = (0, 0);
		unsafe { SDL_GetCurrentRenderOutputSize(renderer, &mut w, &mut h) };
		self.draw(frame.layout, w, h);
		#[cfg(feature = "debug-overlay")]
		if crate::overlay::build(frame.damage) {
			civ3_overlay::render_renderer();
		}
		unsafe { SDL_RenderPresent(renderer) };
	}

	pub fn capture(&self, frame: &Frame<'_>, width: i32, height: i32) -> Option<Vec<u8>> {
		self.upload(frame);
		let renderer = self.renderer.as_ptr();
		let target = NonNull::new(unsafe {
			SDL_CreateTexture(
				renderer,
				SDL_PIXELFORMAT_XRGB8888,
				SDL_TEXTUREACCESS_TARGET,
				width,
				height,
			)
		})?;
		let shot = unsafe {
			SDL_SetRenderTarget(renderer, target.as_ptr());
			self.draw(frame.layout, width, height);
			let shot = Surface::new(SDL_RenderReadPixels(renderer, ptr::null()));
			SDL_SetRenderTarget(renderer, ptr::null_mut());
			SDL_DestroyTexture(target.as_ptr());
			shot
		};
		shot?.rgb()
	}
}

impl Drop for Renderer {
	fn drop(&mut self) {
		crate::overlay::shutdown();
		// SDL destroys any remaining textures with their renderer.
		unsafe { SDL_DestroyRenderer(self.renderer.as_ptr()) };
	}
}

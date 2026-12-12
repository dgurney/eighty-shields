use std::time::{Duration, Instant};

use civ3_core::log::{Level, enabled, fatal, log};

use civ3_io::config::{Backend, Config};

use crate::geometry::{Layout, Rect, Size};
use crate::sdl::{Gpu, Renderer, Window};

pub struct Frame<'a> {
	pub layout: Layout,
	pub pixels: &'a [u32],
	pub damage: Option<Rect>,
}

#[derive(Clone, Copy, PartialEq, Eq)]
pub enum PresentResult {
	Presented,
	Busy,
	Failed,
}

pub enum Presenter {
	Gpu(Gpu),
	Renderer(Renderer),
}

impl Presenter {
	pub fn new(window: Window, config: &Config) -> Self {
		if !cfg!(target_os = "emscripten") && config.backend != Backend::Renderer {
			if let Some(gpu) = Gpu::new(window, config, &config.gpu_driver) {
				return Self::Gpu(gpu);
			}
			if config.backend == Backend::Gpu {
				fatal(format_args!(
					"SDL_GPU presentation unavailable (Backend=gpu)"
				));
			}
			log(
				Level::Warn,
				format_args!("SDL_GPU unavailable; presenting with SDL_Renderer"),
			);
		}
		Self::Renderer(
			Renderer::new(window)
				.unwrap_or_else(|| fatal(format_args!("no way to present to the window"))),
		)
	}

	pub fn resize(&mut self, size: Size) {
		match self {
			Self::Gpu(gpu) => gpu.resize(size),
			Self::Renderer(renderer) => renderer.resize(size),
		}
	}

	pub fn present(&mut self, frame: &Frame<'_>) -> PresentResult {
		match self {
			Self::Gpu(gpu) => gpu.present(frame),
			Self::Renderer(renderer) => {
				renderer.present(frame);
				PresentResult::Presented
			}
		}
	}

	pub fn capture(&self, frame: &Frame<'_>, width: i32, height: i32) -> Option<Vec<u8>> {
		match self {
			Self::Gpu(gpu) => gpu.capture(frame, width, height),
			Self::Renderer(renderer) => renderer.capture(frame, width, height),
		}
	}
}

#[derive(Default)]
pub struct Stats {
	since: Option<Instant>,
	frames: u32,
	busy: u32,
	total: Duration,
	worst: Duration,
}

impl Stats {
	pub fn note(&mut self, start: Instant, result: PresentResult) {
		if !enabled(Level::Debug) {
			return;
		}
		let now = Instant::now();
		let since = *self.since.get_or_insert(start);
		if result == PresentResult::Presented {
			self.frames += 1;
		} else {
			self.busy += 1;
		}
		self.total += now - start;
		self.worst = self.worst.max(now - start);
		if now - since < Duration::from_secs(5) {
			return;
		}
		let calls = f64::from(self.frames + self.busy);
		log(
			Level::Debug,
			format_args!(
				"present: {} frames, {} retries in {:.1} s; present() avg {:.3} ms, max {:.3} ms",
				self.frames,
				self.busy,
				(now - since).as_secs_f64(),
				self.total.as_secs_f64() * 1000.0 / calls,
				self.worst.as_secs_f64() * 1000.0
			),
		);
		*self = Self {
			since: Some(now),
			..Self::default()
		};
	}
}

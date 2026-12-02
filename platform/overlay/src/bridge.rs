use std::cell::RefCell;
use std::sync::Mutex;
use std::time::{Duration, Instant};

use egui::{Context, Pos2, Rect};
use sdl3_sys::everything::*;

use crate::model::{Log, LogLine, Performance};
use crate::render::{Frame, Gpu, Renderer};
use crate::sdl_input::SdlInput;
use crate::ui::Panels;

#[cxx::bridge(namespace = "platform::host::overlay::native")]
pub(crate) mod ffi {
	struct Presenter {
		api: String,
		device: String,
		mode: String,
	}

	struct DisplayFacts {
		game_w: u32,
		game_h: u32,
		paced_rate: f64,
		keep_aspect: bool,
		integer_scale: bool,
	}

	struct RuntimeFacts {
		deterministic: bool,
		watching: bool,
		game_s: f64,
		wall_s: f64,
		update_rate: i32,
	}

	struct Probe {
		available: bool,
		can_set_debug: bool,
		turn: i32,
		debug_bits: u32,
		random: u32,
		has_holdrand: bool,
		holdrand: u32,
	}

	struct HeapUsage {
		blocks: usize,
		bytes: usize,
	}

	struct Hash {
		available: bool,
		value: u64,
		elsewhere: u64,
	}

	struct Point {
		x: f32,
		y: f32,
	}

	struct Damage {
		x: i32,
		y: i32,
		w: i32,
		h: i32,
	}

	unsafe extern "C++" {
		include!("video/overlay_native.h");
		#[namespace = ""]
		type SDL_Window;
		#[namespace = ""]
		type SDL_Renderer;
		#[namespace = ""]
		type SDL_GPUDevice;
		#[namespace = ""]
		type SDL_GPUCommandBuffer;
		#[namespace = ""]
		type SDL_GPURenderPass;
		#[namespace = ""]
		type SDL_Event;

		fn window_point(x: i32, y: i32) -> Point;
		fn display_facts() -> DisplayFacts;
		fn runtime_facts() -> RuntimeFacts;
		fn game_probe() -> Probe;
		fn set_debug_mode(on: bool);
		fn heap_usage() -> HeapUsage;
		fn has_value_walk() -> bool;
		fn hash_game() -> Hash;
		fn dump_game(hash: &mut u64) -> String;
		fn state_report() -> String;
		fn log_level() -> u8;
		fn set_log_level(level: u8);
		fn render_warning(error: &str);
	}

	extern "Rust" {
		unsafe fn init_gpu(
			window: *mut SDL_Window,
			device: *mut SDL_GPUDevice,
			format: i32,
			presenter: Presenter,
			vert_spv: &[u8],
			frag_spv: &[u8],
			msl: &[u8],
		);
		unsafe fn init_renderer(
			window: *mut SDL_Window,
			renderer: *mut SDL_Renderer,
			presenter: Presenter,
		);
		fn shutdown();
		fn visible() -> bool;
		fn wants_frame() -> bool;
		fn build(damage: Damage) -> bool;
		unsafe fn prepare_gpu(cmd: *mut SDL_GPUCommandBuffer);
		unsafe fn render_gpu(pass: *mut SDL_GPURenderPass);
		fn render_renderer();
		fn note_present(presented: bool, seconds: f64);
		unsafe fn handle_event(
			event: *const SDL_Event,
			script_device: u32,
			deterministic: bool,
		) -> bool;
		fn push_log(level: u8, seconds: f64, text: String);
	}
}

enum Backend {
	Gpu(Gpu),
	Renderer(Renderer),
}

struct Overlay {
	presenter: ffi::Presenter,
	ctx: Context,
	input: SdlInput,
	backend: Backend,
	frame: Frame,
	panels: Panels,
	performance: Performance,
	visible: bool,
	erase: bool,
	last_frame: Option<Instant>,
}

thread_local! {
	// SDL uses the same thread for events, presentation and device teardown.
	static OVERLAY: RefCell<Option<Overlay>> = const { RefCell::new(None) };
}

// Exit handlers can still pump the game after the thread-local overlay has
// been dropped, for example when Xlib exits after a display disconnect.
fn with_overlay<T>(f: impl FnOnce(&mut Overlay) -> T) -> Option<T> {
	OVERLAY
		.try_with(|state| state.borrow_mut().as_mut().map(f))
		.ok()
		.flatten()
}

pub(crate) static LOG: Mutex<Log> = Mutex::new(Log::new());

fn init(window: *mut SDL_Window, backend: Backend, presenter: ffi::Presenter) {
	let now = Instant::now();
	let ctx = Context::default();
	ctx.options_mut(|options| options.zoom_with_keyboard = false);
	ctx.style_mut(|style| style.interaction.selectable_labels = false);
	let overlay = Overlay {
		presenter,
		ctx,
		input: SdlInput::new(window),
		backend,
		frame: Frame::default(),
		panels: Panels::new(now),
		performance: Performance::new(now),
		visible: false,
		erase: false,
		last_frame: None,
	};
	OVERLAY.with_borrow_mut(|state| *state = Some(overlay));
}

unsafe fn init_gpu(
	window: *mut ffi::SDL_Window,
	device: *mut ffi::SDL_GPUDevice,
	format: i32,
	presenter: ffi::Presenter,
	vert_spv: &[u8],
	frag_spv: &[u8],
	msl: &[u8],
) {
	match Gpu::new(
		device.cast(),
		SDL_GPUTextureFormat(format),
		vert_spv,
		frag_spv,
		msl,
	) {
		Ok(gpu) => init(window.cast(), Backend::Gpu(gpu), presenter),
		Err(error) => ffi::render_warning(&error),
	}
}

unsafe fn init_renderer(
	window: *mut ffi::SDL_Window,
	renderer: *mut ffi::SDL_Renderer,
	presenter: ffi::Presenter,
) {
	init(
		window.cast(),
		Backend::Renderer(Renderer::new(renderer.cast())),
		presenter,
	);
}

fn shutdown() {
	let _ = OVERLAY.try_with(|state| *state.borrow_mut() = None);
	LOG.lock().unwrap().lines.clear();
}

fn visible() -> bool {
	with_overlay(|overlay| overlay.visible).unwrap_or(false)
}

fn wants_frame() -> bool {
	with_overlay(|overlay| {
		overlay.erase
			|| (overlay.visible
				&& overlay
					.last_frame
					.is_none_or(|t| t.elapsed() >= Duration::from_secs_f64(1.0 / 60.0)))
	})
	.unwrap_or(false)
}

fn build(damage: ffi::Damage) -> bool {
	with_overlay(|overlay| {
		overlay.erase = false;
		if !overlay.visible {
			return false;
		}
		let now = Instant::now();
		overlay.last_frame = Some(now);
		let input = overlay.input.begin_frame();
		let screen = input.screen_rect.unwrap_or(Rect::ZERO);
		let viewport = overlay.input.viewport();
		let damage = (damage.w > 0 && damage.h > 0).then_some(damage);
		if damage.is_some() {
			overlay.performance.note_damage(now);
		}
		overlay.panels.note_damage(damage, now);
		let facts = ffi::runtime_facts();
		let game = ffi::game_probe();
		overlay.panels.update_rng(&game, now);
		let paint_cursor = overlay.input.cursor_hidden();
		let output = overlay.ctx.run(input, |ctx| {
			overlay.panels.show(
				ctx,
				screen,
				&overlay.presenter,
				&overlay.performance,
				&facts,
				&game,
				viewport.pixels,
			);
			overlay.panels.damage_marks(ctx, viewport, now);
			if paint_cursor {
				if let Some(pos) = ctx.input(|i| i.pointer.hover_pos()) {
					draw_cursor(ctx, pos);
				}
			}
		});
		overlay.input.end_frame(output.platform_output);
		overlay.frame.update(
			&overlay.ctx,
			output.shapes,
			output.pixels_per_point,
			viewport.pixels,
			output.textures_delta,
		);
		overlay.frame.has_work()
	})
	.unwrap_or(false)
}

fn draw_cursor(ctx: &Context, p: Pos2) {
	use egui::{Color32, LayerId, Order, Shape, Stroke, vec2};
	let outline = [p, p + vec2(0., 17.), p + vec2(5., 12.), p + vec2(12., 12.)];
	let painter = ctx.layer_painter(LayerId::new(Order::Tooltip, egui::Id::new("cursor")));
	painter.add(Shape::convex_polygon(
		outline.into(),
		Color32::WHITE,
		Stroke::new(1.0_f32, Color32::BLACK),
	));
}

unsafe fn prepare_gpu(cmd: *mut ffi::SDL_GPUCommandBuffer) {
	with_overlay(|overlay| {
		if let Backend::Gpu(gpu) = &mut overlay.backend {
			gpu.prepare(cmd.cast(), &mut overlay.frame);
		}
	});
}

unsafe fn render_gpu(pass: *mut ffi::SDL_GPURenderPass) {
	with_overlay(|overlay| {
		if let Backend::Gpu(gpu) = &mut overlay.backend {
			gpu.draw(pass.cast(), &mut overlay.frame);
		}
	});
}

fn render_renderer() {
	with_overlay(|overlay| {
		if let Backend::Renderer(renderer) = &mut overlay.backend {
			renderer.draw(&mut overlay.frame);
		}
	});
}

fn note_present(presented: bool, seconds: f64) {
	with_overlay(|overlay| {
		overlay
			.performance
			.note_present(presented, seconds, Instant::now());
	});
}

unsafe fn handle_event(
	event: *const ffi::SDL_Event,
	script_device: u32,
	deterministic: bool,
) -> bool {
	with_overlay(|overlay| {
		// The presenter hands us an SDL_Event valid for this call.
		let event = unsafe { &*event.cast::<SDL_Event>() };
		let result = overlay.input.handle(
			event,
			script_device,
			&overlay.ctx,
			overlay.visible,
			deterministic,
		);
		if result.toggle {
			overlay.visible = !overlay.visible;
			if overlay.visible {
				overlay.panels.reset_rng(Instant::now());
				overlay.last_frame = None;
			} else {
				overlay.erase = true;
				overlay.input.close(&overlay.ctx);
			}
		}
		result.take
	})
	.unwrap_or(false)
}

fn push_log(level: u8, seconds: f64, text: String) {
	LOG.lock().unwrap().push(LogLine {
		level: level.into(),
		seconds,
		text,
	});
}

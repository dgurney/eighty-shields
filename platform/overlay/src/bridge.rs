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
		fn install_log_sink(enabled: bool);
	}

	extern "Rust" {
		#[cxx_name = "init_gpu"]
		unsafe fn cpp_init_gpu(
			window: *mut SDL_Window,
			device: *mut SDL_GPUDevice,
			format: i32,
			presenter: Presenter,
		);
		#[cxx_name = "init_renderer"]
		unsafe fn cpp_init_renderer(
			window: *mut SDL_Window,
			renderer: *mut SDL_Renderer,
			presenter: Presenter,
		);
		fn shutdown();
		fn visible() -> bool;
		fn wants_frame() -> bool;
		#[cxx_name = "build"]
		fn cpp_build(damage: Damage) -> bool;
		#[cxx_name = "prepare_gpu"]
		unsafe fn cpp_prepare_gpu(cmd: *mut SDL_GPUCommandBuffer);
		#[cxx_name = "render_gpu"]
		unsafe fn cpp_render_gpu(pass: *mut SDL_GPURenderPass);
		fn render_renderer();
		fn note_present(presented: bool, seconds: f64);
		#[cxx_name = "handle_event"]
		unsafe fn cpp_handle_event(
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

/// # Safety
/// The window and device must stay live on this thread until `shutdown`.
pub unsafe fn init_gpu(
	window: *mut SDL_Window,
	device: *mut SDL_GPUDevice,
	format: SDL_GPUTextureFormat,
	presenter: ffi::Presenter,
) {
	match Gpu::new(device, format) {
		Ok(gpu) => init(window, Backend::Gpu(gpu), presenter),
		Err(error) => ffi::render_warning(&error),
	}
	ffi::install_log_sink(true);
}

/// # Safety
/// The window and renderer must stay live on this thread until `shutdown`.
pub unsafe fn init_renderer(
	window: *mut SDL_Window,
	renderer: *mut SDL_Renderer,
	presenter: ffi::Presenter,
) {
	init(
		window,
		Backend::Renderer(Renderer::new(renderer)),
		presenter,
	);
	ffi::install_log_sink(true);
}

pub fn shutdown() {
	ffi::install_log_sink(false);
	let _ = OVERLAY.try_with(|state| *state.borrow_mut() = None);
	LOG.lock().unwrap().lines.clear();
}

pub fn visible() -> bool {
	with_overlay(|overlay| overlay.visible).unwrap_or(false)
}

pub fn wants_frame() -> bool {
	with_overlay(|overlay| {
		overlay.erase
			|| (overlay.visible
				&& overlay
					.last_frame
					.is_none_or(|t| t.elapsed() >= Duration::from_secs_f64(1.0 / 60.0)))
	})
	.unwrap_or(false)
}

pub fn build(damage: Option<ffi::Damage>) -> bool {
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
		let damage = damage.filter(|rect| rect.w > 0 && rect.h > 0);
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

/// # Safety
/// The command buffer must be recording on the overlay's device, outside a render pass.
pub unsafe fn prepare_gpu(cmd: *mut SDL_GPUCommandBuffer) {
	with_overlay(|overlay| {
		if let Backend::Gpu(gpu) = &mut overlay.backend {
			gpu.prepare(cmd, &mut overlay.frame);
		}
	});
}

/// # Safety
/// The render pass must be active on the overlay's device after `prepare_gpu`.
pub unsafe fn render_gpu(pass: *mut SDL_GPURenderPass) {
	with_overlay(|overlay| {
		if let Backend::Gpu(gpu) = &mut overlay.backend {
			gpu.draw(pass, &mut overlay.frame);
		}
	});
}

pub fn render_renderer() {
	with_overlay(|overlay| {
		if let Backend::Renderer(renderer) = &mut overlay.backend {
			renderer.draw(&mut overlay.frame);
		}
	});
}

pub fn note_present(presented: bool, seconds: f64) {
	with_overlay(|overlay| {
		overlay
			.performance
			.note_present(presented, seconds, Instant::now());
	});
}

/// # Safety
/// The event must contain the SDL payload indicated by its type, with any
/// pointer members valid for the duration of this call.
pub unsafe fn handle_event(event: &SDL_Event, script_device: u32, deterministic: bool) -> bool {
	with_overlay(|overlay| {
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

unsafe fn cpp_init_gpu(
	window: *mut ffi::SDL_Window,
	device: *mut ffi::SDL_GPUDevice,
	format: i32,
	presenter: ffi::Presenter,
) {
	unsafe {
		init_gpu(
			window.cast(),
			device.cast(),
			SDL_GPUTextureFormat(format),
			presenter,
		)
	};
}

unsafe fn cpp_init_renderer(
	window: *mut ffi::SDL_Window,
	renderer: *mut ffi::SDL_Renderer,
	presenter: ffi::Presenter,
) {
	unsafe { init_renderer(window.cast(), renderer.cast(), presenter) };
}

fn cpp_build(damage: ffi::Damage) -> bool {
	build(Some(damage))
}

unsafe fn cpp_prepare_gpu(cmd: *mut ffi::SDL_GPUCommandBuffer) {
	unsafe { prepare_gpu(cmd.cast()) };
}

unsafe fn cpp_render_gpu(pass: *mut ffi::SDL_GPURenderPass) {
	unsafe { render_gpu(pass.cast()) };
}

unsafe fn cpp_handle_event(
	event: *const ffi::SDL_Event,
	script_device: u32,
	deterministic: bool,
) -> bool {
	unsafe { handle_event(&*event.cast::<SDL_Event>(), script_device, deterministic) }
}

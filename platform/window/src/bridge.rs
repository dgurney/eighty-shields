#![allow(unsafe_code)]

use crate::{dialog, display, events, geometry, keys, queue, rounds, window};

#[cxx::bridge(namespace = "platform::window_bridge")]
pub mod ffi {
	#[derive(Clone, Copy, Default)]
	struct Rect {
		left: i32,
		top: i32,
		right: i32,
		bottom: i32,
	}

	#[derive(Clone, Copy, Default)]
	struct NativeSize {
		width: u32,
		height: u32,
	}

	#[derive(Clone, Copy, Default)]
	struct NativeMode {
		width: u32,
		height: u32,
		bpp: u32,
		hz: u32,
	}

	#[derive(Clone, Copy)]
	struct NativeConfig {
		fullscreen: bool,
		high_dpi: bool,
		game_width: i32,
		game_height: i32,
		scale: f64,
		keep_aspect: bool,
		integer_scale: bool,
		backend: u8,
		present_mode: u8,
		frames_in_flight: i32,
		window_width: i32,
		window_height: i32,
	}

	#[derive(Clone, Copy, Default)]
	struct Point {
		x: i32,
		y: i32,
	}

	#[derive(Clone, Copy)]
	struct WindowPoint {
		x: f32,
		y: f32,
	}

	#[derive(Clone, Copy, Default)]
	struct NativePlacement {
		frame: Rect,
		painting: Rect,
		painting_active: bool,
	}

	#[derive(Clone, Copy, Default)]
	struct NativeEvent {
		kind: u8,
		key: u32,
		system: bool,
		character: u32,
		button: u32,
		x: i32,
		y: i32,
		wheel: i32,
		width: i32,
		height: i32,
		active: bool,
		area: Rect,
		tick_object: usize,
		timer_tick: usize,
		timer_user: usize,
		timer_id: u32,
		scancode: u32,
		modifiers: u32,
	}

	struct DialogFilter {
		description: Vec<u8>,
		patterns: Vec<u8>,
	}
	struct DialogAnswer {
		chosen: bool,
		path: Vec<u8>,
	}

	// The native caller owns every callable, effect name and borrowed SDL
	// object for the time it is used. These hooks keep the other platform
	// components on the same thread and at the same points in the pump.
	unsafe extern "C++" {
		include!("window/native.h");
		type StillCall;
		fn native_config() -> NativeConfig;
		fn native_gpu_driver() -> Vec<u8>;
		fn native_update_rate() -> i32;
		fn game_chooses_display() -> bool;
		fn native_tick_count() -> u32;
		fn register_window_save();
		fn save_window_size(width: i32, height: i32);
		fn exit_from_window();
		fn deliver(handler: usize, event: &NativeEvent);
		fn run_close_handler(handler: usize) -> bool;
		fn timer_tick(tick: usize, id: u32, user: usize);
		fn run_due_timers();
		fn dispatch_network();
		fn advance_audio();
		fn next_threaded_due() -> u64;
		fn next_net_due() -> u64;
		fn digest_row(row: &[u32], seed: u64) -> u64;
		fn native_memory_hash(bytes: &mut u64) -> u64;
		fn forget_waiting_rows();
		fn convert_waiting_rows(pixels: &mut [u32], width: u32, height: u32);
		fn profile_begin(children: &mut u64) -> u64;
		fn profile_end(start: u64, children: u64);
		fn still_at(still: &StillCall, first: u32, until: &mut u32) -> bool;
		fn haptic_long_press();
	}

	extern "Rust" {
		fn display_init();
		fn save_window_size_on_exit();
		fn current_mode() -> NativeMode;
		fn display_modes() -> Vec<NativeMode>;
		fn set_mode(mode: NativeMode) -> bool;
		fn restore_desktop_mode();
		fn screen(convert: bool) -> *mut u32;
		fn screen_pitch() -> u32;
		fn shows_screen() -> bool;
		fn damage(x: i32, y: i32, w: i32, h: i32);
		fn present(force: bool);
		fn fit_wanted() -> bool;
		fn refit_clamp_pointer() -> NativeSize;
		fn fullscreen() -> bool;
		fn fullscreen_only() -> bool;
		fn set_fullscreen(on: bool);
		fn apply_settings();
		fn screen_to_window(x: i32, y: i32) -> WindowPoint;

		fn open_window(title: &[u8], handler: usize) -> NativeSize;
		fn close_window();
		fn show_window() -> bool;
		fn set_bounds(bounds: Rect) -> bool;
		fn window_placement(out: &mut NativePlacement) -> bool;
		fn invalidate(has_area: bool, area: Rect);
		fn pointer() -> Point;
		fn has_focus() -> bool;
		fn peek(out: &mut NativeEvent, filter: u32, remove: bool) -> bool;
		fn wait() -> bool;
		fn translate(event: NativeEvent);
		fn dispatch(event: NativeEvent);
		fn post_key_down(key: u32) -> bool;
		fn post_timer_tick(object: usize) -> bool;
		fn set_close_handler(handler: usize);
		fn start_queued_timer(interval: u32, tick: usize, user: usize) -> u32;
		fn cancel_queued_timer(id: u32) -> bool;

		fn async_key(key: u32) -> bool;
		fn previous_key(key: u32) -> bool;
		fn toggled_key(key: u32) -> bool;
		fn key_to_char(key: u32) -> u32;
		fn cursor() -> u32;
		fn set_cursor(cursor: u32) -> u32;
		fn show_cursor(visible: bool) -> i32;
		fn confine_cursor(confined: bool) -> bool;
		fn clipboard_set(text: &[u8]) -> bool;
		fn clipboard_read() -> DialogAnswer;

		fn begin_round_loop() -> u64;
		fn frame_wait(address: u32, invocation: u64, still: &StillCall);
		fn round_reading(ms: u32);
		fn round_untimed_reading();
		fn round_game_code_ran();
		fn round_effect(what: usize);

		fn dialog_has_file_box() -> bool;
		fn dialog_answer(chosen: bool, path: &[u8]);
		fn dialog_choose(
			save: bool,
			filters: &[DialogFilter],
			file: &[u8],
			folder: &[u8],
			extension: &[u8],
		) -> DialogAnswer;
		fn dialog_message(text: &[u8], caption: &[u8], multiple: bool, icon: u8) -> u32;
	}
}

impl From<geometry::Rect> for ffi::Rect {
	fn from(r: geometry::Rect) -> Self {
		Self {
			left: r.left,
			top: r.top,
			right: r.right,
			bottom: r.bottom,
		}
	}
}
impl From<ffi::Rect> for geometry::Rect {
	fn from(r: ffi::Rect) -> Self {
		Self {
			left: r.left,
			top: r.top,
			right: r.right,
			bottom: r.bottom,
		}
	}
}

impl From<geometry::Size> for ffi::NativeSize {
	fn from(s: geometry::Size) -> Self {
		Self {
			width: s.width,
			height: s.height,
		}
	}
}

impl From<queue::Event> for ffi::NativeEvent {
	fn from(e: queue::Event) -> Self {
		Self {
			kind: e.kind as u8,
			key: e.key,
			system: e.system,
			character: e.character,
			button: e.button,
			x: e.x,
			y: e.y,
			wheel: e.wheel,
			width: e.width,
			height: e.height,
			active: e.active,
			area: e.area.into(),
			tick_object: e.tick_object,
			timer_tick: e.timer.tick,
			timer_user: e.timer.user,
			timer_id: e.timer_id,
			scancode: e.scancode,
			modifiers: e.modifiers,
		}
	}
}

impl From<ffi::NativeEvent> for queue::Event {
	fn from(e: ffi::NativeEvent) -> Self {
		Self {
			kind: e.kind.into(),
			key: e.key,
			system: e.system,
			character: e.character,
			button: e.button,
			x: e.x,
			y: e.y,
			wheel: e.wheel,
			width: e.width,
			height: e.height,
			active: e.active,
			area: e.area.into(),
			tick_object: e.tick_object,
			timer: queue::Callback {
				tick: e.timer_tick,
				user: e.timer_user,
			},
			timer_id: e.timer_id,
			scancode: e.scancode,
			modifiers: e.modifiers,
		}
	}
}

use display::{
	apply_settings, current_mode, damage, display_modes, fit_wanted, fullscreen, fullscreen_only,
	init as display_init, present, restore_desktop_mode,
	save_window_size as save_window_size_on_exit, screen, screen_pitch, screen_to_window,
	set_fullscreen, set_mode, shows_screen,
};
use events::{
	async_key, confine_cursor, cursor, previous_key, set_cursor, show_cursor, toggled_key,
};
use keys::key_to_char;
use rounds::{
	begin_loop as begin_round_loop, effect_address as round_effect, frame_wait,
	game_code_ran as round_game_code_ran, reading as round_reading,
	untimed_reading as round_untimed_reading,
};
use window::{
	cancel_queued_timer, close as close_window, has_focus, post_key_down, post_timer_tick,
	set_close_handler, show as show_window, wait,
};

fn refit_clamp_pointer() -> ffi::NativeSize {
	let Some(size) = display::refit() else {
		return ffi::NativeSize::default();
	};
	events::clamp_pointer(size);
	size.into()
}

fn open_window(title: &[u8], handler: usize) -> ffi::NativeSize {
	window::open(title, handler).into()
}
fn set_bounds(bounds: ffi::Rect) -> bool {
	window::set_bounds(bounds.into())
}
fn window_placement(out: &mut ffi::NativePlacement) -> bool {
	let Some((frame, painting)) = window::placement() else {
		return false;
	};
	*out = ffi::NativePlacement {
		frame: frame.into(),
		painting: painting.unwrap_or_default().into(),
		painting_active: painting.is_some(),
	};
	true
}
fn invalidate(has_area: bool, area: ffi::Rect) {
	window::invalidate(has_area.then(|| area.into()), false);
}
fn pointer() -> ffi::Point {
	let (x, y) = window::pointer();
	ffi::Point { x, y }
}

fn peek(out: &mut ffi::NativeEvent, filter: u32, remove: bool) -> bool {
	let Some(event) = window::peek(queue::Filter(filter), remove) else {
		return false;
	};
	*out = event.into();
	true
}

fn translate(event: ffi::NativeEvent) {
	events::translate(event.into());
}
fn dispatch(event: ffi::NativeEvent) {
	window::dispatch(event.into());
}
fn start_queued_timer(interval: u32, tick: usize, user: usize) -> u32 {
	window::start_queued_timer(interval, queue::Callback { tick, user })
}

fn clipboard_set(text: &[u8]) -> bool {
	events::clipboard_set(text)
}
fn clipboard_read() -> ffi::DialogAnswer {
	events::clipboard_read().into()
}

impl From<Option<Vec<u8>>> for ffi::DialogAnswer {
	fn from(answer: Option<Vec<u8>>) -> Self {
		Self {
			chosen: answer.is_some(),
			path: answer.unwrap_or_default(),
		}
	}
}

fn dialog_has_file_box() -> bool {
	dialog::has_file_box()
}
fn dialog_answer(chosen: bool, path: &[u8]) {
	dialog::answer(chosen.then(|| path.to_vec()));
}
fn dialog_choose(
	save: bool,
	filters: &[ffi::DialogFilter],
	file: &[u8],
	folder: &[u8],
	extension: &[u8],
) -> ffi::DialogAnswer {
	dialog::choose(save, filters, file, folder, extension).into()
}
fn dialog_message(text: &[u8], caption: &[u8], multiple: bool, icon: u8) -> u32 {
	dialog::message(text, caption, multiple, icon)
}

pub fn last_effect() -> &'static std::ffi::CStr {
	// SAFETY: both sets of callers pass names with static storage.
	unsafe { std::ffi::CStr::from_ptr(rounds::last_effect_address() as *const _) }
}

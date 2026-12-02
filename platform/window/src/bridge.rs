#![allow(unsafe_code)]

use crate::{
	dialog, display, events, geometry, gesture, keys, queue, round_logic, rounds, sdl, window,
};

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
	struct MappedPoint {
		point: Point,
		inside: bool,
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

	#[derive(Clone, Copy)]
	struct GestureAction {
		kind: u8,
		right: bool,
		x: f32,
		y: f32,
	}

	struct GestureState {
		slop: f32,
		long_press_us: u64,
		double_tap_us: u64,
		double_tap_slop: f32,
		state: u8,
		id: u64,
		start: u64,
		pen: bool,
		x0: f32,
		y0: f32,
		x: f32,
		y: f32,
		have_tap: bool,
		tap_t: u64,
		tap_x: f32,
		tap_y: f32,
	}

	#[derive(Clone, Copy)]
	struct TouchMouse {
		window_id: u32,
		device: u32,
		action: GestureAction,
	}

	#[derive(Clone, Copy)]
	struct NativeSeen {
		same_loop: bool,
		readings: u32,
		first: u32,
		last: u32,
		untimed: bool,
		game_code_ran: bool,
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
		fn autotest_tick();
		fn next_threaded_due() -> u64;
		fn next_net_due() -> u64;
		fn next_autotest_due() -> u64;
		fn wait_begin();
		fn wait_end();
		fn polled();
		fn save_screenshot(path: &[u8]) -> bool;
		fn screen_digest() -> u64;
		fn native_memory_hash(bytes: &mut u64) -> u64;
		fn forget_waiting_rows();
		fn convert_waiting_rows(pixels: &mut [u32], width: u32, height: u32);
		fn profile_begin(children: &mut u64) -> u64;
		fn profile_end(start: u64, children: u64);
		fn still_at(still: &StillCall, first: u32, until: &mut u32) -> bool;
		fn overlay_handle_event(event: usize) -> bool;
		fn overlay_init_gpu(
			window: usize,
			device: usize,
			format: i32,
			api: &str,
			gpu: &str,
			mode: &str,
		);
		fn overlay_init_renderer(window: usize, renderer: usize, api: &str, mode: &str);
		fn overlay_shutdown();
		fn overlay_wants_frame() -> bool;
		fn overlay_build(damaged: bool, area: &Rect) -> bool;
		fn overlay_prepare_gpu(cmd: usize);
		fn overlay_render_gpu(cmd: usize, pass: usize);
		fn overlay_render_renderer(renderer: usize);
		fn overlay_note_present(presented: bool, seconds: f64);
		fn haptic_long_press();
	}

	extern "Rust" {
		fn display_init();
		fn save_window_size_on_exit();
		fn display_ready() -> bool;
		fn current_mode() -> NativeMode;
		fn desktop_mode() -> NativeMode;
		fn display_modes() -> Vec<NativeMode>;
		fn set_mode(mode: NativeMode) -> bool;
		fn restore_desktop_mode();
		fn screen(convert: bool) -> *mut u32;
		fn screen_pitch() -> u32;
		fn shows_screen() -> bool;
		fn damage(x: i32, y: i32, w: i32, h: i32);
		fn present(force: bool);
		fn paced_rate() -> f64;
		unsafe fn display_event(event: usize) -> bool;
		fn fit_wanted() -> bool;
		fn refit() -> NativeSize;
		fn refit_clamp_pointer() -> NativeSize;
		fn request_fit(width: u32, height: u32);
		fn fullscreen() -> bool;
		fn set_fullscreen(on: bool);
		fn apply_settings();
		fn window_to_screen(x: f32, y: f32) -> MappedPoint;
		fn screen_to_window(x: i32, y: i32) -> WindowPoint;
		fn sdl_window() -> usize;
		fn set_title(title: &[u8]);
		fn show_display();
		fn set_cursor_visible(visible: bool);
		fn set_cursor_clip(clip: bool);
		fn save_presented(path: &[u8], width: i32, height: i32) -> bool;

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
		fn post_display_change();
		fn queue_focus(gained: bool);
		fn queue_close();
		fn set_close_handler(handler: usize);
		fn start_queued_timer(interval: u32, tick: usize, user: usize) -> u32;
		fn cancel_queued_timer(id: u32) -> bool;

		fn async_key(key: u32) -> bool;
		fn previous_key(key: u32) -> bool;
		fn toggled_key(key: u32) -> bool;
		fn key_to_char(key: u32) -> u32;
		fn cursor() -> u32;
		fn shown_cursor() -> u32;
		fn set_cursor(cursor: u32) -> u32;
		fn show_cursor(visible: bool) -> i32;
		fn confine_cursor(confined: bool) -> bool;
		unsafe fn translate_keyboard(keyboard_event: usize);
		fn clipboard_set(text: &[u8]) -> bool;
		fn clipboard_read() -> DialogAnswer;

		fn gesture_apply(
			state: &mut GestureState,
			operation: u8,
			id: u64,
			x: f32,
			y: f32,
			now: u64,
			pen: bool,
		) -> Vec<GestureAction>;
		fn touch_is_input(kind: u32) -> bool;
		unsafe fn touch_handle(event: usize, now: u64) -> Vec<TouchMouse>;
		fn touch_tick(now: u64) -> Vec<TouchMouse>;
		fn touch_cancel() -> Vec<TouchMouse>;
		fn touch_deadline() -> u64;

		fn begin_round_loop() -> u64;
		fn frame_wait(address: u32, invocation: u64, still: &StillCall);
		fn round_reading(ms: u32);
		fn round_untimed_reading();
		fn round_game_code_ran();
		fn round_effect(what: usize);
		fn round_effects() -> u64;
		fn round_last_effect() -> usize;
		fn round_take(token: u32, invocation: u64) -> NativeSeen;
		fn round_sleeping(on: bool);
		fn round_game_code_ran_since_take() -> bool;
		// Run the native rounds test against the same decisions as frame_wait.
		fn before(a: u32, b: u32) -> bool;
		fn would_sleep(round: NativeSeen, has_until: bool, until: u32, now: u32, pending: bool) -> bool;
		fn dropped(round: NativeSeen, until: u32) -> bool;
		fn slot_end(deadline: u64, now: u64, slot: u64) -> u64;
		fn slot_us(update_rate: u32) -> u64;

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

impl From<gesture::Action> for ffi::GestureAction {
	fn from(a: gesture::Action) -> Self {
		Self {
			kind: a.kind as u8,
			right: a.button == gesture::Button::Right,
			x: a.point.x,
			y: a.point.y,
		}
	}
}

use display::{
	apply_settings, current_mode, damage, desktop_mode, display_modes, fit_wanted, fullscreen,
	init as display_init, paced_rate, present, ready as display_ready, request_fit,
	restore_desktop_mode, save_presented, save_window_size as save_window_size_on_exit, screen,
	screen_pitch, screen_to_window, sdl_window, set_cursor_clip, set_cursor_visible,
	set_fullscreen, set_mode, set_title, show as show_display, shows_screen, window_to_screen,
};
use events::{
	async_key, confine_cursor, cursor, previous_key, set_cursor, show_cursor, shown_cursor,
	toggled_key,
};
use keys::key_to_char;
use round_logic::{before, slot_end, slot_us};
use rounds::{
	begin_loop as begin_round_loop, effect_address as round_effect, effects as round_effects,
	frame_wait, game_code_ran as round_game_code_ran,
	game_code_ran_since_take as round_game_code_ran_since_take,
	last_effect_address as round_last_effect, reading as round_reading, sleeping as round_sleeping,
	untimed_reading as round_untimed_reading,
};
use window::{
	cancel_queued_timer, close as close_window, has_focus, post_display_change, post_key_down,
	post_timer_tick, set_close_handler, show as show_window, wait,
};

unsafe fn display_event(event: usize) -> bool {
	// SAFETY: the C++ adapter supplied a live SDL_Event for this call.
	display::handle_event(&unsafe { sdl::Event::copy_from(event) })
}

fn refit() -> ffi::NativeSize {
	display::refit().unwrap_or_default().into()
}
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
fn queue_focus(gained: bool) {
	events::focus(gained, false);
}
fn queue_close() {
	window::request_close();
}
fn start_queued_timer(interval: u32, tick: usize, user: usize) -> u32 {
	window::start_queued_timer(interval, queue::Callback { tick, user })
}

unsafe fn translate_keyboard(keyboard_event: usize) {
	// SAFETY: the C++ adapter supplied an exclusive SDL_KeyboardEvent for this call.
	unsafe { sdl::edit_keyboard(keyboard_event, events::translate_keyboard) };
}

fn clipboard_set(text: &[u8]) -> bool {
	events::clipboard_set(text)
}
fn clipboard_read() -> ffi::DialogAnswer {
	events::clipboard_read().into()
}

fn gesture_apply(
	state: &mut ffi::GestureState,
	operation: u8,
	id: u64,
	x: f32,
	y: f32,
	now: u64,
	pen: bool,
) -> Vec<ffi::GestureAction> {
	let mut gesture = gesture::Recognizer {
		params: gesture::Params {
			slop: state.slop,
			long_press_us: state.long_press_us,
			double_tap_us: state.double_tap_us,
			double_tap_slop: state.double_tap_slop,
		},
		state: [
			gesture::State::Idle,
			gesture::State::Pending,
			gesture::State::Drag,
			gesture::State::Done,
		][state.state as usize],
		id: state.id,
		start: state.start,
		pen: state.pen,
		origin: gesture::Point {
			x: state.x0,
			y: state.y0,
		},
		last: gesture::Point {
			x: state.x,
			y: state.y,
		},
		tap: state.have_tap.then_some((
			state.tap_t,
			gesture::Point {
				x: state.tap_x,
				y: state.tap_y,
			},
		)),
	};
	let point = gesture::Point { x, y };
	let mut out = Vec::new();
	match operation {
		0 => gesture.down(id, point, now, pen, &mut out),
		1 => gesture.motion(id, point, &mut out),
		2 => gesture.up(id, point, now, &mut out),
		3 => gesture.cancel(&mut out),
		4 => gesture.tick(now, &mut out),
		_ => unreachable!(),
	}
	state.state = gesture.state as u8;
	state.id = gesture.id;
	state.start = gesture.start;
	state.pen = gesture.pen;
	(state.x0, state.y0) = (gesture.origin.x, gesture.origin.y);
	(state.x, state.y) = (gesture.last.x, gesture.last.y);
	state.have_tap = gesture.tap.is_some();
	if let Some((time, tap)) = gesture.tap {
		(state.tap_t, state.tap_x, state.tap_y) = (time, tap.x, tap.y);
	}
	out.into_iter().map(Into::into).collect()
}

fn touch_is_input(kind: u32) -> bool {
	sdl::is_touch(kind)
}
unsafe fn touch_handle(event: usize, now: u64) -> Vec<ffi::TouchMouse> {
	// SAFETY: the C++ adapter supplied a live SDL_Event for this call.
	events::touch_handle(&unsafe { sdl::Event::copy_from(event) }, now)
}
fn touch_tick(now: u64) -> Vec<ffi::TouchMouse> {
	events::touch_tick(now)
}
fn touch_cancel() -> Vec<ffi::TouchMouse> {
	events::touch_cancel()
}
fn touch_deadline() -> u64 {
	events::touch_deadline().unwrap_or(u64::MAX)
}

fn round_take(token: u32, invocation: u64) -> ffi::NativeSeen {
	let r = rounds::take(token, invocation);
	ffi::NativeSeen {
		same_loop: r.same_loop,
		readings: r.readings,
		first: r.first,
		last: r.last,
		untimed: r.untimed,
		game_code_ran: r.game_code_ran,
	}
}

impl From<ffi::NativeSeen> for round_logic::Seen {
	fn from(round: ffi::NativeSeen) -> Self {
		Self {
			same_loop: round.same_loop,
			readings: round.readings,
			first: round.first,
			last: round.last,
			untimed: round.untimed,
			game_code_ran: round.game_code_ran,
		}
	}
}

fn would_sleep(round: ffi::NativeSeen, has_until: bool, until: u32, now: u32, pending: bool) -> bool {
	round_logic::would_sleep(round.into(), has_until.then_some(until), now, pending)
}

fn dropped(round: ffi::NativeSeen, until: u32) -> bool {
	round_logic::dropped(round.into(), until)
}

impl From<Option<Vec<u8>>> for ffi::DialogAnswer {
	fn from(answer: Option<Vec<u8>>) -> Self {
		Self {
			chosen: answer.is_some(),
			path: answer.unwrap_or_default(),
		}
	}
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

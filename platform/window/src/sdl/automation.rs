//! SDL events from the scripted device go through the normal event pump.
use sdl3_sys::{
	events::*,
	keyboard::{SDL_GetKeyFromName, SDL_KeyboardID},
	keycode::*,
	mouse::*,
	touch::{SDL_FingerID, SDL_TouchID},
	video::SDL_WindowID,
};

use std::cell::Cell;
use std::sync::OnceLock;

use crate::events::SCRIPT_DEVICE;
use crate::game::Game;
use crate::{display, events};

pub use crate::dialog::answer as answer_dialog;
pub use crate::display::{
	read_output as read_screen, ready as display_ready, request_fit as resize,
	save_presented as presented_shot, screen_digest,
};
pub use crate::events::shown_cursor as cursor;
pub use crate::window::request_close as close_window;

// The test driver's part in the event pump, which it registers when it
// starts: the window cannot depend on the driver, which drives it.
pub struct Hooks {
	// Runs due steps, with the game whose state they may read; blocks for the
	// controller's next step in deterministic mode.
	pub tick: fn(&mut dyn Game),
	// When the running or next step may be done, u64::MAX if none.
	pub next_due_us: fn() -> u64,
	// The game looked for input and found none: it blocks (WaitMessage)
	// until wait_end, or polled (PeekMessage) and goes on.
	pub wait_begin: fn(),
	pub wait_end: fn(),
	pub polled: fn(),
	// The main thread spent this many microseconds in a modelled cost (the
	// window's blits), which is not work: it does not count towards the gaps
	// between looks for input.
	pub charged: fn(u64),
}

static HOOKS: OnceLock<Hooks> = OnceLock::new();

pub fn set_hooks(hooks: Hooks) {
	let _ = HOOKS.set(hooks);
}

pub(crate) fn hooks() -> Option<&'static Hooks> {
	HOOKS.get()
}

thread_local! {
	pub(crate) static FRAME_OBSERVER: Cell<Option<fn()>> = const { Cell::new(None) };
}

/// Observe presentation attempts on the game thread, including those
/// between two polls of the scripted device.
pub fn observe_frames(observer: Option<fn()>) {
	FRAME_OBSERVER.set(observer);
}

pub fn focus(gained: bool) {
	events::focus(gained, false);
}

pub fn key_from_name(name: &str) -> Option<(u32, u16)> {
	let key = match name {
		"shift" => SDLK_LSHIFT,
		"ctrl" => SDLK_LCTRL,
		"alt" => SDLK_LALT,
		_ => {
			let name = super::c_string(name);
			// SDL reads the NUL-terminated name during this call.
			unsafe { SDL_GetKeyFromName(name.as_ptr()) }
		}
	};
	let modifier = match key {
		SDLK_UNKNOWN => return None,
		SDLK_LSHIFT => SDL_KMOD_LSHIFT,
		SDLK_RSHIFT => SDL_KMOD_RSHIFT,
		SDLK_LCTRL => SDL_KMOD_LCTRL,
		SDLK_RCTRL => SDL_KMOD_RCTRL,
		SDLK_LALT => SDL_KMOD_LALT,
		SDLK_RALT => SDL_KMOD_RALT,
		SDLK_LGUI => SDL_KMOD_LGUI,
		SDLK_RGUI => SDL_KMOD_RGUI,
		_ => SDL_KMOD_NONE,
	};
	Some((key.0, modifier.0))
}

pub enum MouseButton {
	Left,
	Middle,
	Right,
}

pub enum TouchPhase {
	Down,
	Move,
	Up,
}

fn window_id() -> SDL_WindowID {
	SDL_WindowID(display::window().map_or(0, super::Window::id))
}

fn push(mut event: SDL_Event) {
	// SDL copies the event before returning.
	unsafe { SDL_PushEvent(&mut event) };
}

pub fn move_pointer(x: i32, y: i32) {
	let point = display::screen_to_window(x, y);
	let mut event = SDL_Event::default();
	event.motion = SDL_MouseMotionEvent {
		r#type: SDL_EVENT_MOUSE_MOTION,
		windowID: window_id(),
		which: SDL_MouseID(SCRIPT_DEVICE),
		x: point.0,
		y: point.1,
		..SDL_MouseMotionEvent::default()
	};
	push(event);
}

pub fn mouse_button(x: i32, y: i32, button: MouseButton, down: bool) {
	let point = display::screen_to_window(x, y);
	let button = match button {
		MouseButton::Left => SDL_BUTTON_LEFT,
		MouseButton::Middle => SDL_BUTTON_MIDDLE,
		MouseButton::Right => SDL_BUTTON_RIGHT,
	};
	let mut event = SDL_Event::default();
	event.button = SDL_MouseButtonEvent {
		r#type: if down {
			SDL_EVENT_MOUSE_BUTTON_DOWN
		} else {
			SDL_EVENT_MOUSE_BUTTON_UP
		},
		windowID: window_id(),
		which: SDL_MouseID(SCRIPT_DEVICE),
		button: button as u8,
		down,
		clicks: 1,
		x: point.0,
		y: point.1,
		..SDL_MouseButtonEvent::default()
	};
	push(event);
}

pub fn wheel(notches: i32) {
	let mut event = SDL_Event::default();
	event.wheel = SDL_MouseWheelEvent {
		r#type: SDL_EVENT_MOUSE_WHEEL,
		windowID: window_id(),
		which: SDL_MouseID(SCRIPT_DEVICE),
		y: notches as f32,
		..SDL_MouseWheelEvent::default()
	};
	push(event);
}

pub fn touch(phase: TouchPhase, finger: u64, x: i32, y: i32) {
	let window = display::window();
	let (point, (w, h)) = match display::phone_device() {
		Some(d) => ((x as f32 + 0.5, y as f32 + 0.5), (d.width, d.height)),
		None => (
			display::screen_to_window(x, y),
			window.and_then(super::Window::points).unwrap_or((1, 1)),
		),
	};
	let mut event = SDL_Event::default();
	event.tfinger = SDL_TouchFingerEvent {
		r#type: match phase {
			TouchPhase::Down => SDL_EVENT_FINGER_DOWN,
			TouchPhase::Move => SDL_EVENT_FINGER_MOTION,
			TouchPhase::Up => SDL_EVENT_FINGER_UP,
		},
		windowID: SDL_WindowID(window.map_or(0, super::Window::id)),
		touchID: SDL_TouchID(u64::from(SCRIPT_DEVICE)),
		fingerID: SDL_FingerID(finger),
		x: point.0 / w.max(1) as f32,
		y: point.1 / h.max(1) as f32,
		pressure: if matches!(phase, TouchPhase::Up) {
			0.0
		} else {
			1.0
		},
		..SDL_TouchFingerEvent::default()
	};
	push(event);
}

pub fn key_event(code: u32, down: bool, modifiers: u16) {
	let key = SDL_Keycode(code);
	let mut event = SDL_Event::default();
	event.key = SDL_KeyboardEvent {
		r#type: if down {
			SDL_EVENT_KEY_DOWN
		} else {
			SDL_EVENT_KEY_UP
		},
		windowID: window_id(),
		which: SDL_KeyboardID(SCRIPT_DEVICE),
		key,
		scancode: super::scancode_for_key(key),
		r#mod: SDL_Keymod(modifiers),
		down,
		..SDL_KeyboardEvent::default()
	};
	push(event);
}

pub fn window_quit_requested() -> bool {
	let mut event = SDL_Event::default();
	// Keep the quit event queued for the normal pump.
	unsafe {
		SDL_PumpEvents();
		SDL_PeepEvents(
			&mut event,
			1,
			SDL_PEEKEVENT,
			SDL_EVENT_QUIT.0,
			SDL_EVENT_QUIT.0,
		) > 0
	}
}

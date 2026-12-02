use std::cell::RefCell;
use std::collections::BTreeMap;
use std::sync::{LazyLock, Mutex};

use civ3_core::{
	clock,
	log::{Level, log},
};
use civ3_io::{cp1252, host_bytes, vfs};
use sdl3_sys::{events::*, keycode::*, mouse::*, scancode::SDL_Scancode};

use crate::bridge::ffi;
use crate::geometry::Size;
use crate::gesture::{self, Recognizer};
use crate::keys;
use crate::queue::{Event, Kind};
use crate::{display, rounds, sdl, window};

const HELD: u8 = 0x80;
const TOGGLED: u8 = 1;
pub(crate) const SCRIPT_DEVICE: u32 = 0x43495633;
const MOUSE: u8 = 1;
const TOUCH: u8 = 2;

struct Input {
	keys: [u8; 256],
	async_keys: [u8; 256],
	button_holders: [u8; 5],
	last_click: Option<(u32, u32, i32, i32)>,
	pointer: (i32, i32),
	wheel: f32,
	cursor_count: i32,
	cursor: u32,
}

static INPUT: Mutex<Input> = Mutex::new(Input {
	keys: [0; 256],
	async_keys: [0; 256],
	button_holders: [0; 5],
	last_click: None,
	pointer: (0, 0),
	wheel: 0.0,
	cursor_count: 0,
	cursor: 0,
});

#[derive(Default)]
struct Touch {
	window: Option<sdl::Window>,
	device: u32,
	gesture: Recognizer,
}

static TOUCH_STATE: LazyLock<Mutex<Touch>> = LazyLock::new(|| Mutex::new(Touch::default()));

thread_local! {
	static CURSORS: RefCell<BTreeMap<u32, Option<sdl::Cursor>>> = const { RefCell::new(BTreeMap::new()) };
}

fn is_mod(modifiers: SDL_Keymod, mask: SDL_Keymod) -> bool {
	(modifiers & mask).0 != 0
}
fn index(key: u32) -> usize {
	(key & 0xFF) as usize
}

impl Input {
	fn keyboard_modifiers(&self) -> SDL_Keymod {
		let mut modifiers = SDL_Keymod(0);
		for (key, mask, modifier) in [
			(0x10, HELD, SDL_KMOD_SHIFT),
			(0x11, HELD, SDL_KMOD_CTRL),
			(0x12, HELD, SDL_KMOD_ALT),
			(0x14, TOGGLED, SDL_KMOD_CAPS),
		] {
			if self.keys[key] & mask != 0 {
				modifiers |= modifier;
			}
		}
		modifiers
	}
}

pub fn apply_key_state(event: Event) {
	let (key, down) = match event.kind {
		Kind::KeyDown => (event.key, true),
		Kind::KeyUp => (event.key, false),
		Kind::ButtonDown | Kind::DoubleClick => (event.button, true),
		Kind::ButtonUp => (event.button, false),
		_ => return,
	};
	let mut input = INPUT.lock().unwrap();
	let state = &mut input.keys[index(key)];
	if down && *state & HELD == 0 {
		*state ^= TOGGLED;
	}
	*state = (*state & TOGGLED) | if down { HELD } else { 0 };
}

pub fn sync_lock_keys() {
	let modifiers = sdl::modifiers();
	let mut input = INPUT.lock().unwrap();
	for (key, modifier) in [
		(0x14, SDL_KMOD_CAPS),
		(0x90, SDL_KMOD_NUM),
		(0x91, SDL_KMOD_SCROLL),
	] {
		input.keys[key] = (input.keys[key] & HELD) | u8::from(is_mod(modifiers, modifier));
	}
}

fn on_key(event: SDL_KeyboardEvent) {
	let vk = keys::vk_from_sdl(event.scancode, event.key, event.r#mod);
	if vk == 0 {
		return;
	}
	let (message_key, left) = match vk {
		0xA0 | 0xA1 => (0x10, Some(0xA0)),
		0xA2 | 0xA3 => (0x11, Some(0xA2)),
		0xA4 | 0xA5 => (0x12, Some(0xA4)),
		_ => (vk, None),
	};
	let alt = is_mod(event.r#mod, SDL_KMOD_ALT) || matches!(vk, 0xA4 | 0xA5);
	{
		let mut input = INPUT.lock().unwrap();
		input.async_keys[index(vk)] = if event.down { HELD } else { 0 };
		if let Some(left) = left {
			input.async_keys[index(message_key)] =
				(input.async_keys[left] | input.async_keys[left + 1]) & HELD;
		}
	}
	window::enqueue_input(Event {
		key: message_key,
		system: (alt && !is_mod(event.r#mod, SDL_KMOD_CTRL)) || vk == 0x79,
		scancode: if event.down {
			event.scancode.0 as u32
		} else {
			0
		},
		modifiers: if event.down {
			u32::from(event.r#mod.0)
		} else {
			0
		},
		..Event::new(if event.down {
			Kind::KeyDown
		} else {
			Kind::KeyUp
		})
	});
}

fn map_screen(x: f32, y: f32) -> (i32, i32) {
	let point = display::window_to_screen(x, y).point;
	(point.x, point.y)
}

fn on_button(event: SDL_MouseButtonEvent, source: u8) {
	let (x, y) = map_screen(event.x, event.y);
	let frame = window::bounds();
	let kind;
	let button;
	{
		let mut input = INPUT.lock().unwrap();
		input.pointer = (x, y);
		button = match i32::from(event.button) {
			SDL_BUTTON_LEFT => 1,
			SDL_BUTTON_RIGHT => 2,
			SDL_BUTTON_MIDDLE => 4,
			_ => return,
		};
		let held = input.button_holders[index(button)];
		let holders = if event.down {
			held | source
		} else {
			held & !source
		};
		input.button_holders[index(button)] = holders;
		// Mouse and touch can each keep the same virtual button down.
		if (held == 0) == (holders == 0) {
			return;
		}
		input.async_keys[index(button)] = if event.down { HELD } else { 0 };
		if frame.is_none() {
			return;
		}
		kind = if event.down {
			let now = ffi::native_tick_count();
			let double = input.last_click.is_some_and(|(vk, then, old_x, old_y)| {
				vk == button
					&& now.wrapping_sub(then) <= 500
					&& x.abs_diff(old_x) <= 2
					&& y.abs_diff(old_y) <= 2
			});
			input.last_click = (!double).then_some((button, now, x, y));
			if double {
				Kind::DoubleClick
			} else {
				Kind::ButtonDown
			}
		} else {
			Kind::ButtonUp
		};
	}
	let frame = frame.unwrap();
	window::enqueue_input(Event {
		button,
		x: i32::from((x - frame.left) as i16),
		y: i32::from((y - frame.top) as i16),
		..Event::new(kind)
	});
}

fn on_motion(event: SDL_MouseMotionEvent) {
	let (x, y) = map_screen(event.x, event.y);
	INPUT.lock().unwrap().pointer = (x, y);
	if let Some(frame) = window::bounds() {
		window::enqueue_input(Event {
			x: i32::from((x - frame.left) as i16),
			y: i32::from((y - frame.top) as i16),
			..Event::new(Kind::MouseMove)
		});
	}
}

fn on_wheel(event: SDL_MouseWheelEvent) {
	let (x, y, notches) = {
		let mut input = INPUT.lock().unwrap();
		input.wheel += if event.direction == SDL_MOUSEWHEEL_FLIPPED {
			-event.y
		} else {
			event.y
		};
		let notches = input.wheel as i32;
		if notches == 0 {
			return;
		}
		input.wheel -= notches as f32;
		(input.pointer.0, input.pointer.1, notches)
	};
	window::enqueue_input(Event {
		x: i32::from(x as i16),
		y: i32::from(y as i16),
		wheel: i32::from(notches.wrapping_mul(120) as i16),
		..Event::new(Kind::Wheel)
	});
}

pub fn screen_pointer() -> (i32, i32) {
	INPUT.lock().unwrap().pointer
}

pub fn clamp_pointer(size: Size) {
	let mut input = INPUT.lock().unwrap();
	let (x, y) = input.pointer;
	input.pointer = (
		x.clamp(0, size.width as i32 - 1),
		y.clamp(0, size.height as i32 - 1),
	);
}

struct TouchActions {
	window_id: u32,
	device: u32,
	actions: Vec<gesture::Action>,
}

impl TouchActions {
	fn feed(self) {
		for action in self.actions {
			if action.kind == gesture::Kind::Feedback {
				ffi::haptic_long_press();
				continue;
			}
			let event = sdl::Event::touch_mouse(self.window_id, self.device, action);
			if event.to_overlay(SCRIPT_DEVICE) {
				continue;
			}
			if action.kind == gesture::Kind::Move {
				on_motion(event.mouse_motion());
			} else {
				on_button(event.mouse_button(), TOUCH);
			}
		}
	}

	fn export(self) -> Vec<ffi::TouchMouse> {
		self.actions
			.into_iter()
			.filter_map(|action| {
				if action.kind == gesture::Kind::Feedback {
					ffi::haptic_long_press();
					None
				} else {
					Some(ffi::TouchMouse {
						window_id: self.window_id,
						device: self.device,
						action: action.into(),
					})
				}
			})
			.collect()
	}
}

fn touch_actions(apply: impl FnOnce(&mut Touch, &mut Vec<gesture::Action>)) -> TouchActions {
	let mut touch = TOUCH_STATE.lock().unwrap();
	let mut actions = Vec::new();
	apply(&mut touch, &mut actions);
	TouchActions {
		window_id: touch.window.map_or(0, sdl::Window::id),
		device: touch.device,
		actions,
	}
}

fn touch_event(event: &sdl::Event, now: u64) -> TouchActions {
	touch_actions(|touch, out| {
		let Some(finger) = event.finger() else {
			return;
		};
		let Some(device) = sdl::TouchDevice::direct(finger.touchID) else {
			return;
		};
		touch.window = sdl::Window::from_id(finger.windowID).or(touch.window);
		touch.device = device.mouse;
		let Some((width, height)) = touch.window.and_then(sdl::Window::points) else {
			return;
		};
		let point = gesture::Point {
			x: finger.x * width as f32,
			y: finger.y * height as f32,
		};
		let id = if device.pen {
			u64::MAX
		} else {
			finger.fingerID.0
		};
		// A long press due before the event gets the first chance to fire.
		touch.gesture.tick(now, out);
		match finger.r#type {
			SDL_EVENT_FINGER_DOWN => touch.gesture.down(id, point, now, device.pen, out),
			SDL_EVENT_FINGER_MOTION => touch.gesture.motion(id, point, out),
			SDL_EVENT_FINGER_UP => touch.gesture.up(id, point, now, out),
			SDL_EVENT_FINGER_CANCELED => touch.gesture.lost(id, out),
			_ => unreachable!(),
		}
	})
}

pub fn touch_handle(event: &sdl::Event, now: u64) -> Vec<ffi::TouchMouse> {
	touch_event(event, now).export()
}
pub fn touch_tick(now: u64) -> Vec<ffi::TouchMouse> {
	touch_actions(|touch, out| touch.gesture.tick(now, out)).export()
}
pub fn touch_cancel() -> Vec<ffi::TouchMouse> {
	touch_actions(|touch, out| touch.gesture.cancel(out)).export()
}
pub fn touch_deadline() -> Option<u64> {
	TOUCH_STATE.lock().unwrap().gesture.deadline()
}

pub fn feed_touch_tick() {
	// Give queued lifts a chance to resolve their own gesture first.
	if touch_deadline().is_some() && !sdl::has_touch_events() {
		touch_actions(|touch, out| touch.gesture.tick(clock::now_us(), out)).feed();
	}
}

pub fn focus(gained: bool, host: bool) {
	if gained && host {
		sync_lock_keys();
	}
	if !window::update_focus(gained) {
		return;
	}
	if !gained {
		touch_actions(|touch, out| touch.gesture.cancel(out)).feed();
		let mut input = INPUT.lock().unwrap();
		input.async_keys.fill(0);
		input.button_holders.fill(0);
	}
	window::post_activation(gained);
}

fn save_screenshot() {
	let guest = (1..)
		.map(|n| {
			let mut guest = vfs::INSTALL.to_vec();
			guest.extend_from_slice(format!("\\Conquests\\civ3-{n:04}.png").as_bytes());
			guest
		})
		.find(|guest| !vfs::to_host(guest).unwrap().exists())
		.unwrap();
	let host = vfs::to_host_write(&guest, false).unwrap();
	if ffi::save_screenshot(&host_bytes(host.as_os_str())) {
		vfs::written(&guest);
	}
}

fn host_input(event: &sdl::Event) -> bool {
	match event.kind() {
		SDL_EVENT_KEY_DOWN | SDL_EVENT_KEY_UP => event.key().unwrap().which.0 != SCRIPT_DEVICE,
		SDL_EVENT_MOUSE_MOTION => event.mouse_motion().which.0 != SCRIPT_DEVICE,
		SDL_EVENT_MOUSE_BUTTON_DOWN | SDL_EVENT_MOUSE_BUTTON_UP => {
			event.mouse_button().which.0 != SCRIPT_DEVICE
		}
		SDL_EVENT_MOUSE_WHEEL => event.wheel().which.0 != SCRIPT_DEVICE,
		SDL_EVENT_WINDOW_FOCUS_GAINED | SDL_EVENT_WINDOW_FOCUS_LOST => true,
		_ => event
			.finger()
			.is_some_and(|finger| finger.touchID.0 != u64::from(SCRIPT_DEVICE)),
	}
}

pub fn handle(event: sdl::Event) {
	#[cfg(target_os = "ios")]
	let mut event = event;
	#[cfg(target_os = "ios")]
	if let Some(mut key) = event.key() {
		translate_keyboard(&mut key);
		event.replace_key(key);
	}
	if display::handle_event(&event)
		|| event.to_overlay(SCRIPT_DEVICE)
		|| (clock::watching() && host_input(&event))
	{
		return;
	}
	match event.kind() {
		SDL_EVENT_KEY_DOWN | SDL_EVENT_KEY_UP => {
			let key = event.key().unwrap();
			if key.key == SDLK_F12 {
				if key.down && !key.repeat {
					save_screenshot();
				}
			} else {
				on_key(key);
			}
		}
		SDL_EVENT_MOUSE_MOTION => on_motion(event.mouse_motion()),
		SDL_EVENT_MOUSE_BUTTON_DOWN | SDL_EVENT_MOUSE_BUTTON_UP => {
			on_button(event.mouse_button(), MOUSE)
		}
		SDL_EVENT_MOUSE_WHEEL => on_wheel(event.wheel()),
		SDL_EVENT_WINDOW_FOCUS_GAINED => focus(true, true),
		SDL_EVENT_WINDOW_FOCUS_LOST => focus(false, true),
		SDL_EVENT_WINDOW_RESIZED
		| SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED
		| SDL_EVENT_WINDOW_EXPOSED => display::present(true),
		SDL_EVENT_QUIT | SDL_EVENT_WINDOW_CLOSE_REQUESTED => {
			if clock::watching() {
				ffi::exit_from_window();
			}
			window::request_close();
		}
		SDL_EVENT_FINGER_DOWN
		| SDL_EVENT_FINGER_MOTION
		| SDL_EVENT_FINGER_UP
		| SDL_EVENT_FINGER_CANCELED => {
			let now = clock::now_us();
			let time = if clock::deterministic() || event.timestamp() == 0 {
				now
			} else {
				now.saturating_sub(sdl::event_age_us(event.timestamp()))
			};
			touch_event(&event, time).feed();
		}
		_ => {}
	}
}

pub fn pump() {
	if !display::ready() {
		return;
	}
	ffi::run_due_timers();
	ffi::dispatch_network();
	ffi::advance_audio();
	ffi::autotest_tick();
	while let Some(event) = sdl::poll_event() {
		handle(event);
	}
	feed_touch_tick();
}

pub fn translate(event: Event) {
	if event.kind != Kind::KeyDown {
		return;
	}
	let (scancode, modifiers) = if event.scancode == 0 {
		(
			keys::scancode_for_vk(event.key, sdl::scancode_for_key),
			INPUT.lock().unwrap().keyboard_modifiers(),
		)
	} else {
		(
			SDL_Scancode(event.scancode as i32),
			SDL_Keymod(event.modifiers as u16),
		)
	};
	let character = keys::character_for(event.key, modifiers, |modifiers| {
		sdl::key_for_scancode(scancode, modifiers)
	});
	if character != 0 {
		window::post_character(Event {
			character,
			..Event::new(if event.system {
				Kind::SystemCharacter
			} else {
				Kind::Character
			})
		});
	}
}

pub fn async_key(key: u32) -> bool {
	pump();
	INPUT.lock().unwrap().async_keys[index(key)] & HELD != 0
}

pub fn previous_key(key: u32) -> bool {
	INPUT.lock().unwrap().keys[index(key)] & HELD != 0
}
pub fn toggled_key(key: u32) -> bool {
	INPUT.lock().unwrap().keys[index(key)] & TOGGLED != 0
}

fn update_cursor() {
	if !display::ready() {
		return;
	}
	let cursor = shown_cursor();
	if cursor != 0 {
		let kind = match cursor {
			32513 => SDL_SYSTEM_CURSOR_TEXT,
			32514 => SDL_SYSTEM_CURSOR_WAIT,
			32515 => SDL_SYSTEM_CURSOR_CROSSHAIR,
			32642 => SDL_SYSTEM_CURSOR_NWSE_RESIZE,
			32643 => SDL_SYSTEM_CURSOR_NESW_RESIZE,
			32644 => SDL_SYSTEM_CURSOR_EW_RESIZE,
			32645 => SDL_SYSTEM_CURSOR_NS_RESIZE,
			32648 => SDL_SYSTEM_CURSOR_NOT_ALLOWED,
			32649 => SDL_SYSTEM_CURSOR_POINTER,
			32650 => SDL_SYSTEM_CURSOR_PROGRESS,
			_ => SDL_SYSTEM_CURSOR_DEFAULT,
		};
		CURSORS.with_borrow_mut(|cache| {
			if let Some(cursor) = cache
				.entry(cursor)
				.or_insert_with(|| sdl::Cursor::new(kind))
			{
				cursor.select();
			}
		});
	}
	display::set_cursor_visible(cursor != 0);
}

pub fn cursor() -> u32 {
	INPUT.lock().unwrap().cursor
}

pub fn shown_cursor() -> u32 {
	let input = INPUT.lock().unwrap();
	if input.cursor_count >= 0 {
		input.cursor
	} else {
		0
	}
}

pub fn set_cursor(cursor: u32) -> u32 {
	rounds::effect(c"input::set_cursor");
	let previous = std::mem::replace(&mut INPUT.lock().unwrap().cursor, cursor);
	update_cursor();
	previous
}

pub fn show_cursor(visible: bool) -> i32 {
	rounds::effect(c"input::show_cursor");
	let count = {
		let mut input = INPUT.lock().unwrap();
		input.cursor_count += if visible { 1 } else { -1 };
		input.cursor_count
	};
	update_cursor();
	count
}

pub fn confine_cursor(confined: bool) -> bool {
	rounds::effect(c"input::confine_cursor");
	display::set_cursor_clip(confined);
	true
}

#[cfg(not(target_os = "ios"))]
pub fn translate_keyboard(_: &mut SDL_KeyboardEvent) {}

#[cfg(target_os = "ios")]
pub fn translate_keyboard(event: &mut SDL_KeyboardEvent) {
	use sdl3_sys::scancode::*;
	thread_local! { static HELD: std::cell::RefCell<[bool; 12]> = const { std::cell::RefCell::new([false; 12]) }; }
	let scancode = event.scancode.0;
	let index = if (SDL_SCANCODE_1.0..=SDL_SCANCODE_0.0).contains(&scancode) {
		(scancode - SDL_SCANCODE_1.0) as usize
	} else if event.scancode == SDL_SCANCODE_MINUS {
		10
	} else if event.scancode == SDL_SCANCODE_EQUALS {
		11
	} else {
		return;
	};
	let translated = HELD.with_borrow_mut(|held| {
		if event.down && is_mod(event.r#mod, SDL_KMOD_GUI) {
			held[index] = true;
			true
		} else if !event.down {
			std::mem::take(&mut held[index])
		} else {
			false
		}
	});
	if translated {
		event.scancode = SDL_Scancode(SDL_SCANCODE_F1.0 + index as i32);
		event.key = SDL_Keycode(SDLK_F1.0 + index as u32);
		// iOS reports HID usages, the same values as SDL's scancodes.
		event.raw = event.scancode.0 as u16;
		event.r#mod &= !SDL_KMOD_GUI;
	}
}

pub fn clipboard_set(text: &[u8]) -> bool {
	rounds::effect(c"clipboard::set");
	if sdl::clipboard_set(&cp1252::to_utf8(text)) {
		return true;
	}
	log(
		Level::Warn,
		format_args!("SetClipboardData: {}", sdl::error()),
	);
	false
}

pub fn clipboard_read() -> Option<Vec<u8>> {
	sdl::clipboard_read().map(|text| cp1252::from_utf8(&text))
}

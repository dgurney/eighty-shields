// SDL objects are reached through this module. Presenters and cursors stay
// on the video thread. SDL owns the single top-level window until exit.
pub mod automation;
mod dialog;
mod gpu;
mod renderer;
pub mod start;
mod video;

pub use dialog::{choose_file, message_box, warn};
pub use gpu::Gpu;
pub use renderer::Renderer;
pub use video::{Desktop, Window, is_main_thread};

use std::ffi::{CStr, CString};
use std::ptr;
use std::sync::Once;

use civ3_core::process;
use sdl3_sys::{
	clipboard::*,
	error::SDL_GetError,
	events::*,
	hints::{SDL_HINT_DEFAULT, SDL_HINT_VIDEO_DRIVER, SDL_SetHintWithPriority},
	keyboard::{SDL_GetKeyFromScancode, SDL_GetModState, SDL_GetScancodeFromKey},
	keycode::*,
	mouse::*,
	pen::*,
	scancode::*,
	stdinc::SDL_free,
	timer::SDL_GetTicksNS,
	touch::*,
	video::{SDL_GetCurrentVideoDriver, SDL_WindowID},
};

use crate::gesture;

pub fn c_string(text: &str) -> CString {
	let text = text.split('\0').next().unwrap();
	CString::new(text).unwrap()
}

// The returned SDL string stays valid until the next call that changes it.
fn string(text: *const std::ffi::c_char) -> String {
	if text.is_null() {
		String::new()
	} else {
		// SAFETY: callers supply an SDL-owned, NUL-terminated string.
		unsafe { CStr::from_ptr(text) }
			.to_string_lossy()
			.into_owned()
	}
}

// SDL's offscreen video outside the game's executable (process::interactive),
// before SDL starts its video or shows a message box. The hint's priority is
// below the environment's, whose SDL_VIDEO_DRIVER still decides.
fn default_video_driver() {
	static ONCE: Once = Once::new();
	ONCE.call_once(|| {
		if !process::interactive() {
			// SAFETY: SDL copies the NUL-terminated strings.
			unsafe {
				SDL_SetHintWithPriority(
					SDL_HINT_VIDEO_DRIVER,
					c"offscreen".as_ptr(),
					SDL_HINT_DEFAULT,
				)
			};
		}
	});
}

// Whether SDL's video driver shows nothing anyone can see (offscreen, dummy,
// or none started), so a file dialog or a presented frame has nowhere to go.
pub fn unseen_video() -> bool {
	// SAFETY: SDL owns the current video driver's name.
	let driver = unsafe { SDL_GetCurrentVideoDriver() };
	driver.is_null()
		|| matches!(
			unsafe { CStr::from_ptr(driver) }.to_bytes(),
			b"offscreen" | b"dummy"
		)
}

pub fn error() -> String {
	// SAFETY: SDL_GetError returns the calling thread's error string.
	string(SDL_GetError())
}

pub struct Event(SDL_Event);

impl Event {
	pub fn kind(&self) -> SDL_EventType {
		// SAFETY: the discriminant and common fields are shared by all SDL events.
		SDL_EventType(unsafe { self.0.r#type })
	}

	pub fn timestamp(&self) -> u64 {
		unsafe { self.0.common.timestamp }
	}

	pub fn key(&self) -> Option<SDL_KeyboardEvent> {
		matches!(self.kind(), SDL_EVENT_KEY_DOWN | SDL_EVENT_KEY_UP).then(|| unsafe { self.0.key })
	}

	#[cfg(target_os = "ios")]
	pub fn replace_key(&mut self, key: SDL_KeyboardEvent) {
		self.0.key = key;
	}

	pub fn mouse_motion(&self) -> SDL_MouseMotionEvent {
		assert_eq!(self.kind().0, SDL_EVENT_MOUSE_MOTION.0);
		unsafe { self.0.motion }
	}

	pub fn mouse_button(&self) -> SDL_MouseButtonEvent {
		assert!(matches!(
			self.kind(),
			SDL_EVENT_MOUSE_BUTTON_DOWN | SDL_EVENT_MOUSE_BUTTON_UP
		));
		unsafe { self.0.button }
	}

	pub fn wheel(&self) -> SDL_MouseWheelEvent {
		assert_eq!(self.kind().0, SDL_EVENT_MOUSE_WHEEL.0);
		unsafe { self.0.wheel }
	}

	pub fn finger(&self) -> Option<SDL_TouchFingerEvent> {
		if !is_touch(self.kind().0) {
			return None;
		}
		// SAFETY: Only touch events carry the finger member of the union.
		Some(unsafe { self.0.tfinger })
	}

	pub fn resized(&self) -> (i32, i32) {
		assert_eq!(self.kind().0, SDL_EVENT_WINDOW_RESIZED.0);
		let event = unsafe { self.0.window };
		(event.data1, event.data2)
	}

	#[cfg(feature = "debug-overlay")]
	pub fn to_overlay(&self, script_device: u32) -> bool {
		// SDL events are processed before their payload expires. The synthetic
		// touch-mouse events have no pointer members.
		unsafe {
			civ3_overlay::handle_event(&self.0, script_device, civ3_core::clock::deterministic())
		}
	}

	#[cfg(not(feature = "debug-overlay"))]
	pub fn to_overlay(&self, _: u32) -> bool {
		false
	}

	pub fn touch_mouse(window_id: u32, device: u32, action: gesture::Action) -> Self {
		let mut event = SDL_Event::default();
		let window_id = SDL_WindowID(window_id);
		let which = SDL_MouseID(device);
		let gesture::Point { x, y } = action.point;
		if action.kind == gesture::Kind::Move {
			event.motion = SDL_MouseMotionEvent {
				r#type: SDL_EVENT_MOUSE_MOTION,
				windowID: window_id,
				which,
				x,
				y,
				..SDL_MouseMotionEvent::default()
			};
		} else {
			let down = action.kind == gesture::Kind::Down;
			let button = if action.button == gesture::Button::Right {
				SDL_BUTTON_RIGHT
			} else {
				SDL_BUTTON_LEFT
			};
			event.button = SDL_MouseButtonEvent {
				r#type: if down {
					SDL_EVENT_MOUSE_BUTTON_DOWN
				} else {
					SDL_EVENT_MOUSE_BUTTON_UP
				},
				windowID: window_id,
				which,
				button: button as u8,
				down,
				clicks: 1,
				x,
				y,
				..SDL_MouseButtonEvent::default()
			};
		}
		Self(event)
	}
}

// SDL cannot block the browser's event loop waiting for its own callbacks.
// Recheck at least once per frame, even during a long idle wait.
#[cfg(target_os = "emscripten")]
pub fn wait_event(ms: i32) -> Option<Event> {
	poll_event().or_else(|| {
		use civ3_core::{clock, timer};
		let due = timer::next_due_us()
			.saturating_sub(clock::now_us())
			.div_ceil(1000);
		clock::sleep(std::time::Duration::from_millis(due.min(ms as u64).min(16)));
		timer::run_due();
		poll_event()
	})
}

#[cfg(not(target_os = "emscripten"))]
pub fn wait_event(ms: i32) -> Option<Event> {
	let mut event = SDL_Event::default();
	// SAFETY: SDL writes one event into the initialized output on success.
	unsafe { SDL_WaitEventTimeout(&mut event, ms) }.then_some(Event(event))
}

pub fn poll_event() -> Option<Event> {
	let mut event = SDL_Event::default();
	unsafe { SDL_PollEvent(&mut event) }.then_some(Event(event))
}

pub fn wake() {
	let mut event = SDL_Event::default();
	event.r#type = SDL_EVENT_USER.0;
	// SAFETY: SDL copies this event and allows the call from any thread.
	unsafe { SDL_PushEvent(&mut event) };
}

pub fn is_touch(kind: u32) -> bool {
	matches!(
		SDL_EventType(kind),
		SDL_EVENT_FINGER_DOWN
			| SDL_EVENT_FINGER_MOTION
			| SDL_EVENT_FINGER_UP
			| SDL_EVENT_FINGER_CANCELED
	)
}

pub fn has_mouse() -> bool {
	// SAFETY: the settings dialog runs on SDL's main thread.
	unsafe { SDL_HasMouse() }
}

pub fn has_touch_events() -> bool {
	unsafe { SDL_HasEvents(SDL_EVENT_FINGER_DOWN.0, SDL_EVENT_FINGER_CANCELED.0) }
}

pub fn event_age_us(timestamp: u64) -> u64 {
	unsafe { SDL_GetTicksNS() }.saturating_sub(timestamp) / 1000
}

pub struct TouchDevice {
	pub mouse: u32,
	pub pen: bool,
}

impl TouchDevice {
	pub fn direct(id: SDL_TouchID) -> Option<Self> {
		if id == SDL_MOUSE_TOUCHID {
			return None;
		}
		let kind = unsafe { SDL_GetTouchDeviceType(id) };
		match kind {
			SDL_TOUCH_DEVICE_DIRECT | SDL_TOUCH_DEVICE_INVALID => Some(Self {
				mouse: if kind == SDL_TOUCH_DEVICE_INVALID {
					id.0 as u32
				} else {
					SDL_TOUCH_MOUSEID.0
				},
				pen: id == SDL_PEN_TOUCHID,
			}),
			_ => None,
		}
	}
}

pub fn scancode_for_key(key: SDL_Keycode) -> SDL_Scancode {
	unsafe { SDL_GetScancodeFromKey(key, ptr::null_mut()) }
}

pub fn key_for_scancode(scancode: SDL_Scancode, modifiers: SDL_Keymod) -> SDL_Keycode {
	unsafe { SDL_GetKeyFromScancode(scancode, modifiers, false) }
}

pub fn modifiers() -> SDL_Keymod {
	unsafe { SDL_GetModState() }
}

pub struct Cursor(ptr::NonNull<SDL_Cursor>);

impl Cursor {
	pub fn color(pixels: &mut [u32; 32 * 32], size: (i32, i32), hot: (i32, i32)) -> Option<Self> {
		use sdl3_sys::{pixels::SDL_PIXELFORMAT_ARGB8888, surface::*};
		let (w, h) = size;
		let scale = |p, extent| ((2 * p + 1) * extent) / 64;
		// SAFETY: the source borrows 32 tightly packed rows until both surfaces
		// drop. SDL copies the image into the cursor before returning.
		unsafe {
			let source = Surface::new(SDL_CreateSurfaceFrom(
				32,
				32,
				SDL_PIXELFORMAT_ARGB8888,
				pixels.as_mut_ptr().cast(),
				32 * 4,
			))?;
			let image = if size == (32, 32) {
				source
			} else {
				Surface::new(SDL_ScaleSurface(
					source.0.as_ptr(),
					w,
					h,
					SDL_SCALEMODE_NEAREST,
				))?
			};
			ptr::NonNull::new(SDL_CreateColorCursor(
				image.0.as_ptr(),
				scale(hot.0, w),
				scale(hot.1, h),
			))
			.map(Self)
		}
	}

	pub fn new(kind: SDL_SystemCursor) -> Option<Self> {
		ptr::NonNull::new(unsafe { SDL_CreateSystemCursor(kind) }).map(Self)
	}

	pub fn select(&self) -> bool {
		unsafe { SDL_SetCursor(self.0.as_ptr()) }
	}
}

impl Drop for Cursor {
	fn drop(&mut self) {
		unsafe { SDL_DestroyCursor(self.0.as_ptr()) };
	}
}

pub fn cursor_visible(visible: bool) -> bool {
	unsafe {
		if visible {
			SDL_ShowCursor()
		} else {
			SDL_HideCursor()
		}
	}
}

pub fn clipboard_set(text: &str) -> bool {
	let text = c_string(text);
	unsafe { SDL_SetClipboardText(text.as_ptr()) }
}

pub fn clipboard_read() -> Option<Vec<u8>> {
	// SAFETY: SDL owns the clipboard and returns a new string for us to free.
	unsafe {
		if !SDL_HasClipboardText() {
			return None;
		}
		let text = SDL_GetClipboardText();
		let text = ptr::NonNull::new(text)?;
		let bytes = CStr::from_ptr(text.as_ptr()).to_bytes().to_vec();
		SDL_free(text.as_ptr().cast());
		Some(bytes)
	}
}

struct Surface(ptr::NonNull<sdl3_sys::surface::SDL_Surface>);

impl Surface {
	fn new(raw: *mut sdl3_sys::surface::SDL_Surface) -> Option<Self> {
		ptr::NonNull::new(raw).map(Self)
	}

	fn rgb(&self) -> Option<Vec<u8>> {
		use sdl3_sys::{pixels::SDL_PIXELFORMAT_RGB24, surface::*};
		// SAFETY: conversion owns a new RGB24 surface, locked while we copy it.
		unsafe {
			let surface = Self::new(SDL_ConvertSurface(self.0.as_ptr(), SDL_PIXELFORMAT_RGB24))?;
			let address = surface.0.as_ptr();
			if !SDL_LockSurface(address) {
				return None;
			}
			let info = &*address;
			let width = info.w as usize * 3;
			let pitch = info.pitch as usize;
			let base = info.pixels.cast::<u8>();
			let height = info.h as usize;
			let mut pixels = Vec::with_capacity(width * height);
			for y in 0..height {
				// The bytes between rows belong to SDL's surface padding.
				pixels.extend_from_slice(std::slice::from_raw_parts(base.add(y * pitch), width));
			}
			SDL_UnlockSurface(address);
			Some(pixels)
		}
	}
}

impl Drop for Surface {
	fn drop(&mut self) {
		unsafe { sdl3_sys::surface::SDL_DestroySurface(self.0.as_ptr()) };
	}
}

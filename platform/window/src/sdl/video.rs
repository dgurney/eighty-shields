use std::ffi::CStr;
use std::ptr;

use sdl3_sys::{hints::*, init::SDL_IsMainThread, properties::*, rect::SDL_Rect, video::*};

use civ3_io::config::Config;

use super::{c_string, default_video_driver, error};

// SDL retains the top-level window until process exit. Window methods obey
// SDL's video-thread restrictions.
#[derive(Clone, Copy)]
pub struct Window(usize);

impl Window {
	pub(super) fn raw(self) -> *mut SDL_Window {
		self.0 as *mut SDL_Window
	}

	pub fn create(
		config: &Config,
		width: i32,
		height: i32,
		fullscreen: bool,
	) -> Result<Self, String> {
		let mut flags = SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE;
		if cfg!(target_os = "emscripten") {
			flags |= SDL_WINDOW_FILL_DOCUMENT;
		}
		if config.high_dpi {
			flags |= SDL_WINDOW_HIGH_PIXEL_DENSITY;
		}
		if fullscreen {
			flags |= SDL_WINDOW_FULLSCREEN;
		}
		if cfg!(target_os = "ios") {
			// A second swipe for the home indicator leaves the first to the game.
			hint(SDL_HINT_ORIENTATIONS, c"LandscapeLeft LandscapeRight");
			hint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, c"2");
		}
		let properties = Properties::new();
		properties.string(
			SDL_PROP_WINDOW_CREATE_TITLE_STRING,
			&c_string(civ3_core::version::APP_NAME),
		);
		properties.number(SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, i64::from(width));
		properties.number(SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, i64::from(height));
		properties.number(SDL_PROP_WINDOW_CREATE_FLAGS_NUMBER, flags.0 as i64);
		// On macOS an implicit OpenGL context would need EGL even offscreen.
		properties.boolean(
			SDL_PROP_WINDOW_CREATE_EXTERNAL_GRAPHICS_CONTEXT_BOOLEAN,
			!cfg!(target_os = "emscripten"),
		);
		// SDL starts its video for a window when nothing has, as a test that
		// makes the game's window without the game's start does.
		default_video_driver();
		let window = unsafe { SDL_CreateWindowWithProperties(properties.0) };
		Self::from_raw(window).ok_or_else(error)
	}

	pub(super) fn from_raw(window: *mut SDL_Window) -> Option<Self> {
		(!window.is_null()).then_some(Self(window as usize))
	}

	pub fn from_id(id: SDL_WindowID) -> Option<Self> {
		Self::from_raw(unsafe { SDL_GetWindowFromID(id) })
	}

	pub fn id(self) -> u32 {
		unsafe { SDL_GetWindowID(self.raw()) }.0
	}

	pub fn points(self) -> Option<(i32, i32)> {
		let (mut w, mut h) = (0, 0);
		unsafe { SDL_GetWindowSize(self.raw(), &mut w, &mut h) }.then_some((w, h))
	}

	pub fn pixels(self) -> (i32, i32) {
		let (mut w, mut h) = (0, 0);
		unsafe { SDL_GetWindowSizeInPixels(self.raw(), &mut w, &mut h) };
		(w, h)
	}

	// The window's part, in points, clear of the host's rounded corners,
	// notches, and home indicator.
	pub fn safe_area(self) -> Option<(i32, i32, i32, i32)> {
		let mut area = SDL_Rect::default();
		unsafe { SDL_GetWindowSafeArea(self.raw(), &mut area) }
			.then_some((area.x, area.y, area.w, area.h))
	}

	pub fn set_size(self, width: i32, height: i32) {
		unsafe { SDL_SetWindowSize(self.raw(), width, height) };
	}

	pub fn scale(self) -> f32 {
		unsafe { SDL_GetWindowDisplayScale(self.raw()) }
	}
	pub fn density(self) -> f32 {
		unsafe { SDL_GetWindowPixelDensity(self.raw()) }
	}

	pub fn refresh_rate(self) -> f64 {
		// SAFETY: SDL retains the display mode for this query.
		unsafe {
			let Some(mode) =
				SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(self.raw())).as_ref()
			else {
				return 60.0;
			};
			if mode.refresh_rate_numerator > 0 && mode.refresh_rate_denominator > 0 {
				f64::from(mode.refresh_rate_numerator) / f64::from(mode.refresh_rate_denominator)
			} else if mode.refresh_rate > 0.0 {
				f64::from(mode.refresh_rate)
			} else {
				60.0
			}
		}
	}

	pub fn hidden(self) -> bool {
		let flags = unsafe { SDL_GetWindowFlags(self.raw()) };
		(flags & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED)).0 != 0
	}

	pub fn normal_size(self) -> bool {
		let flags = unsafe { SDL_GetWindowFlags(self.raw()) };
		(flags & (SDL_WINDOW_FULLSCREEN | SDL_WINDOW_MAXIMIZED | SDL_WINDOW_MINIMIZED)).0 == 0
	}

	pub fn fullscreen(self, on: bool) -> Result<(), String> {
		// SDL uses the desktop mode for borderless fullscreen.
		unsafe {
			SDL_SetWindowFullscreenMode(self.raw(), ptr::null());
			SDL_SetWindowFullscreen(self.raw(), on)
		}
		.then_some(())
		.ok_or_else(error)
	}

	pub fn grab_mouse(self, on: bool) {
		unsafe { SDL_SetWindowMouseGrab(self.raw(), on) };
	}

	pub fn set_title(self, title: &str) {
		let title = c_string(title);
		unsafe { SDL_SetWindowTitle(self.raw(), title.as_ptr()) };
	}

	pub fn show(self) {
		unsafe { SDL_ShowWindow(self.raw()) };
	}
}

pub struct Desktop {
	pub width: i32,
	pub height: i32,
	pub density: f32,
}

impl Desktop {
	pub fn primary() -> Self {
		// SAFETY: SDL retains the display mode for this query.
		unsafe {
			if let Some(mode) = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay()).as_ref() {
				Self {
					width: mode.w,
					height: mode.h,
					density: if mode.pixel_density > 0.0 {
						mode.pixel_density
					} else {
						1.0
					},
				}
			} else {
				Self {
					width: 1920,
					height: 1080,
					density: 1.0,
				}
			}
		}
	}
}

pub fn is_main_thread() -> bool {
	unsafe { SDL_IsMainThread() }
}

pub(super) fn hint(name: *const std::ffi::c_char, value: &CStr) {
	unsafe { SDL_SetHint(name, value.as_ptr()) };
}

pub(super) struct Properties(pub SDL_PropertiesID);

impl Properties {
	pub fn new() -> Self {
		Self(unsafe { SDL_CreateProperties() })
	}
	pub fn boolean(&self, name: *const std::ffi::c_char, value: bool) {
		unsafe { SDL_SetBooleanProperty(self.0, name, value) };
	}
	pub fn number(&self, name: *const std::ffi::c_char, value: i64) {
		unsafe { SDL_SetNumberProperty(self.0, name, value) };
	}
	pub fn string(&self, name: *const std::ffi::c_char, value: &CStr) {
		unsafe { SDL_SetStringProperty(self.0, name, value.as_ptr()) };
	}
}

impl Drop for Properties {
	fn drop(&mut self) {
		unsafe { SDL_DestroyProperties(self.0) };
	}
}

pub(super) fn rect(area: crate::geometry::Rect) -> sdl3_sys::rect::SDL_Rect {
	sdl3_sys::rect::SDL_Rect {
		x: area.left,
		y: area.top,
		w: area.width(),
		h: area.height(),
		..Default::default()
	}
}

use std::cell::RefCell;
use std::fs::File;
use std::io::BufWriter;
use std::time::{Duration, Instant};

use civ3_core::{
	clock,
	log::{Level, fatal, log},
};
use parking_lot::ReentrantMutex;
use sdl3_sys::{events::*, keycode::*};

use crate::bridge::ffi::{self, NativeConfig, NativeMode, WindowPoint};
use crate::geometry::{Layout, Mapping, Rect, Size, requested_size};
use crate::presenter::{Frame, PresentResult, Presenter, Stats};
use crate::sdl::{self, Desktop, Event, Window};
use crate::window;

#[derive(Default)]
struct Display {
	window: Option<Window>,
	presenting: bool,
	ready: bool,
	shown: bool,
	fullscreen: bool,
	clip: bool,
	alt_enter: bool,
	hidden: bool,
	windowed: (i32, i32),
	desktop: NativeMode,
	mode: NativeMode,
	modes: Vec<NativeMode>,
	pixels: Vec<u32>,
	damage: Option<Rect>,
	redraw: bool,
	last_present: Option<Instant>,
	min_interval: Duration,
	fit_wanted: bool,
	fit_request: Option<Size>,
}

// An overlay draw may query display geometry while reading the framebuffer
// for presentation. Only the window thread owns and can use the presenter.
static DISPLAY: std::sync::LazyLock<ReentrantMutex<RefCell<Display>>> =
	std::sync::LazyLock::new(|| ReentrantMutex::new(RefCell::new(Display::default())));

thread_local! {
	static PRESENTER: RefCell<Option<Presenter>> = const { RefCell::new(None) };
	static STATS: RefCell<Stats> = RefCell::default();
}

impl Display {
	fn size(&self) -> Size {
		Size {
			width: self.mode.width,
			height: self.mode.height,
		}
	}

	fn layout(&self, config: NativeConfig) -> Layout {
		Layout {
			screen: self.size(),
			keep_aspect: config.keep_aspect,
			integer_scale: config.integer_scale,
		}
	}

	fn mapping(&self) -> Mapping {
		let points = self.window.and_then(Window::points).unwrap_or_default();
		let pixels = self.window.map_or((0, 0), Window::pixels);
		Mapping::new(self.layout(ffi::native_config()), points, pixels)
	}

	fn frame(&self) -> Frame<'_> {
		Frame {
			layout: self.layout(ffi::native_config()),
			pixels: &self.pixels,
			damage: self.damage,
		}
	}

	fn resize_screen(&mut self) {
		let size = self.size();
		ffi::forget_waiting_rows();
		self.pixels
			.resize(size.width as usize * size.height as usize, 0);
		self.pixels.fill(0);
		PRESENTER.with_borrow_mut(|presenter| {
			if let Some(presenter) = presenter {
				presenter.resize(size);
			}
		});
		self.damage = Some(size.rect());
	}

	fn add_mode(&mut self, size: Size) {
		for bpp in [16, 32] {
			if !self
				.modes
				.iter()
				.any(|mode| (mode.width, mode.height, mode.bpp) == (size.width, size.height, bpp))
			{
				self.modes.push(NativeMode {
					width: size.width,
					height: size.height,
					bpp,
					hz: 60,
				});
			}
		}
	}

	fn update_pacing(&mut self) {
		let interval = if self.presenting {
			Duration::from_nanos((1e9 / self.window.unwrap().refresh_rate()).round() as u64)
		} else {
			Duration::ZERO
		};
		if interval != self.min_interval {
			if interval.is_zero() {
				log(Level::Info, format_args!("presentation not paced"));
			} else {
				log(
					Level::Info,
					format_args!(
						"presentation paced to {:.2} Hz",
						1.0 / interval.as_secs_f64()
					),
				);
			}
		}
		self.min_interval = interval;
	}

	fn fit_window(&self, config: NativeConfig) -> Size {
		let window = self.window.unwrap();
		let (width, height) = window.pixels();
		fit(width, height, window_scale(window, config), config, false)
	}

	fn note_window_size(&mut self) {
		let config = ffi::native_config();
		if clock::deterministic()
			|| ffi::game_chooses_display()
			|| (config.game_width > 0 && config.game_height > 0)
			|| !self.ready
			|| (self.mode.width, self.mode.height) != (self.desktop.width, self.desktop.height)
		{
			return;
		}
		let size = self.fit_window(config);
		if (size.width, size.height) != (self.desktop.width, self.desktop.height) {
			self.fit_wanted = true;
			window::post_display_change();
		}
	}
}

fn window_scale(window: Window, config: NativeConfig) -> f32 {
	if config.scale > 0.0 {
		config.scale as f32
	} else {
		window.scale().max(1.0)
	}
}

fn fit(width: i32, height: i32, scale: f32, config: NativeConfig, warn: bool) -> Size {
	let raw = requested_size(
		width,
		height,
		scale,
		(config.game_width, config.game_height),
	);
	let size = Size::fit(raw.width, raw.height);
	if warn {
		if (config.game_width > 0 && raw.width < 1024)
			|| (config.game_height > 0 && raw.height < 768)
		{
			log(
				Level::Warn,
				format_args!(
					"GameWidth/GameHeight {}x{} raised to the minimum of 1024x768",
					raw.width, raw.height
				),
			);
		} else if config.game_width > 0 && raw.width != size.width {
			log(
				Level::Warn,
				format_args!(
					"GameWidth {} rounded down to {}: the game's widths are even",
					raw.width, size.width
				),
			);
		}
	}
	size
}

pub fn init() {
	let lock = DISPLAY.lock();
	if lock.borrow().ready {
		return;
	}
	let config = ffi::native_config();
	let Desktop {
		mut width,
		mut height,
		density,
	} = Desktop::primary();
	let fullscreen = if fullscreen_only() {
		if height > width {
			std::mem::swap(&mut width, &mut height);
		}
		true
	} else {
		config.fullscreen
	};
	let (mut window_w, mut window_h) = (config.window_width, config.window_height);
	if window_w <= 0 || window_h <= 0 || window_w > width || window_h > height {
		window_w = (width as f32 * 0.85) as i32;
		window_h = (height as f32 * 0.85) as i32;
	}
	let window = Window::create(config, window_w, window_h, fullscreen)
		.unwrap_or_else(|error| fatal(format_args!("SDL_CreateWindow: {error}")));
	{
		let mut state = lock.borrow_mut();
		state.window = Some(window);
		state.fullscreen = fullscreen;
		state.windowed = (window_w, window_h);
	}
	let displaying = !std::env::var_os("CIV3R_HEADLESS").is_some_and(|v| !v.is_empty() && v != "0");
	if displaying {
		PRESENTER.set(Some(Presenter::new(window, config)));
	}
	let (pixels_w, pixels_h) = if fullscreen {
		let density = if config.high_dpi { density } else { 1.0 };
		(
			(width as f32 * density).round() as i32,
			(height as f32 * density).round() as i32,
		)
	} else {
		window.pixels()
	};
	let scale = window_scale(window, config);
	let size = fit(pixels_w, pixels_h, scale, config, true);
	log(
		Level::Info,
		format_args!(
			"window {pixels_w}x{pixels_h} px{} (density {:.2}, scale {scale:.2}); game resolution {}x{}",
			if fullscreen { " fullscreen" } else { "" },
			window.density(),
			size.width,
			size.height
		),
	);
	let mut state = lock.borrow_mut();
	state.presenting = displaying;
	state.desktop = NativeMode {
		width: size.width,
		height: size.height,
		bpp: 32,
		hz: 60,
	};
	state.mode = state.desktop;
	for (width, height) in [
		(640, 480),
		(800, 600),
		(1024, 768),
		(1152, 864),
		(1280, 1024),
		(1600, 1200),
		(size.width, size.height),
	] {
		state.add_mode(Size { width, height });
	}
	state.resize_screen();
	state.update_pacing();
	// A replay or a hidden run must leave the player's saved size alone.
	if displaying && !clock::deterministic() {
		ffi::register_window_save();
	}
	state.ready = true;
}

pub fn ready() -> bool {
	DISPLAY.lock().borrow().ready
}
pub fn current_mode() -> NativeMode {
	DISPLAY.lock().borrow().mode
}
pub fn desktop_mode() -> NativeMode {
	DISPLAY.lock().borrow().desktop
}
pub fn display_modes() -> Vec<NativeMode> {
	DISPLAY.lock().borrow().modes.clone()
}

pub fn set_mode(mode: NativeMode) -> bool {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	let Some(found) = state
		.modes
		.iter()
		.find(|m| {
			(m.width, m.height) == (mode.width, mode.height) && (mode.bpp == 0 || mode.bpp == m.bpp)
		})
		.copied()
	else {
		return false;
	};
	state.mode = found;
	if mode.hz != 0 {
		state.mode.hz = mode.hz;
	}
	log(
		Level::Info,
		format_args!(
			"display mode -> {}x{} {}bpp",
			found.width, found.height, found.bpp
		),
	);
	state.resize_screen();
	true
}

pub fn restore_desktop_mode() {
	set_mode(desktop_mode());
}

pub fn screen(convert: bool) -> *mut u32 {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	if convert {
		let mode = state.mode;
		ffi::convert_waiting_rows(&mut state.pixels, mode.width, mode.height);
	}
	// The C++ display API borrows this allocation until a mode change. Its
	// callers read or draw on the game thread, outside any presenter call.
	state.pixels.as_mut_ptr()
}

// Reads the game's screen as it shows now, converting the rows still
// waiting in the 2D renderer first.
pub fn read_screen<T>(read: impl FnOnce(u32, u32, &[u32]) -> T) -> T {
	let lock = DISPLAY.lock();
	let mode = lock.borrow().mode;
	ffi::convert_waiting_rows(&mut lock.borrow_mut().pixels, mode.width, mode.height);
	let state = lock.borrow();
	let len = mode.width as usize * mode.height as usize;
	read(mode.width, mode.height, &state.pixels[..len])
}

// A hash of the screen's size and pixels that changes with what the game
// drew, for comparisons within one run.
pub fn screen_digest() -> u64 {
	read_screen(|width, height, pixels| {
		let size = u64::from(width) | u64::from(height) << 32;
		pixels
			.chunks(width.max(1) as usize)
			.fold(size, |hash, row| ffi::digest_row(row, hash))
	})
}

pub fn screen_pitch() -> u32 {
	current_mode().width
}
pub fn shows_screen() -> bool {
	DISPLAY.lock().borrow().presenting
}

pub fn damage(x: i32, y: i32, w: i32, h: i32) {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	let area = Rect::sized(x, y, w, h).intersect(state.size().rect());
	if !area.empty() {
		state.damage = Some(state.damage.map_or(area, |previous| previous.union(area)));
	}
}

pub fn erase(area: Rect) {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	let size = state.size();
	let area = area.intersect(size.rect());
	if area.empty() {
		return;
	}
	ffi::convert_waiting_rows(&mut state.pixels, size.width, size.height);
	for y in area.top..area.bottom {
		let row = y as usize * size.width as usize;
		state.pixels[row + area.left as usize..row + area.right as usize].fill(0);
	}
	state.damage = Some(state.damage.map_or(area, |previous| previous.union(area)));
}

struct ProfileSpan {
	start: u64,
	children: u64,
}
impl ProfileSpan {
	fn new() -> Self {
		let mut children = 0;
		Self {
			start: ffi::profile_begin(&mut children),
			children,
		}
	}
}
impl Drop for ProfileSpan {
	fn drop(&mut self) {
		ffi::profile_end(self.start, self.children);
	}
}

pub fn present(force: bool) {
	let _measured = ProfileSpan::new();
	let lock = DISPLAY.lock();
	{
		let mut state = lock.borrow_mut();
		if !state.presenting {
			return;
		}
		if force || crate::overlay::wants_frame() {
			state.redraw = true;
		}
		if !state.ready
			|| !state.shown
			|| (state.damage.is_none() && !state.redraw)
			|| !sdl::is_main_thread()
		{
			return;
		}
		let hidden = state.window.unwrap().hidden();
		if state.hidden != hidden {
			let reason = if hidden {
				"hidden, minimized or occluded; holding frames"
			} else {
				"visible again"
			};
			log(Level::Debug, format_args!("present: window {reason}"));
			state.hidden = hidden;
		}
		if hidden {
			return;
		}
	}
	let start = Instant::now();
	let result = {
		let state = lock.borrow();
		if state
			.last_present
			.is_some_and(|last| start - last < state.min_interval)
		{
			return;
		}
		PRESENTER.with_borrow_mut(|presenter| presenter.as_mut().unwrap().present(&state.frame()))
	};
	if result == PresentResult::Presented {
		let mut state = lock.borrow_mut();
		state.damage = None;
		state.redraw = false;
		state.last_present = Some(start);
	}
	STATS.with_borrow_mut(|stats| stats.note(start, result));
}

pub fn handle_event(event: &Event) -> bool {
	match event.kind() {
		SDL_EVENT_KEY_DOWN => {
			let key = event.key().unwrap();
			if key.key == SDLK_RETURN
				&& (key.r#mod & SDL_KMOD_ALT).0 != 0
				&& (key.r#mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)).0 == 0
			{
				// An open overlay owns host shortcuts during deterministic playback.
				if key.which.0 != crate::events::SCRIPT_DEVICE
					&& clock::deterministic()
					&& crate::overlay::visible()
				{
					return false;
				}
				if !key.repeat {
					set_fullscreen(!fullscreen());
				}
				DISPLAY.lock().borrow_mut().alt_enter = true;
				return true;
			}
		}
		SDL_EVENT_KEY_UP => {
			if event.key().unwrap().key == SDLK_RETURN {
				return std::mem::take(&mut DISPLAY.lock().borrow_mut().alt_enter);
			}
		}
		SDL_EVENT_WINDOW_ENTER_FULLSCREEN | SDL_EVENT_WINDOW_LEAVE_FULLSCREEN => {
			let lock = DISPLAY.lock();
			let mut state = lock.borrow_mut();
			state.fullscreen = event.kind() == SDL_EVENT_WINDOW_ENTER_FULLSCREEN;
			if let Some(window) = state.window {
				window.grab_mouse(state.clip && state.fullscreen);
			}
			state.redraw = true;
			state.note_window_size();
		}
		SDL_EVENT_WINDOW_DISPLAY_CHANGED | SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED => {
			let lock = DISPLAY.lock();
			let mut state = lock.borrow_mut();
			state.update_pacing();
			state.redraw = true;
		}
		SDL_EVENT_WINDOW_RESIZED
		| SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED
		| SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED => {
			let lock = DISPLAY.lock();
			let mut state = lock.borrow_mut();
			// A pending fullscreen change can precede SDL's fullscreen flag.
			if event.kind() == SDL_EVENT_WINDOW_RESIZED
				&& !state.fullscreen
				&& state.window.is_some_and(Window::normal_size)
			{
				state.windowed = event.resized();
			}
			state.redraw = true;
			state.note_window_size();
		}
		SDL_EVENT_WINDOW_SHOWN | SDL_EVENT_WINDOW_RESTORED | SDL_EVENT_WINDOW_EXPOSED => {
			DISPLAY.lock().borrow_mut().redraw = true;
		}
		_ => {}
	}
	false
}

pub fn fit_wanted() -> bool {
	DISPLAY.lock().borrow().fit_wanted
}

pub fn refit() -> Option<Size> {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	if !state.ready || !state.fit_wanted {
		return None;
	}
	state.fit_wanted = false;
	let size = state
		.fit_request
		.take()
		.unwrap_or_else(|| state.fit_window(ffi::native_config()));
	if (size.width, size.height) == (state.desktop.width, state.desktop.height) {
		return None;
	}
	state.desktop.width = size.width;
	state.desktop.height = size.height;
	state.mode.width = size.width;
	state.mode.height = size.height;
	state.add_mode(size);
	state.resize_screen();
	log(
		Level::Info,
		format_args!("game resolution -> {}x{}", size.width, size.height),
	);
	Some(size)
}

pub fn request_fit(width: u32, height: u32) {
	let size = Size::fit(width, height);
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	state.fit_request = Some(size);
	state.fit_wanted = true;
	window::post_display_change();
	if let Some(window) = state.window {
		let config = ffi::native_config();
		if config.game_width > 0 && config.game_height > 0 {
			return;
		}
		let (mut width, mut height) = window.points().unwrap_or_default();
		let ratio = window_scale(window, config) / window.density();
		if config.game_width <= 0 {
			width = (size.width as f32 * ratio).round() as i32;
		}
		if config.game_height <= 0 {
			height = (size.height as f32 * ratio).round() as i32;
		}
		window.set_size(width, height);
	}
}

pub fn fullscreen() -> bool {
	DISPLAY.lock().borrow().fullscreen
}
// iOS has no windows beside the app's: its one window fills the screen.
pub fn fullscreen_only() -> bool {
	cfg!(target_os = "ios")
}
pub fn set_fullscreen(on: bool) {
	if !on && fullscreen_only() {
		return;
	}
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	let Some(window) = state.window else {
		return;
	};
	if let Err(error) = window.fullscreen(on) {
		log(
			Level::Warn,
			format_args!("SDL_SetWindowFullscreen: {error}"),
		);
		return;
	}
	log(
		Level::Info,
		format_args!("fullscreen {}", if on { "on" } else { "off" }),
	);
	state.fullscreen = on;
	window.grab_mouse(state.clip && on);
	state.redraw = true;
}

pub fn apply_settings() {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	state.redraw = true;
	state.note_window_size();
}

pub fn window_to_screen(x: f32, y: f32) -> (i32, i32) {
	DISPLAY.lock().borrow().mapping().window_to_screen(x, y)
}

pub fn screen_to_window(x: i32, y: i32) -> WindowPoint {
	let (x, y) = DISPLAY.lock().borrow().mapping().screen_to_window(x, y);
	WindowPoint { x, y }
}

pub fn window() -> Option<Window> {
	DISPLAY.lock().borrow().window
}

pub fn set_title(title: &[u8]) {
	if let Some(window) = window() {
		window.set_title(title);
	}
}

pub fn show() {
	{
		let lock = DISPLAY.lock();
		let mut state = lock.borrow_mut();
		let Some(window) = state.window else {
			return;
		};
		if state.shown {
			return;
		}
		window.show();
		state.shown = true;
	}
	present(true);
}

pub fn set_cursor_visible(visible: bool) {
	sdl::cursor_visible(visible);
}

pub fn set_cursor_clip(clip: bool) {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	state.clip = clip;
	if let Some(window) = state.window {
		window.grab_mouse(clip && state.fullscreen);
	}
}

pub fn save_presented(path: &[u8], width: i32, height: i32) -> bool {
	let lock = DISPLAY.lock();
	let state = lock.borrow();
	if !state.ready || !state.presenting {
		return false;
	}
	let (width, height) = if width <= 0 || height <= 0 {
		state.window.unwrap().pixels()
	} else {
		(width, height)
	};
	if width <= 0 || height <= 0 {
		return false;
	}
	let pixels = PRESENTER.with_borrow(|presenter| {
		presenter
			.as_ref()
			.unwrap()
			.capture(&state.frame(), width, height)
	});
	drop(state);
	{
		// The capture uploads damage, but the swapchain still needs a redraw.
		let mut state = lock.borrow_mut();
		if state.damage.take().is_some() {
			state.redraw = true;
		}
	}
	let result = pixels.ok_or_else(sdl::error).and_then(|pixels| {
		let file = File::create(civ3_io::host_path(path)).map_err(|error| error.to_string())?;
		let mut encoder = png::Encoder::new(BufWriter::new(file), width as u32, height as u32);
		encoder.set_color(png::ColorType::Rgb);
		encoder.set_depth(png::BitDepth::Eight);
		let mut writer = encoder.write_header().map_err(|error| error.to_string())?;
		writer
			.write_image_data(&pixels)
			.map_err(|error| error.to_string())?;
		writer.finish().map_err(|error| error.to_string())
	});
	let path = String::from_utf8_lossy(path);
	match result {
		Ok(()) => log(
			Level::Info,
			format_args!("presented image ({width}x{height}) saved to {path}"),
		),
		Err(ref error) => log(
			Level::Warn,
			format_args!("saving the presented image to {path}: {error}"),
		),
	}
	result.is_ok()
}

// Saves the game's screen, at its own resolution, as a PNG at the host path
// `path`.
pub fn save_screen(path: &[u8]) -> bool {
	let (width, height, rgb) = read_screen(|width, height, pixels| {
		let rgb: Vec<u8> = pixels
			.iter()
			.flat_map(|pixel| {
				let [_, red, green, blue] = pixel.to_be_bytes();
				[red, green, blue]
			})
			.collect();
		(width, height, rgb)
	});
	let result = File::create(civ3_io::host_path(path))
		.map_err(|error| error.to_string())
		.and_then(|file| {
			let mut encoder = png::Encoder::new(BufWriter::new(file), width, height);
			encoder.set_color(png::ColorType::Rgb);
			encoder.set_depth(png::BitDepth::Eight);
			let mut writer = encoder.write_header().map_err(|error| error.to_string())?;
			writer
				.write_image_data(&rgb)
				.map_err(|error| error.to_string())?;
			writer.finish().map_err(|error| error.to_string())
		});
	let path = String::from_utf8_lossy(path);
	match result {
		Ok(()) => log(Level::Info, format_args!("screenshot saved to {path}")),
		Err(ref error) => log(Level::Warn, format_args!("screenshot {path}: {error}")),
	}
	result.is_ok()
}

pub fn save_window_size() {
	let (width, height) = DISPLAY.lock().borrow().windowed;
	ffi::save_window_size(width, height);
}

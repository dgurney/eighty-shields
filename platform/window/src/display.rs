//! The display the game sees: the modes it offers, a change of mode and the
//! way back, and the game's resolution following the window. The game
//! believes it owns a monitor whose mode it can change; that monitor is a
//! host-side XRGB8888 screen buffer, which what the game presents in its
//! window lands in, presented in an SDL window, scaled to fit.

use std::cell::RefCell;
use std::fs::File;
use std::io::BufWriter;
use std::path::Path;
use std::time::{Duration, Instant};

use civ3_core::{
	clock,
	log::{Level, fatal, log},
	process, profile, rounds,
};
use civ3_io::config::{Config, current as config};
use civ3_render2d::surface as render2d;
use parking_lot::ReentrantMutex;
use sdl3_sys::{events::*, keycode::*};

use crate::geometry::{Layout, Mapping, Rect, Size, requested_size};
use crate::presenter::{Frame, PresentResult, Presenter, Stats};
use crate::sdl::{self, Desktop, Event, Window};
use crate::{phone, window};

// A display mode: its size, bits a pixel and refresh rate.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Mode {
	pub width: u32,
	pub height: u32,
	pub bpp: u32,
	pub hz: u32,
}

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
	desktop: Mode,
	mode: Mode,
	modes: Vec<Mode>,
	pixels: Vec<u32>,
	phone: Option<phone::Device>,
	layer: Option<phone::Layer>,
	output: Vec<u32>,
	has_phone_frame: bool,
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

	fn layout(&self, config: &Config) -> Layout {
		Layout {
			screen: self.size(),
			keep_aspect: config.keep_aspect,
			integer_scale: config.integer_scale,
		}
	}

	fn mapping(&self) -> Mapping {
		let points = self.window.and_then(Window::points).unwrap_or_default();
		let pixels = self.window.map_or((0, 0), Window::pixels);
		Mapping::new(self.layout(&config()), points, pixels)
	}

	fn phone_device(&self) -> Option<phone::Device> {
		self.phone.filter(|_| self.size() == phone::GAME)
	}

	fn frame_ready(&self) -> bool {
		self.ready && self.shown && (self.layer.is_some() || self.phone_device().is_none())
	}

	fn compose(&mut self) {
		if let (Some(device), Some(layer)) = (self.phone, &self.layer) {
			layer.compose(device, &self.pixels, &mut self.output);
			self.has_phone_frame = true;
		}
	}

	fn finish_phone_frame(&mut self) {
		if self.layer.is_some() && self.redraw {
			let size = self.size();
			render2d::convert_waiting(&mut self.pixels, size.width as usize, size.height as usize);
			self.compose();
		}
	}

	fn frame(&self) -> Frame<'_> {
		if let Some(device) = self.phone_device() {
			return Frame {
				layout: device.layout(),
				pixels: &self.output,
				damage: Some(device.output().rect()),
			};
		}
		Frame {
			layout: self.layout(&config()),
			pixels: &self.pixels,
			damage: self.damage,
		}
	}

	fn resize_screen(&mut self) {
		let size = self.size();
		render2d::forget_waiting();
		self.pixels
			.resize(size.width as usize * size.height as usize, 0);
		self.pixels.fill(0);
		self.reset_output();
		self.damage = Some(size.rect());
		self.resize_cursors();
	}

	// The output size belongs to the device, even before a window
	// opens or between phone layouts. Movies use their own display mode.
	fn reset_output(&mut self) {
		self.layer = None;
		self.has_phone_frame = false;
		let size = if let Some(device) = self.phone_device() {
			let size = device.output();
			self.output.clear();
			self.output.resize((size.width * size.height) as usize, 0);
			size
		} else {
			self.size()
		};
		resize_presenter(size);
	}

	fn resize_cursors(&self) {
		if self.presenting && !clock::deterministic() && !sdl::unseen_video() {
			crate::events::resize_color_cursors(self.mapping().cursor_size());
		}
	}

	fn add_mode(&mut self, size: Size) {
		for bpp in [16, 32] {
			if !self
				.modes
				.iter()
				.any(|mode| (mode.width, mode.height, mode.bpp) == (size.width, size.height, bpp))
			{
				self.modes.push(Mode {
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

	fn update_phone(&mut self) {
		if let (Some(previous), Some(window)) = (self.phone, self.window)
			&& let Some(device) = phone::Device::detect(window, Some(previous))
			&& device != previous
		{
			self.phone = Some(device);
			self.reset_output();
			self.redraw = true;
		}
	}

	fn fit_window(&self, config: &Config) -> Size {
		let window = self.window.unwrap();
		let (width, height) = window.pixels();
		fit(width, height, window_scale(window, config), config, false)
	}

	fn note_window_size(&mut self) {
		if self.phone.is_some() {
			self.update_phone();
			return;
		}
		let config = config();
		if clock::deterministic()
			|| civ3_io::config::game_chooses_display()
			|| (config.game_width > 0 && config.game_height > 0)
			|| !self.ready
			|| (self.mode.width, self.mode.height) != (self.desktop.width, self.desktop.height)
		{
			return;
		}
		let size = self.fit_window(&config);
		if (size.width, size.height) != (self.desktop.width, self.desktop.height) {
			self.fit_wanted = true;
			window::post_display_change();
		}
	}
}

fn resize_presenter(size: Size) {
	PRESENTER.with_borrow_mut(|presenter| {
		if let Some(presenter) = presenter {
			presenter.resize(size);
		}
	});
}

static PHONE: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

pub fn is_phone() -> bool {
	PHONE.load(std::sync::atomic::Ordering::Relaxed)
}

pub fn phone_device() -> Option<phone::Device> {
	if !is_phone() {
		return None;
	}
	let lock = DISPLAY.lock();
	lock.borrow().phone_device()
}

pub fn has_phone_layer() -> bool {
	DISPLAY.lock().borrow().layer.is_some()
}

/// Freeze the underlying phone screen before laying out a nested form.
/// A second form can open in the same display refresh, when the last
/// presented image still contains a dismissed picker.
pub fn phone_backdrop(device: phone::Device) -> Option<Vec<u32>> {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	if state.phone_device() != Some(device) {
		return None;
	}
	state.finish_phone_frame();
	state
		.has_phone_frame
		.then(|| state.output.iter().map(|&p| p | 0xff000000).collect())
}

/// Stop sampling the game surface before another window can draw
/// into the rectangles that belonged to the closing window.
pub fn release_phone_layer() {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	state.finish_phone_frame();
	state.layer = None;
}

pub fn paint_phone(views: &[phone::View], paint: impl FnOnce(&mut [u32])) {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	let size = state.phone.unwrap().output();
	let layer = state.layer.get_or_insert_with(|| phone::Layer {
		views: Vec::new(),
		pixels: vec![0; (size.width * size.height) as usize],
	});
	layer.views.clear();
	layer.views.extend_from_slice(views);
	paint(&mut layer.pixels);
	state.redraw = true;
}

fn window_scale(window: Window, config: &Config) -> f32 {
	if config.scale > 0.0 {
		config.scale as f32
	} else {
		window.scale().max(1.0)
	}
}

fn fit(width: i32, height: i32, scale: f32, config: &Config, warn: bool) -> Size {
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

// Called once SDL video is up, on the main thread; again does nothing.
pub fn init() {
	let lock = DISPLAY.lock();
	if lock.borrow().ready {
		return;
	}
	let mut config = config();
	let Desktop {
		mut width,
		mut height,
		density,
	} = Desktop::primary();
	if let Some((w, h)) = *phone::PREVIEW {
		config.fullscreen = false;
		config.high_dpi = true;
		config.window_width = w;
		config.window_height = h;
	}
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
	let window = Window::create(&config, window_w, window_h, fullscreen)
		.unwrap_or_else(|error| fatal(format_args!("SDL_CreateWindow: {error}")));
	{
		let mut state = lock.borrow_mut();
		state.window = Some(window);
		state.fullscreen = fullscreen;
		state.windowed = (window_w, window_h);
	}
	// Outside the game's executable (a test) on a driver nobody sees, a GPU
	// presenter is pure cost: without Vulkan it falls back to a software
	// rasteriser that starts a thread per CPU, and its context is torn down
	// by each test thread's exit. The screen buffer is all such a run reads.
	let headless = std::env::var_os("CIV3R_HEADLESS").is_some_and(|v| !v.is_empty() && v != "0");
	let displaying = !headless && (process::interactive() || !sdl::unseen_video());
	if displaying {
		PRESENTER.set(Some(Presenter::new(window, &config)));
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
	let scale = window_scale(window, &config);
	let phone = phone::Device::detect(window, None);
	let size = if phone.is_some() {
		phone::GAME
	} else {
		fit(pixels_w, pixels_h, scale, &config, true)
	};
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
	state.phone = phone;
	PHONE.store(phone.is_some(), std::sync::atomic::Ordering::Relaxed);
	state.desktop = Mode {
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
	// Replays, phone previews and hidden runs leave the saved size alone.
	if displaying && !clock::deterministic() && phone::PREVIEW.is_none() {
		civ3_core::process::at_exit(save_window_size);
	}
	state.ready = true;
	rounds::set_waker(sdl::wake);
	civ3_core::process::set_alert(sdl::warn);
}

pub fn ready() -> bool {
	DISPLAY.lock().borrow().ready
}
// The mode the display is in, without making the display.
pub(crate) fn mode() -> Mode {
	DISPLAY.lock().borrow().mode
}
pub(crate) fn desktop_mode() -> Mode {
	DISPLAY.lock().borrow().desktop
}
pub(crate) fn display_modes() -> Vec<Mode> {
	DISPLAY.lock().borrow().modes.clone()
}

// The modes offered and the one the display is in. Each makes the display
// first where it is not yet.
pub fn modes() -> Vec<Mode> {
	init();
	display_modes()
}

pub fn current_mode() -> Mode {
	init();
	mode()
}

// The display's size in its current mode (GetSystemMetrics(SM_CXSCREEN,
// SM_CYSCREEN)'s); the display made first where it is not yet.
pub fn screen_size() -> Size {
	let mode = current_mode();
	Size {
		width: mode.width,
		height: mode.height,
	}
}

// The display changed to `mode`: false where it offers no such mode.
pub fn set_mode(mode: Mode) -> bool {
	rounds::effect("display::set_mode");
	set_mode_quietly(mode)
}

pub(crate) fn set_mode_quietly(mode: Mode) -> bool {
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
	rounds::effect("display::restore_desktop_mode");
	set_mode_quietly(desktop_mode());
}

// Reads the game's screen as it shows now, converting the rows still
// waiting in the 2D renderer first.
pub fn read_screen<T>(read: impl FnOnce(u32, u32, &[u32]) -> T) -> T {
	let lock = DISPLAY.lock();
	let mode = lock.borrow().mode;
	render2d::convert_waiting(
		&mut lock.borrow_mut().pixels,
		mode.width as usize,
		mode.height as usize,
	);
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
			.fold(size, |hash, row| rounds::digest_words(row, hash))
	})
}

// The screen buffer, current_mode() sized, 0x00RRGGBB pixels with every
// frame presented so far in it, lent to `draw` with its width and height for
// as long as it runs; the rows still waiting in the 2D renderer converted
// first. `draw` must not call the display.
pub fn with_screen<T>(draw: impl FnOnce(&mut [u32], u32, u32) -> T) -> T {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	let mode = state.mode;
	render2d::convert_waiting(&mut state.pixels, mode.width as usize, mode.height as usize);
	let len = mode.width as usize * mode.height as usize;
	draw(&mut state.pixels[..len], mode.width, mode.height)
}

// Marks part of the screen as changed; presentation happens later.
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
	render2d::convert_waiting(&mut state.pixels, size.width as usize, size.height as usize);
	for y in area.top..area.bottom {
		let row = y as usize * size.width as usize;
		state.pixels[row + area.left as usize..row + area.right as usize].fill(0);
	}
	state.damage = Some(state.damage.map_or(area, |previous| previous.union(area)));
}

// Presents if anything changed (at most once per display refresh), or
// `force`s a redraw. Does not wait for vblank or for frames in flight: a
// frame that cannot go out yet stays pending for a later call. Cheap when
// idle. Only the main thread presents.
pub fn present(force: bool) {
	let _measured = profile::Span::new(profile::Phase::Present);
	let lock = DISPLAY.lock();
	// A headless replay can expose two different images at the same
	// clock tick. Sample before the host's refresh rate limits output.
	if let Some(observe) = crate::automation::FRAME_OBSERVER.get()
		&& lock.borrow().frame_ready()
	{
		observe();
	}
	let start = {
		let mut state = lock.borrow_mut();
		if !state.presenting {
			return;
		}
		if force || crate::overlay::wants_frame() {
			state.redraw = true;
		}
		if !state.frame_ready()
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
		let start = Instant::now();
		if state
			.last_present
			.is_some_and(|last| start - last < state.min_interval)
		{
			return;
		}
		state.compose();
		start
	};
	let result = {
		let state = lock.borrow();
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
			state.resize_cursors();
		}
		SDL_EVENT_WINDOW_SAFE_AREA_CHANGED => DISPLAY.lock().borrow_mut().update_phone(),
		SDL_EVENT_WINDOW_SHOWN | SDL_EVENT_WINDOW_RESTORED | SDL_EVENT_WINDOW_EXPOSED => {
			let lock = DISPLAY.lock();
			let mut state = lock.borrow_mut();
			state.update_phone();
			state.redraw = true;
		}
		_ => {}
	}
	false
}

// Cheap; whether refit may have a new size.
pub fn fit_wanted() -> bool {
	DISPLAY.lock().borrow().fit_wanted
}

// The display's desktop and current modes changed to the size wanted, which
// it returns, with a new screen buffer and the mouse kept inside it; nothing
// where the size is unchanged or there is no display. Main thread only.
pub fn refit() -> Option<Size> {
	rounds::effect("display::refit");
	let size = refit_size()?;
	crate::events::clamp_pointer(size);
	Some(size)
}

fn refit_size() -> Option<Size> {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	if !state.ready || !state.fit_wanted {
		return None;
	}
	state.fit_wanted = false;
	let size = state
		.fit_request
		.take()
		.unwrap_or_else(|| state.fit_window(&config()));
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
	if is_phone() {
		return;
	}
	let size = Size::fit(width, height);
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	state.fit_request = Some(size);
	state.fit_wanted = true;
	window::post_display_change();
	if let Some(window) = state.window {
		let config = config();
		if config.game_width > 0 && config.game_height > 0 {
			return;
		}
		let (mut width, mut height) = window.points().unwrap_or_default();
		let ratio = window_scale(window, &config) / window.density();
		if config.game_width <= 0 {
			width = (size.width as f32 * ratio).round() as i32;
		}
		if config.game_height <= 0 {
			height = (size.height as f32 * ratio).round() as i32;
		}
		window.set_size(width, height);
	}
}

// Borderless desktop fullscreen. Where the host has only fullscreen (iOS),
// turning it off does nothing.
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

// Re-applies display settings changed in the settings (Scale): requests a
// redraw and queues a resolution refit if the window now fits a different
// game resolution.
pub fn apply_settings() {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	state.redraw = true;
	state.note_window_size();
	state.resize_cursors();
}

// The screen's part the host shows whole, clear of rounded corners and the
// home indicator; the whole screen where nothing covers it.
pub fn safe_area() -> Rect {
	let lock = DISPLAY.lock();
	let state = lock.borrow();
	let size = state.size();
	if state.phone.is_some() {
		return size.rect();
	}
	match state.window.and_then(Window::safe_area) {
		Some((x, y, w, h)) => state
			.mapping()
			.window_area_to_screen(Rect::sized(x, y, w, h)),
		None => Rect::sized(0, 0, size.width as i32, size.height as i32),
	}
}

pub fn window_to_screen(x: f32, y: f32) -> (i32, i32) {
	DISPLAY.lock().borrow().mapping().window_to_screen(x, y)
}

pub fn window_delta_to_screen(dx: f32, dy: f32) -> (f32, f32) {
	DISPLAY
		.lock()
		.borrow()
		.mapping()
		.window_delta_to_screen(dx, dy)
}

// Screen coordinates mapped to the host window's pixels.
pub fn screen_to_window(x: i32, y: i32) -> (f32, f32) {
	DISPLAY.lock().borrow().mapping().screen_to_window(x, y)
}

pub fn window() -> Option<Window> {
	DISPLAY.lock().borrow().window
}

pub fn set_title(title: &str) {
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

pub fn set_cursor_visible(visible: bool) -> bool {
	sdl::cursor_visible(visible || phone::PREVIEW.is_some())
}

pub fn set_cursor_clip(clip: bool) {
	let lock = DISPLAY.lock();
	let mut state = lock.borrow_mut();
	state.clip = clip;
	if let Some(window) = state.window {
		window.grab_mouse(clip && state.fullscreen);
	}
}

pub fn save_presented(path: &Path, width: i32, height: i32) -> bool {
	let lock = DISPLAY.lock();
	lock.borrow_mut().compose();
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
		let file = File::create(path).map_err(|error| error.to_string())?;
		let mut encoder = png::Encoder::new(BufWriter::new(file), width as u32, height as u32);
		encoder.set_color(png::ColorType::Rgb);
		encoder.set_depth(png::BitDepth::Eight);
		let mut writer = encoder.write_header().map_err(|error| error.to_string())?;
		writer
			.write_image_data(&pixels)
			.map_err(|error| error.to_string())?;
		writer.finish().map_err(|error| error.to_string())
	});
	match result {
		Ok(()) => log(
			Level::Info,
			format_args!(
				"presented image ({width}x{height}) saved to {}",
				path.display()
			),
		),
		Err(ref error) => log(
			Level::Warn,
			format_args!("saving the presented image to {}: {error}", path.display()),
		),
	}
	result.is_ok()
}

// Captures include the phone controls. The game's own screen, including
// the deterministic round checks, stays in game pixels.
pub fn read_output<T>(read: impl FnOnce(u32, u32, &[u32]) -> T) -> T {
	if !is_phone() {
		return read_screen(read);
	}
	let lock = DISPLAY.lock();
	{
		let mut state = lock.borrow_mut();
		let size = state.size();
		render2d::convert_waiting(&mut state.pixels, size.width as usize, size.height as usize);
		state.compose();
	}
	let state = lock.borrow();
	let frame = state.frame();
	read(
		frame.layout.screen.width,
		frame.layout.screen.height,
		frame.pixels,
	)
}

// Saves the screen as a PNG at the host path
// `path`.
pub fn save_screen(path: &Path) -> bool {
	let (width, height, rgb) = read_output(|width, height, pixels| {
		let rgb: Vec<u8> = pixels
			.iter()
			.flat_map(|pixel| {
				let [_, red, green, blue] = pixel.to_be_bytes();
				[red, green, blue]
			})
			.collect();
		(width, height, rgb)
	});
	let result = File::create(path)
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
	match result {
		Ok(()) => log(
			Level::Info,
			format_args!("screenshot saved to {}", path.display()),
		),
		Err(ref error) => log(
			Level::Warn,
			format_args!("screenshot {}: {error}", path.display()),
		),
	}
	result.is_ok()
}

pub fn save_window_size() {
	let (width, height) = DISPLAY.lock().borrow().windowed;
	civ3_io::config::keep_window_size(width, height);
}

// `area` of the game's window copied from the surface `source` at
// (`source_x`, `source_y`), as far as the window's client area is on the
// screen and, while the window is painted, within the area being painted;
// then the frame presented and the copy charged its modelled cost. Nothing
// for no window.
pub fn present_surface(source: u32, area: Rect, source_x: i32, source_y: i32) {
	let Some((frame, painting)) = crate::window::placement() else {
		return;
	};
	let lock = DISPLAY.lock();
	let (presented, mode) = {
		let mut state = lock.borrow_mut();
		let mode = state.mode;
		let len = mode.width as usize * mode.height as usize;
		let placement = render2d::Placement {
			area: area2d(area),
			frame: area2d(frame),
			painting: area2d(painting.unwrap_or_default()),
			painting_active: painting.is_some(),
			source_x,
			source_y,
			visible: state.presenting,
		};
		let presented = render2d::present(
			source,
			placement,
			&mut state.pixels[..len],
			mode.width as usize,
			mode.height as usize,
		);
		(presented, mode)
	};
	if !presented.found {
		return;
	}
	if !presented.damage.is_empty() {
		let damaged = presented.damage;
		damage(damaged.left, damaged.top, damaged.width(), damaged.height());
	}
	drop(lock);
	present(false);
	charge_blit(presented.charged_area, mode);
}

// A cursor handled by SDL or already in place still costs the original
// window blit on the animation clock.
pub fn charge_cursor_blit(area: Rect) {
	let Some((frame, painting)) = window::placement() else {
		return;
	};
	let mode = mode();
	let clip = render2d::Placement {
		area: area2d(area),
		frame: area2d(frame),
		painting: area2d(painting.unwrap_or_default()),
		painting_active: painting.is_some(),
		..Default::default()
	}
	.clip(mode.width as usize, mode.height as usize);
	if !clip.is_empty() {
		charge_blit(clip.width() as u64 * clip.height() as u64, mode);
	}
}

fn charge_blit(area: u64, mode: Mode) {
	if area != 0 {
		let charge =
			render2d::charge_window_blit(area, u64::from(mode.width) * u64::from(mode.height));
		if let Some(hooks) = crate::sdl::automation::hooks() {
			(hooks.charged)(charge);
		}
	}
}

fn area2d(rect: Rect) -> civ3_render2d::Rect {
	civ3_render2d::Rect {
		left: rect.left,
		top: rect.top,
		right: rect.right,
		bottom: rect.bottom,
	}
}

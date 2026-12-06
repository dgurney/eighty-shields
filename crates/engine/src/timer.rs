//! The engine timer, shared by windows, buttons and hover regions.
//!
//! The original starts a timer under 50 ms as a multimedia timer
//! (timeSetEvent), on a thread of its own, and a longer one as a window
//! timer (SetTimer), whose ticks come with the window's messages.

use std::sync::Arc;
use std::sync::atomic::{AtomicU32, Ordering::SeqCst};

use civ3_base::hash::{Hasher, Reference, Target, Visit};
use civ3_base::layout::{Layout, OriginalLayout, SaveBytes};
use civ3_base::symbols::functions;
use civ3_base::{Fields, Handle, Vtable};
use civ3_jgl::graphsy::{EventSink, GraphsyRef};

use crate::regions::WindowId;
use crate::state::EngineState;
use crate::window::message_pump::timer_flush_messages;

/// The objects of the crate that dispatches a timer's tick, which the
/// engine cannot name, by their handles (the dispatching crate's own,
/// cast).
pub enum WordObject {}
pub type WordObjectId = Handle<WordObject>;

/// A pointer-sized slot holding either an integer or a pointer: what a
/// timer's callback is given.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Word {
	Integer(u32),
	Window(WindowId),
	Object(WordObjectId),
}
civ3_base::pointer_layout!(Word);

impl Default for Word {
	fn default() -> Self {
		Word::Integer(0)
	}
}

/// The timers' callbacks of one argument, by their original functions,
/// which the interface defines and dispatches. event_sink dispatches the
/// arguments in this order.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TimerCallback {
	text_field_blink,
	map_message_first_second,
	map_message_time_restart,
	main_screen_timer_tick,
	input_tick,
}
civ3_base::pointer_layout!(TimerCallback);

impl TimerCallback {
	pub const fn address(self) -> u32 {
		match self {
			TimerCallback::text_field_blink => functions::text_field_blink,
			TimerCallback::map_message_first_second => functions::map_message_first_second,
			TimerCallback::map_message_time_restart => functions::map_message_time_restart,
			TimerCallback::main_screen_timer_tick => functions::main_screen_timer_tick,
			TimerCallback::input_tick => functions::input_tick,
		}
	}
}

impl Reference for TimerCallback {
	fn target(&self) -> Target {
		Target::Symbol(self.address())
	}
}

/// The timers' callbacks of two arguments. Button timers take the event
/// then the button, while main_screen_hold_timer takes the screen then a
/// packed tile.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TimerMethod {
	button_timer,
	main_screen_hold_timer,
	main_screen_click_timer,
	region_map_timer,
}
civ3_base::pointer_layout!(TimerMethod);

impl TimerMethod {
	pub const fn address(self) -> u32 {
		match self {
			TimerMethod::button_timer => functions::button_timer,
			TimerMethod::main_screen_hold_timer => functions::main_screen_hold_timer,
			TimerMethod::main_screen_click_timer => functions::main_screen_click_timer,
			TimerMethod::region_map_timer => functions::region_map_timer,
		}
	}
}

impl Reference for TimerMethod {
	fn target(&self) -> Target {
		Target::Symbol(self.address())
	}
}

/// The timer's direct callback, which only its constructor and reset write,
/// clearing it: no callback can be one.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DirectCallback {}
civ3_base::pointer_layout!(DirectCallback);

/// A timer's `posted` (0x24): 1 from when a tick is posted to the window
/// until the event sink handles it, so that a timer has one tick posted at
/// a time. The original's multimedia timer reads and writes it from its own
/// thread; here the timer and its threaded tick share it, an atomic of
/// their own, which is no other state's. It hashes and saves as the
/// original's dword. A copy of the timer is a timer apart, with a flag of
/// its own.
#[derive(Debug, Default)]
pub struct Posted(Arc<AtomicU32>);

impl Posted {
	pub fn get(&self) -> u32 {
		self.0.load(SeqCst)
	}

	pub fn set(&self, value: u32) {
		self.0.store(value, SeqCst);
	}

	/// The flag set: whether it was clear, so that the caller posts.
	fn claim(&self) -> bool {
		self.0.swap(1, SeqCst) == 0
	}

	/// The same flag, which a threaded tick keeps.
	fn share(&self) -> Self {
		Self(Arc::clone(&self.0))
	}
}

impl Clone for Posted {
	fn clone(&self) -> Self {
		Self(Arc::new(AtomicU32::new(self.get())))
	}
}

impl Visit for Posted {
	fn visit(&self, h: &mut Hasher<'_>) {
		self.get().visit(h);
	}
}

impl OriginalLayout for Posted {
	const LAYOUT: Layout = <u32 as OriginalLayout>::LAYOUT;
}

impl SaveBytes for Posted {
	fn save_bytes(&self, from: u32, to: u32, out: &mut [u8]) {
		self.get().save_bytes(from, to, out);
	}
	fn load_bytes(&mut self, from: u32, to: u32, input: &[u8]) {
		let mut value = self.get();
		value.load_bytes(from, to, input);
		self.set(value);
	}
}

#[derive(Fields, Clone, Debug, Default)]
pub struct EngineTimer {
	pub vtable: Vtable,
	#[hash(skip)]
	pub direct_callback: Option<DirectCallback>,
	pub flags: u32,
	pub id: u32,
	#[hash(reference)]
	pub callback: Option<TimerCallback>,
	#[hash(reference)]
	pub method: Option<TimerMethod>,
	#[hash(skip)]
	pub second_argument: Word,
	#[hash(skip)]
	pub first_argument: Word,
	pub interval: u32,
	pub posted: Posted,
	pub resolution: u32,
	pub reserved: u32,
}

/// What a threaded tick takes of its timer, which it cannot borrow from
/// another thread: the timer's `posted`, and the identity its post carries
/// (`tick_object`). The timer's direct callback, which the original's tick
/// calls instead of posting, is never set (`DirectCallback`).
pub struct ThreadedTick {
	posted: Posted,
	tick_object: usize,
}

impl EngineTimer {
	/// The constructor: its vtable, no callback, stopped.
	pub fn new() -> Self {
		Self {
			vtable: Self::class_vtable,
			direct_callback: None,
			flags: 0,
			id: 0,
			callback: None,
			method: None,
			second_argument: Word::Integer(0),
			first_argument: Word::Integer(0),
			interval: 0,
			posted: Posted::default(),
			resolution: 5,
			reserved: 0,
		}
	}

	/// The scalar deleting destructor's destruction (`reset`); the timer's
	/// place is its owner's to free.
	pub fn scalar_deleting_destructor(
		&mut self,
		graphics: Option<GraphsyRef>,
		sink: &mut dyn TimerSink,
		flags: u32,
	) {
		self.destruct(graphics, sink);
	}

	/// The destructor: `reset`.
	pub fn destruct(&mut self, graphics: Option<GraphsyRef>, sink: &mut dyn TimerSink) {
		self.reset(graphics, sink);
	}

	/// Reset, then `callback` of `first_argument` every `interval`
	/// milliseconds.
	pub fn configure_callback(
		&mut self,
		graphics: Option<GraphsyRef>,
		sink: &mut dyn TimerSink,
		callback: Option<TimerCallback>,
		first_argument: Word,
		interval: u32,
		resolution: u32,
	) -> u32 {
		self.reset(graphics, sink);
		self.configure_callback_fields(callback, first_argument, interval, resolution);
		0
	}

	/// What `configure_callback` does after its reset.
	pub fn configure_callback_fields(
		&mut self,
		callback: Option<TimerCallback>,
		first_argument: Word,
		interval: u32,
		resolution: u32,
	) {
		self.callback = callback;
		self.first_argument = first_argument;
		self.method = None;
		self.second_argument = Word::Integer(0);
		self.interval = interval;
		self.resolution = resolution;
	}

	/// Reset, then `method` of the two arguments every `interval`
	/// milliseconds.
	pub fn configure_method(
		&mut self,
		graphics: Option<GraphsyRef>,
		sink: &mut dyn TimerSink,
		method: Option<TimerMethod>,
		first_argument: Word,
		second_argument: Word,
		interval: u32,
		resolution: u32,
	) -> u32 {
		self.reset(graphics, sink);
		self.configure_method_fields(
			method,
			first_argument,
			second_argument,
			interval,
			resolution,
		);
		0
	}

	/// What `configure_method` does after its reset.
	pub fn configure_method_fields(
		&mut self,
		method: Option<TimerMethod>,
		first_argument: Word,
		second_argument: Word,
		interval: u32,
		resolution: u32,
	) {
		self.method = method;
		self.second_argument = second_argument;
		self.callback = None;
		self.first_argument = first_argument;
		self.interval = interval;
		self.resolution = resolution;
	}

	/// Configured with `callback`, and started periodic. `tick_object` is
	/// the identity the platform's ticks carry back (the timer's address in
	/// the original), by which the event sink finds the timer.
	pub fn set(
		&mut self,
		graphics: Option<GraphsyRef>,
		sink: &mut dyn TimerSink,
		tick_object: usize,
		callback: Option<TimerCallback>,
		first_argument: Word,
		interval: u32,
		resolution: u32,
	) -> u32 {
		self.configure_callback(
			graphics,
			sink,
			callback,
			first_argument,
			interval,
			resolution,
		);
		self.start_periodic(tick_object)
	}

	/// Configured with `method`, and started periodic.
	pub fn set_method(
		&mut self,
		graphics: Option<GraphsyRef>,
		sink: &mut dyn TimerSink,
		tick_object: usize,
		method: Option<TimerMethod>,
		first_argument: Word,
		second_argument: Word,
		interval: u32,
		resolution: u32,
	) -> u32 {
		self.configure_method(
			graphics,
			sink,
			method,
			first_argument,
			second_argument,
			interval,
			resolution,
		);
		self.start_periodic(tick_object)
	}

	/// Configured with `method`, and started on the window's messages.
	pub fn set_window(
		&mut self,
		graphics: Option<GraphsyRef>,
		sink: &mut dyn TimerSink,
		tick_object: usize,
		method: Option<TimerMethod>,
		first_argument: Word,
		second_argument: Word,
		interval: u32,
		resolution: u32,
	) -> u32 {
		self.configure_method(
			graphics,
			sink,
			method,
			first_argument,
			second_argument,
			interval,
			resolution,
		);
		self.start_window(tick_object)
	}

	/// Started periodic: the platform's timer, threaded below 50
	/// milliseconds, else queued to the window. 0, or an error.
	pub fn start_periodic(&mut self, tick_object: usize) -> u32 {
		start(self, true, tick_object)
	}

	/// Started once, on the window's messages.
	pub fn start_window(&mut self, tick_object: usize) -> u32 {
		start(self, false, tick_object)
	}

	/// Stopped: its platform timer cancelled (a queued one only where the
	/// graphics object, `graphics`, is there), and unless it runs once, the
	/// ticks already posted handled (`timer_flush_messages`) through `sink`.
	pub fn stop(&mut self, graphics: Option<GraphsyRef>, sink: &mut dyn TimerSink) -> u32 {
		let (flags, id) = (self.flags, self.id);
		if id != 0 {
			if self.interval < 50 {
				civ3_core::timer::cancel_threaded(id);
			} else if graphics.is_some() {
				civ3_window::cancel_queued_timer(id);
			}
			self.id = 0;
		}
		if flags & 1 == 0 {
			sink.flush_timer_messages(graphics);
		}
		0
	}

	/// The timer stopped and cleared (0x006207b0), which its destructor and
	/// its set-ups run first.
	pub fn reset(&mut self, graphics: Option<GraphsyRef>, sink: &mut dyn TimerSink) -> u32 {
		self.stop(graphics, sink);
		self.clear();
		0
	}

	/// What `reset` does after its stop: the timer cleared.
	pub fn clear(&mut self) {
		self.resolution = 5;
		self.callback = None;
		self.flags = 0;
		self.method = None;
		self.second_argument = Word::Integer(0);
		self.first_argument = Word::Integer(0);
		self.interval = 0;
		self.posted.set(0);
		self.reserved = 0;
	}
}

/// The original starts a timer under 50 ms as a multimedia timer
/// (timeSetEvent), on a thread of its own, and a longer one as a window
/// timer (SetTimer), whose ticks come with the window's messages. A
/// threaded tick reaches the game only through the window's queue: it
/// posts `tick_object` (`ThreadedTick`). A queued tick comes to the game's
/// `civ3_window::Game::timer` with `tick_object` as its callback's user,
/// whose handler calls `timer_message_tick`.
fn start(timer: &mut EngineTimer, periodic: bool, tick_object: usize) -> u32 {
	if timer.callback.is_none() && timer.method.is_none() {
		return 7;
	}
	if periodic {
		timer.flags &= !1;
	}
	let id = if timer.interval < 50 {
		let tick = ThreadedTick {
			posted: timer.posted.share(),
			tick_object,
		};
		civ3_core::timer::start_threaded(timer.interval, periodic, move |id| {
			timer_callback_tick(id, 0, Some(&tick), 0, 0);
		})
	} else {
		if !periodic {
			timer.flags = (timer.flags & !2) | 1;
		}
		civ3_window::start_queued_timer(
			timer.interval,
			civ3_window::TimerCallback { user: tick_object },
		)
	};
	timer.id = id;
	if id != 0 { 0 } else { 2 }
}

/// The timer's tick posted to the window, once until it is handled.
fn post_tick(posted: &Posted, tick_object: usize) {
	if posted.claim() {
		civ3_window::post_timer_tick(tick_object);
	}
}

/// A queued tick of `timer`, whose identity is `tick_object` (the queued
/// timer's callback's user): its tick posted to the window, once until it
/// is handled.
pub fn timer_message_tick(
	unused_0: u32,
	unused_1: u32,
	timer: &mut EngineTimer,
	tick_object: usize,
	unused_3: u32,
) -> u32 {
	post_tick(&timer.posted, tick_object);
	0
}

/// A threaded tick of `timer`: its tick posted (the original's direct
/// callback, which would answer in its place, is never set).
pub fn timer_callback_tick(
	unused_0: u32,
	unused_1: u32,
	timer: Option<&ThreadedTick>,
	unused_3: u32,
	unused_4: u32,
) -> u32 {
	if let Some(timer) = timer {
		post_tick(&timer.posted, timer.tick_object);
	}
	0
}

pub fn timer_system_init(es: &mut EngineState) -> u32 {
	es.timer_system_users += 1;
	0
}

pub fn timer_system_shutdown(es: &mut EngineState) -> u32 {
	let remaining = es.timer_system_users - 1;
	es.timer_system_users = remaining;
	remaining
}

/// What a timer's stop hands the ticks already posted to (the engine's
/// `timer_flush_messages`): the game's context, whose handlers those ticks
/// run and which the engine cannot name. Its flush pumps the posted ticks
/// through the game's event sink; a caller that holds part of the game's
/// state apart from the context while a stop can run may hold the flush
/// back until it has given that part back (the interface's making of the
/// screen's surface). A flush polls the window's queue, which moves the
/// deterministic clock, so one held back must come before anything that
/// reads the clock: a set's start does, which is why the interface resets
/// a timer it then starts through its context, flushing where the stop
/// does (its event sink's `reset_timer` and `set_timer`).
pub trait TimerSink {
	/// `timer_flush_messages` with the graphics object `graphics`.
	fn flush_timer_messages(&mut self, graphics: Option<GraphsyRef>) -> u32;
}

/// The event sink of the static objects' constructors and exit destructors
/// (`EngineState::on_exit`), which have none: they run before jgl's
/// graphics object is made and after the engine's shutdown releases it, so
/// that a timer's stop there flushes nothing through it (and no window's
/// pump takes the game). It takes every event and does nothing; it has no
/// jgl state, which only a pump with a graphics object asks for.
pub struct NoSink;

impl civ3_window::Game for NoSink {
	fn window_event(&mut self, event: &civ3_window::Event) {}
	fn timer(&mut self, id: u32, timer: civ3_window::TimerCallback) {}
	fn state_hash(&mut self, hashed_bytes: &mut u64) -> u64 {
		0
	}
}

impl TimerSink for NoSink {
	fn flush_timer_messages(&mut self, graphics: Option<GraphsyRef>) -> u32 {
		timer_flush_messages(graphics, self)
	}
}

/// The engine's state as a context with no event sink (`NoSink`) and no
/// window, which the static objects' constructors and exit destructors,
/// and a headless interface, make and end surfaces with.
pub struct Statics<'a>(pub &'a mut EngineState);

impl TimerSink for Statics<'_> {
	fn flush_timer_messages(&mut self, graphics: Option<GraphsyRef>) -> u32 {
		timer_flush_messages(graphics, &mut NoSink)
	}
}

impl crate::pcx::SurfaceOwner for Statics<'_> {
	fn es(&mut self) -> &mut EngineState {
		self.0
	}
	fn resize(
		&mut self,
		window: WindowId,
		surface: &mut crate::pcx::Surface,
		width: i32,
		height: i32,
		client: u32,
		bits: u32,
	) -> u32 {
		unreachable!("no static object's surface is a window's")
	}
}

impl EventSink for NoSink {
	fn jgl(&mut self) -> &mut civ3_jgl::state::JglState {
		unreachable!("no graphics object pumps through the static objects' sink")
	}
	fn make_surface(
		&mut self,
		surface: civ3_jgl::surface::EngineSurfaceId,
		width: i32,
		height: i32,
		bits: i32,
		flags: u32,
	) -> u32 {
		unreachable!("no graphics object makes a surface through the static objects' sink")
	}
	fn release_surface(&mut self, surface: civ3_jgl::surface::EngineSurfaceId) -> u32 {
		unreachable!("no graphics object releases a surface through the static objects' sink")
	}
	fn size(&mut self, width: u32, height: u32) -> u32 {
		0
	}
	fn paint(&mut self, area: &mut civ3_jgl::rect::Rect) -> u32 {
		0
	}
	fn hit_test(&mut self, x: i32, y: i32) -> u32 {
		0
	}
	fn key(&mut self, key: u32, down: u32) -> u32 {
		0
	}
	fn character(&mut self, character: u32) -> u32 {
		0
	}
	fn mouse_move(&mut self, x: i32, y: i32) -> u32 {
		0
	}
	fn wheel(&mut self, delta: i32, x: i32, y: i32) -> u32 {
		0
	}
	fn left_down(&mut self, twice: u32, x: i32, y: i32) -> u32 {
		0
	}
	fn left_up(&mut self, x: i32, y: i32) -> u32 {
		0
	}
	fn right_down(&mut self, twice: u32, x: i32, y: i32) -> u32 {
		0
	}
	fn right_up(&mut self, x: i32, y: i32) -> u32 {
		0
	}
	fn activate(&mut self, state: u32, minimized: u32) -> u32 {
		0
	}
	fn timer(&mut self, timer: usize) -> u32 {
		0
	}
	fn network(&mut self) -> u32 {
		0
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_base::layout::OriginalLayout;
	use std::fmt::Write as _;

	/// Verifies timer kinds, flags, and posted events as threaded ticks advance
	/// in deterministic mode. Deterministic mode is process-wide from startup,
	/// so the test re-execs itself with `CIV3R_DETERMINISTIC=1`.
	#[test]
	fn ticks_as_the_cpp_in_deterministic_mode() {
		if !civ3_core::clock::deterministic() {
			let name = "timer::tests::ticks_as_the_cpp_in_deterministic_mode";
			let status = std::process::Command::new(std::env::current_exe().unwrap())
				.args([name, "--exact", "--test-threads=1"])
				.env("CIV3R_DETERMINISTIC", "1")
				.status()
				.unwrap();
			assert!(status.success());
			return;
		}
		let mut o = String::new();
		let callback = Some(TimerCallback::input_tick);
		let mut timers = [
			EngineTimer::new(),
			EngineTimer::new(),
			EngineTimer::new(),
			EngineTimer::new(),
		];
		let [fast, once, slow, slow_once] = &mut timers;
		let set = fast.set(None, &mut NoSink, 1, callback, Word::Integer(1), 10, 5);
		writeln!(o, "set fast: {set}").unwrap();
		let set = once.set_window(
			None,
			&mut NoSink,
			2,
			None,
			Word::Integer(0),
			Word::Integer(0),
			30,
			5,
		);
		writeln!(o, "set once: {set}").unwrap();
		once.callback = callback;
		writeln!(o, "start once: {}", once.start_window(2)).unwrap();
		let set = slow.set(None, &mut NoSink, 3, callback, Word::Integer(2), 60, 5);
		writeln!(o, "set slow: {set}").unwrap();
		slow_once.configure_callback(None, &mut NoSink, callback, Word::Integer(3), 100, 5);
		writeln!(o, "start slow once: {}", slow_once.start_window(4)).unwrap();
		let show = |o: &mut String, when: &str, timers: &[EngineTimer; 4]| {
			write!(o, "{when}:").unwrap();
			for timer in timers {
				write!(
					o,
					" {}/{}/{}",
					u8::from(timer.id != 0),
					timer.flags,
					timer.posted.get()
				)
				.unwrap();
			}
			writeln!(o).unwrap();
		};
		show(&mut o, "started", &timers);
		for _ in 0..4 {
			civ3_core::clock::advance_us(12_000);
			civ3_core::timer::run_due();
			show(&mut o, "advanced", &timers);
			timers[0].posted.set(0);
		}
		let [fast, once, slow, slow_once] = &mut timers;
		fast.stop(None, &mut NoSink);
		once.stop(None, &mut NoSink);
		slow.stop(None, &mut NoSink);
		slow_once.reset(None, &mut NoSink);
		show(&mut o, "stopped", &timers);
		assert_eq!(
			o,
			"set fast: 0\nset once: 7\nstart once: 0\nset slow: 0\nstart slow once: 0\n\
			started: 1/0/0 1/0/0 1/0/0 1/1/0\nadvanced: 1/0/1 1/0/0 1/0/0 1/1/0\n\
			advanced: 1/0/1 1/0/0 1/0/0 1/1/0\nadvanced: 1/0/1 1/0/1 1/0/0 1/1/0\n\
			advanced: 1/0/1 1/0/1 1/0/0 1/1/0\nstopped: 0/0/0 0/0/1 0/0/0 0/0/0\n"
		);
	}

	#[test]
	fn a_copy_posts_apart() {
		let timer = EngineTimer::new();
		timer.posted.set(1);
		let copy = timer.clone();
		copy.posted.set(0);
		assert_eq!((timer.posted.get(), copy.posted.get()), (1, 0));
		assert!(copy.posted.claim() && !copy.posted.claim());
	}

	#[test]
	fn layout() {
		assert_eq!(civ3_base::original_offset!(EngineTimer, "callback"), 0x10);
		assert_eq!(
			civ3_base::original_offset!(EngineTimer, "first_argument"),
			0x1c
		);
		assert_eq!(EngineTimer::LAYOUT.size, 0x30);
		assert_eq!(TimerMethod::region_map_timer.address(), 0x0060_f390);
	}
}

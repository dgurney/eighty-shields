//! The game's one window: its events and their queue, and its painting.
//! The queue keeps the order in which Windows delivers a window's messages:
//! posted events first, then input, then painting, then queued timers'
//! ticks. Each peek and wait takes in the host's events and advances the
//! deterministic mode's virtual clock as PeekMessageA and WaitMessage did.

use std::collections::VecDeque;
use std::sync::{LazyLock, Mutex};

use civ3_core::{
	clock,
	log::{Level, log},
	rounds,
};

use crate::game::Game;
use crate::geometry::{Rect, Size};
use crate::queue::{Callback, Event, Filter, Kind, Queue};
use crate::sdl::automation;
use crate::{display, events, sdl};

#[derive(Default)]
struct Window {
	open: bool,
	visible: bool,
	frame: Rect,
	update: Option<Rect>,
	erase: bool,
	painting: Option<Rect>,
}

struct State {
	window: Window,
	queue: Queue,
	focus: bool,
	activations: VecDeque<bool>,
	last_empty_poll: u64,
}

static STATE: LazyLock<Mutex<State>> = LazyLock::new(|| {
	Mutex::new(State {
		window: Window::default(),
		queue: Queue::default(),
		focus: true,
		activations: VecDeque::new(),
		last_empty_poll: 0,
	})
});

fn deliver(game: &mut dyn Game, event: Event) {
	if !STATE.lock().unwrap().window.open {
		return;
	}
	rounds::game_code_ran();
	game.window_event(&event);
}

fn deliver_activations(game: &mut dyn Game) {
	loop {
		let active = STATE.lock().unwrap().activations.pop_front();
		let Some(active) = active else {
			return;
		};
		deliver(
			game,
			Event {
				active,
				..Event::new(Kind::Activate)
			},
		);
	}
}

fn deliver_size(game: &mut dyn Game, frame: Rect) {
	deliver(
		game,
		Event {
			width: i32::from(frame.width() as i16),
			height: i32::from(frame.height() as i16),
			..Event::new(Kind::Size)
		},
	);
}

// `area` of the window (all of it for none) to be painted, erased first
// where `erase`.
pub(crate) fn invalidate_erasing(area: Option<Rect>, erase: bool) {
	let mut state = STATE.lock().unwrap();
	let window = &mut state.window;
	if !window.open {
		return;
	}
	let full = Rect::sized(0, 0, window.frame.width(), window.frame.height());
	let add = area.map_or(full, |area| area.intersect(full));
	if add.empty() {
		return;
	}
	let update = window.update.map_or(add, |area| area.union(add));
	let erased = window.erase || erase;
	// Refresh loops can invalidate the same bounds every round.
	if window.update != Some(update) || window.erase != erased {
		rounds::effect("window::invalidate");
	}
	window.update = Some(update);
	window.erase = erased;
	sdl::wake();
}

fn post(event: Event) -> bool {
	let mut state = STATE.lock().unwrap();
	if !state.window.open {
		return false;
	}
	state.queue.posted.push_back(event);
	sdl::wake();
	true
}

fn find_event(filter: Filter, remove: bool) -> Option<Event> {
	let result = {
		let mut state = STATE.lock().unwrap();
		let window = &state.window;
		let paint = if window.open && window.visible {
			window.update
		} else {
			None
		};
		state.queue.find(filter, remove, paint, ticks_ms)
	};
	let (event, update_key_state) = result?;
	if update_key_state {
		events::apply_key_state(event);
	}
	Some(event)
}

fn ticks_ms() -> u64 {
	clock::now_us() / 1000
}

fn next_due_ms() -> u64 {
	STATE.lock().unwrap().queue.next_due()
}

fn wait_for_input(game: &mut dyn Game) {
	let hooks = automation::hooks();
	if let Some(hooks) = hooks {
		(hooks.wait_begin)();
	}
	if clock::deterministic() {
		let now = clock::now_us();
		let dues = [
			now + 16_000,
			next_due_ms().saturating_mul(1000),
			civ3_core::timer::next_due_us(),
			civ3_net::next_due_us(),
			hooks.map_or(u64::MAX, |hooks| (hooks.next_due_us)()),
			events::touch_deadline().unwrap_or(u64::MAX),
		];
		let (source, next) = dues
			.into_iter()
			.enumerate()
			.min_by_key(|&(_, due)| due)
			.unwrap();
		let delta = next
			.checked_sub(now)
			.filter(|&delta| delta > 0)
			.unwrap_or(1000);
		clock::advance_us(delta);
		// The source of the wake: the frame, a queued timer, a threaded
		// timer, the network, the script or a touch.
		clock::trace(format_args!("idle {delta} {source}"));
		events::pump(game);
	} else {
		display::present(false);
		let now = ticks_ms();
		let timeout = next_due_ms().saturating_sub(now).min(16);
		if let Some(event) = sdl::wait_event(touch_timeout(timeout) as i32) {
			events::handle(game, event);
			events::pump(game);
		} else {
			events::feed_touch_tick();
		}
	}
	display::present(false);
	if let Some(hooks) = hooks {
		(hooks.wait_end)();
	}
}

// A still finger can become a right click without generating a host event.
fn touch_timeout(maximum: u64) -> u64 {
	events::touch_deadline().map_or(maximum, |due| {
		maximum.min(due.saturating_sub(clock::now_us()).div_ceil(1000))
	})
}

fn pace_empty_poll(game: &mut dyn Game) -> bool {
	const SPIN_US: u64 = 100;
	if clock::deterministic()
		|| clock::now_us().wrapping_sub(STATE.lock().unwrap().last_empty_poll) >= SPIN_US
	{
		return false;
	}
	let Some(event) = sdl::wait_event(1) else {
		return false;
	};
	events::handle(game, event);
	events::pump(game);
	deliver_activations(game);
	true
}

pub fn input_pending() -> bool {
	let state = STATE.lock().unwrap();
	state.queue.input_pending() || !state.activations.is_empty()
}

pub(crate) fn sleep_out(game: &mut dyn Game, until: u32) {
	rounds::sleeping(true);
	if !rounds::game_code_ran_since_take() {
		loop {
			let ahead = until.wrapping_sub(civ3_core::timer::tick_count()) as i32;
			if ahead <= 0 {
				break;
			}
			let ms = touch_timeout(ahead as u64);
			if ms == 0 {
				break;
			}
			if let Some(event) = sdl::wait_event(ms.min(1000) as i32) {
				events::handle(game, event);
				events::pump(game);
				break;
			}
		}
	}
	rounds::sleeping(false);
}

fn close_inner() {
	let mut state = STATE.lock().unwrap();
	state.window.open = false;
	state.queue.clear_timers();
}

// The host's close button or quit: queued for the game's close handler, or
// the process's end without one.
pub fn request_close(game: &mut dyn Game) {
	let handled = {
		let mut state = STATE.lock().unwrap();
		let handled = game.has_close_handler() && state.window.open;
		// SDL can emit a window close and a quit for the same click.
		if handled && state.queue.post_once(Kind::Close) {
			sdl::wake();
		}
		handled
	};
	if !handled {
		exit_from_window();
	}
}

pub(crate) fn exit_from_window() -> ! {
	log(Level::Info, format_args!("window closed; exiting"));
	civ3_core::process::exit(0)
}

pub fn enqueue_input(event: Event) {
	let mut state = STATE.lock().unwrap();
	if state.window.open {
		state.queue.push_input(event);
		sdl::wake();
	}
}

pub fn click_from_touch(x: i32, y: i32, right: bool, double: bool) {
	use crate::input::button;
	events::point_from_touch(x, y);
	let mut state = STATE.lock().unwrap();
	if state.window.open {
		let button = if right { button::RIGHT } else { button::LEFT };
		state.queue.prepend_click(x, y, button, double);
		sdl::wake();
	}
}

pub fn post_character(event: Event) {
	// TranslateMessage posts the character without updating key state.
	STATE.lock().unwrap().queue.posted.push_back(event);
}

pub fn post_display_change() {
	let mut state = STATE.lock().unwrap();
	if state.window.open && state.queue.post_once(Kind::DisplayChange) {
		sdl::wake();
	}
}

// The window's place on the screen, and while a paint is handled the area
// painted, in its coordinates; none where there is no window.
pub fn placement() -> Option<(Rect, Option<Rect>)> {
	let state = STATE.lock().unwrap();
	state
		.window
		.open
		.then_some((state.window.frame, state.window.painting))
}

// The game surface in these rectangles still belongs to the previous
// frame until the paint event has made its copy to the display.
pub fn pending_paint() -> Option<Rect> {
	let state = STATE.lock().unwrap();
	let window = &state.window;
	window
		.update
		.into_iter()
		.chain(window.painting)
		.reduce(Rect::union)
}

// Its place on the screen; none where there is no window.
pub fn bounds() -> Option<Rect> {
	placement().map(|(frame, _)| frame)
}

// A queued timer: periodic, on the window's thread, its tick the queue's
// lowest priority event, which a pump that looks for it gets once nothing
// posted, no input and no painting is ahead of it. The next is due its
// interval (at least 10 ms) after. Started again for the same callback
// user, it keeps its id, with the new interval.
pub fn start_queued_timer(interval: u32, callback: Callback) -> u32 {
	rounds::effect("timer::start");
	let mut state = STATE.lock().unwrap();
	let (id, new) = state.queue.start_timer(interval, callback, ticks_ms());
	clock::trace(format_args!("queued timer start {id} {interval}"));
	if new {
		sdl::wake();
	}
	id
}

// False where there is no such timer.
pub fn cancel_queued_timer(id: u32) -> bool {
	rounds::effect("timer::cancel");
	clock::trace(format_args!("queued timer cancel {id}"));
	STATE.lock().unwrap().queue.cancel_timer(id)
}

// What open made: the window's size, the screen's.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Opened {
	pub width: i32,
	pub height: i32,
}

// The window made at the screen's top left over all of it, hidden, which
// gives the game its size before this returns.
pub fn open(game: &mut dyn Game, title: &[u8]) -> Opened {
	display::init();
	let mode = display::current_mode();
	let size = Size {
		width: mode.width,
		height: mode.height,
	};
	let frame = size.rect();
	STATE.lock().unwrap().window = Window {
		open: true,
		frame,
		..Window::default()
	};
	let title = civ3_io::cp1252::to_utf8(title);
	log(
		Level::Info,
		format_args!("window '{title}', {}x{}", size.width, size.height),
	);
	display::set_title(&title);
	if !clock::watching() {
		events::sync_lock_keys();
	}
	deliver_size(game, frame);
	Opened {
		width: size.width as i32,
		height: size.height as i32,
	}
}

// The window gone, and its queued timers with it.
pub fn close() {
	rounds::effect("window::close");
	if bounds().is_some() {
		close_inner();
	}
}

// The window shown and activated; whether it was visible before.
pub fn show(game: &mut dyn Game) -> bool {
	rounds::effect("window::show");
	{
		let mut state = STATE.lock().unwrap();
		if !state.window.open {
			return false;
		}
		if std::mem::replace(&mut state.window.visible, true) {
			return true;
		}
	}
	display::show();
	deliver(
		game,
		Event {
			active: true,
			..Event::new(Kind::Activate)
		},
	);
	invalidate_erasing(None, true);
	false
}

// The window moved and sized, in screen coordinates; the game gets the size
// where it changed. False where there is no window.
pub fn set_bounds(game: &mut dyn Game, bounds: Rect) -> bool {
	rounds::effect("window::set_bounds");
	let previous = {
		let mut state = STATE.lock().unwrap();
		if !state.window.open {
			return false;
		}
		std::mem::replace(&mut state.window.frame, bounds)
	};
	let sized = (bounds.width(), bounds.height()) != (previous.width(), previous.height());
	log(
		Level::Debug,
		format_args!(
			"window at {},{} {}x{}",
			bounds.left,
			bounds.top,
			bounds.width(),
			bounds.height()
		),
	);
	if sized {
		deliver_size(game, bounds);
	}
	if sized || (bounds.left, bounds.top) != (previous.left, previous.top) {
		invalidate_erasing(None, true);
	}
	true
}

// `area` of the window (all of it for none) to be painted, not erased.
pub fn invalidate(area: Option<Rect>) {
	invalidate_erasing(area, false);
}

// The pointer in the window's coordinates, after the host's events are taken
// in.
pub fn pointer(game: &mut dyn Game) -> (i32, i32) {
	events::pump(game);
	let (x, y) = events::screen_pointer();
	bounds().map_or((x, y), |frame| {
		(x.wrapping_sub(frame.left), y.wrapping_sub(frame.top))
	})
}

// Whether the window has the focus.
pub fn has_focus() -> bool {
	let state = STATE.lock().unwrap();
	state.focus && state.window.open
}

pub fn apply_focus_mute() {
	civ3_audio::set_focus_muted(!has_focus() && civ3_io::config::current().mute_on_focus_loss);
}

pub fn update_focus(gained: bool) -> bool {
	let mut state = STATE.lock().unwrap();
	std::mem::replace(&mut state.focus, gained) != gained
}

pub fn post_activation(active: bool) {
	STATE.lock().unwrap().activations.push_back(active);
}

// A pointer query or a poll for just timers or paint can run inside
// a control's redraw, while its list of items is still being built.
fn refresh_phone(game: &mut dyn Game) {
	if let Some(device) = display::phone_device() {
		game.phone_frame(device);
	}
}

// The next event that `filter` takes, off the queue where `remove`. Each
// peek takes in the host's events and presents what changed; one that finds
// nothing advances the virtual clock.
pub fn peek(game: &mut dyn Game, filter: Filter, remove: bool) -> Option<Event> {
	if filter == Filter::ANY {
		refresh_phone(game);
	}
	events::pump(game);
	deliver_activations(game);
	display::present(false);
	let input = filter.has(Kind::KeyDown) || filter.has(Kind::ButtonDown);
	let event = find_event(filter, remove).or_else(|| {
		if input && pace_empty_poll(game) {
			find_event(filter, remove)
		} else {
			None
		}
	});
	if event.is_none() {
		if input {
			if let Some(hooks) = automation::hooks() {
				(hooks.polled)();
			}
			STATE.lock().unwrap().last_empty_poll = clock::now_us();
		}
		// Empty polls still pay the virtual time a loop needs for timers.
		clock::advance_us(100);
		clock::trace(format_args!("poll {filter:?} {remove}"));
	} else if let Some(event) = &event {
		clock::trace(format_args!("peek {:?} {remove}", event.kind));
	}
	event
}

// Waits until the queue has an event.
pub fn wait(game: &mut dyn Game) -> bool {
	loop {
		refresh_phone(game);
		events::pump(game);
		if !STATE.lock().unwrap().activations.is_empty() {
			deliver_activations(game);
			return true;
		}
		if find_event(Filter::ANY, false).is_some() {
			return true;
		}
		wait_for_input(game);
	}
}

// The event handled: a queued timer's tick by the game's timer, a close by
// its close handler, a display change by nothing, the others by the
// window's handler.
pub fn dispatch(game: &mut dyn Game, event: &Event) {
	let event = *event;
	match event.kind {
		Kind::Scheduled => {
			rounds::game_code_ran();
			game.timer(event.timer_id, event.timer);
		}
		Kind::Close => {
			if !STATE.lock().unwrap().window.open {
				return;
			}
			rounds::game_code_ran();
			if !game.has_close_handler() {
				close_inner();
			} else if !game.close() {
				exit_from_window();
			}
		}
		Kind::DisplayChange => {
			if bounds().is_some() {
				rounds::game_code_ran();
			}
		}
		Kind::Paint => {
			let (paint, erase) = {
				let mut state = STATE.lock().unwrap();
				let window = &mut state.window;
				if !window.open {
					return;
				}
				let update = window.update.take();
				let paint = update.unwrap_or_default();
				let erase = std::mem::take(&mut window.erase).then(|| {
					let frame = window.frame;
					let r =
						update.unwrap_or_else(|| Rect::sized(0, 0, frame.width(), frame.height()));
					Rect::sized(
						r.left + frame.left,
						r.top + frame.top,
						r.width(),
						r.height(),
					)
				});
				window.painting = Some(paint);
				(paint, erase)
			};
			if let Some(erase) = erase {
				display::erase(erase);
			}
			deliver(
				game,
				Event {
					area: paint,
					..Event::new(Kind::Paint)
				},
			);
			STATE.lock().unwrap().window.painting = None;
		}
		_ => deliver(game, event),
	}
}

// Events the game posts to its own window: a key's press, and an engine
// timer's tick. False where there is no window. Of any thread.
pub fn post_key_down(key: u32) -> bool {
	rounds::effect("window::post_key_down");
	post(Event {
		key,
		..Event::new(Kind::KeyDown)
	})
}

pub fn post_timer_tick(tick_object: usize) -> bool {
	rounds::effect("window::post_timer_tick");
	post(Event {
		tick_object,
		..Event::new(Kind::TimerTick)
	})
}

use std::collections::VecDeque;
use std::sync::{LazyLock, Mutex};

use civ3_core::{
	clock,
	log::{Level, log},
};

use crate::bridge::ffi;
use crate::geometry::{Rect, Size};
use crate::queue::{Callback, Event, Filter, Kind, Queue};
use crate::sdl::automation;
use crate::{display, events, rounds, sdl};

#[derive(Default)]
struct Window {
	open: bool,
	visible: bool,
	frame: Rect,
	update: Option<Rect>,
	erase: bool,
	painting: Option<Rect>,
	handler: usize,
}

struct State {
	window: Window,
	queue: Queue,
	focus: bool,
	close_handler: usize,
	activations: VecDeque<bool>,
	last_empty_poll: u64,
}

static STATE: LazyLock<Mutex<State>> = LazyLock::new(|| {
	Mutex::new(State {
		window: Window::default(),
		queue: Queue::default(),
		focus: true,
		close_handler: 0,
		activations: VecDeque::new(),
		last_empty_poll: 0,
	})
});

fn deliver(event: Event) {
	let handler = {
		let state = STATE.lock().unwrap();
		if !state.window.open {
			return;
		}
		state.window.handler
	};
	if handler != 0 {
		rounds::game_code_ran();
		ffi::deliver(handler, &event.into());
	}
}

fn deliver_activations() {
	loop {
		let active = STATE.lock().unwrap().activations.pop_front();
		let Some(active) = active else {
			return;
		};
		deliver(Event {
			active,
			..Event::new(Kind::Activate)
		});
	}
}

fn deliver_size(frame: Rect) {
	deliver(Event {
		width: i32::from(frame.width() as i16),
		height: i32::from(frame.height() as i16),
		..Event::new(Kind::Size)
	});
}

pub fn invalidate(area: Option<Rect>, erase: bool) {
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
		rounds::effect(c"window::invalidate");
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

fn wait_for_input() {
	let hooks = automation::hooks();
	if let Some(hooks) = hooks {
		(hooks.wait_begin)();
	}
	if clock::deterministic() {
		let now = clock::now_us();
		let next = [
			now + 16_000,
			next_due_ms().saturating_mul(1000),
			ffi::next_threaded_due(),
			ffi::next_net_due(),
			hooks.map_or(u64::MAX, |hooks| (hooks.next_due_us)()),
			events::touch_deadline().unwrap_or(u64::MAX),
		]
		.into_iter()
		.min()
		.unwrap();
		clock::advance_us(
			next.checked_sub(now)
				.filter(|&delta| delta > 0)
				.unwrap_or(1000),
		);
		events::pump();
	} else {
		display::present(false);
		let now = ticks_ms();
		let timeout = next_due_ms().saturating_sub(now).min(16);
		if let Some(event) = sdl::wait_event(touch_timeout(timeout) as i32) {
			events::handle(event);
			events::pump();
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

fn pace_empty_poll() -> bool {
	const SPIN_US: u64 = 100;
	if clock::deterministic()
		|| clock::now_us().wrapping_sub(STATE.lock().unwrap().last_empty_poll) >= SPIN_US
	{
		return false;
	}
	let Some(event) = sdl::wait_event(1) else {
		return false;
	};
	events::handle(event);
	events::pump();
	deliver_activations();
	true
}

pub fn input_pending() -> bool {
	let state = STATE.lock().unwrap();
	state.queue.input_pending() || !state.activations.is_empty()
}

pub fn sleep_out(until: u32) {
	rounds::sleeping(true);
	if !rounds::game_code_ran_since_take() {
		loop {
			let ahead = until.wrapping_sub(ffi::native_tick_count()) as i32;
			if ahead <= 0 {
				break;
			}
			let ms = touch_timeout(ahead as u64);
			if ms == 0 {
				break;
			}
			if let Some(event) = sdl::wait_event(ms.min(1000) as i32) {
				events::handle(event);
				events::pump();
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

pub fn request_close() {
	let handled = {
		let mut state = STATE.lock().unwrap();
		let handled = state.close_handler != 0 && state.window.open;
		// SDL can emit a window close and a quit for the same click.
		if handled && state.queue.post_once(Kind::Close) {
			sdl::wake();
		}
		handled
	};
	if !handled {
		ffi::exit_from_window();
	}
}

pub fn enqueue_input(event: Event) {
	let mut state = STATE.lock().unwrap();
	if state.window.open {
		state.queue.push_input(event);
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

pub fn set_close_handler(handler: usize) {
	STATE.lock().unwrap().close_handler = handler;
}

pub fn placement() -> Option<(Rect, Option<Rect>)> {
	let state = STATE.lock().unwrap();
	state
		.window
		.open
		.then_some((state.window.frame, state.window.painting))
}

pub fn bounds() -> Option<Rect> {
	placement().map(|(frame, _)| frame)
}

pub fn start_queued_timer(interval: u32, callback: Callback) -> u32 {
	let mut state = STATE.lock().unwrap();
	let (id, new) = state.queue.start_timer(interval, callback, ticks_ms());
	if new {
		sdl::wake();
	}
	id
}

pub fn cancel_queued_timer(id: u32) -> bool {
	STATE.lock().unwrap().queue.cancel_timer(id)
}

pub fn open(title: &[u8], handler: usize) -> Size {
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
		handler,
		..Window::default()
	};
	log(
		Level::Info,
		format_args!(
			"window '{}', {}x{}",
			String::from_utf8_lossy(title),
			size.width,
			size.height
		),
	);
	display::set_title(title);
	if !clock::watching() {
		events::sync_lock_keys();
	}
	deliver_size(frame);
	size
}

pub fn close() {
	rounds::effect(c"window::close");
	if bounds().is_some() {
		close_inner();
	}
}

pub fn show() -> bool {
	rounds::effect(c"window::show");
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
	deliver(Event {
		active: true,
		..Event::new(Kind::Activate)
	});
	invalidate(None, true);
	false
}

pub fn set_bounds(bounds: Rect) -> bool {
	rounds::effect(c"window::set_bounds");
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
		deliver_size(bounds);
	}
	if sized || (bounds.left, bounds.top) != (previous.left, previous.top) {
		invalidate(None, true);
	}
	true
}

pub fn pointer() -> (i32, i32) {
	events::pump();
	let (x, y) = events::screen_pointer();
	bounds().map_or((x, y), |frame| {
		(x.wrapping_sub(frame.left), y.wrapping_sub(frame.top))
	})
}

pub fn has_focus() -> bool {
	let state = STATE.lock().unwrap();
	state.focus && state.window.open
}

pub fn update_focus(gained: bool) -> bool {
	let mut state = STATE.lock().unwrap();
	std::mem::replace(&mut state.focus, gained) != gained
}

pub fn post_activation(active: bool) {
	STATE.lock().unwrap().activations.push_back(active);
}

pub fn peek(filter: Filter, remove: bool) -> Option<Event> {
	events::pump();
	deliver_activations();
	display::present(false);
	let input = filter.has(Kind::KeyDown) || filter.has(Kind::ButtonDown);
	let event = find_event(filter, remove).or_else(|| {
		if input && pace_empty_poll() {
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
	}
	event
}

pub fn wait() -> bool {
	loop {
		events::pump();
		if !STATE.lock().unwrap().activations.is_empty() {
			deliver_activations();
			return true;
		}
		if find_event(Filter::ANY, false).is_some() {
			return true;
		}
		wait_for_input();
	}
}

pub fn dispatch(event: Event) {
	match event.kind {
		Kind::Scheduled => {
			rounds::game_code_ran();
			ffi::timer_tick(event.timer.tick, event.timer_id, event.timer.user);
		}
		Kind::Close => {
			let handler = {
				let state = STATE.lock().unwrap();
				if !state.window.open {
					return;
				}
				state.close_handler
			};
			rounds::game_code_ran();
			if handler == 0 {
				close_inner();
			} else if !ffi::run_close_handler(handler) {
				ffi::exit_from_window();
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
			deliver(Event {
				area: paint,
				..Event::new(Kind::Paint)
			});
			STATE.lock().unwrap().window.painting = None;
		}
		_ => deliver(event),
	}
}

pub fn post_key_down(key: u32) -> bool {
	rounds::effect(c"window::post_key_down");
	post(Event {
		key,
		..Event::new(Kind::KeyDown)
	})
}

pub fn post_timer_tick(tick_object: usize) -> bool {
	rounds::effect(c"window::post_timer_tick");
	post(Event {
		tick_object,
		..Event::new(Kind::TimerTick)
	})
}

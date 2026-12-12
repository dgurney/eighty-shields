//! The game's clocks (timeGetTime, QueryPerformanceCounter, GetLocalTime),
//! Sleep, the waits in place of the original's clock spins, and the
//! threaded timers (the multimedia timer's), which run on threads of their
//! own, or in browsers and deterministic mode on the window's thread as it
//! takes in the host's events.

use std::collections::BTreeMap;
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering::SeqCst};
use std::sync::{Arc, LazyLock, Mutex};
use std::thread;
use std::time::{Duration, Instant};

use crate::clock::{self, Calendar};
use crate::log::{Level, fatal, log};
use crate::rounds;
use crate::thread as host_thread;

// The performance counter's ticks a second.
pub const FREQUENCY: i64 = 10_000_000;
// Windows tick counters start at boot. Some callers use zero to mean unset.
const TICK_BASE: u64 = 1_000_000;

pub(crate) fn ticks_ms() -> u64 {
	clock::now_us() / 1_000
}

fn tick_at(now_ms: u64) -> u32 {
	(now_ms.wrapping_add(TICK_BASE)) as u32
}

// milliseconds() without a clock query, which the platform's own pacing reads.
pub fn tick_count() -> u32 {
	tick_at(ticks_ms())
}

// timeGetTime: each query moves the virtual clock on by a step.
pub fn milliseconds() -> u32 {
	clock::on_query();
	let value = tick_count();
	clock::trace(format_args!("ms {value}"));
	rounds::reading(value);
	value
}

#[derive(Default)]
struct Counter(AtomicU64);

impl Counter {
	fn read(&self, now_ns: u64) -> i64 {
		let time = now_ns / 100 + FREQUENCY as u64 * 3_600;
		// JGL uses this count as a palette serial number. Consecutive changes
		// reading the same count leave the previous palette's colours cached.
		let mut last = self.0.load(SeqCst);
		loop {
			let value = time.max(last + 1);
			match self.0.compare_exchange_weak(last, value, SeqCst, SeqCst) {
				Ok(_) => return value as i64,
				Err(observed) => last = observed,
			}
		}
	}
}

pub fn frequency() -> i64 {
	FREQUENCY
}

// QueryPerformanceCounter, which never reads the same count twice.
pub fn counter() -> i64 {
	static LAST: Counter = Counter(AtomicU64::new(0));
	clock::on_query();
	let value = LAST.read(clock::now_ns());
	clock::trace(format_args!("counter"));
	rounds::untimed_reading();
	value
}

// GetLocalTime.
pub fn local_time() -> Calendar {
	let time = clock::calendar(true);
	clock::trace(format_args!("local time"));
	rounds::untimed_reading();
	time
}

// The original's Sleep, nothing else: a wait that the original does not make
// is wait_until's.
pub fn sleep(ms: u32) {
	rounds::effect("timer::sleep");
	if clock::deterministic() {
		clock::advance_us(if ms == 0 { 100 } else { u64::from(ms) * 1_000 });
		clock::trace(format_args!("sleep {ms}"));
	} else if ms == 0 && !cfg!(target_os = "emscripten") {
		thread::yield_now();
	} else {
		clock::sleep(Duration::from_millis(u64::from(ms)));
	}
}

// Proof token that a cycle of the original's code calls nothing but the
// clock and writes no memory. It carries the address of the cycle's first
// block. Only the game's table of proven spins makes them, each proved
// against the original's control flow; the long name keeps a search for
// them short.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Spin {
	address: u32,
}

impl Spin {
	pub const fn proven_at(address: u32) -> Self {
		Self { address }
	}

	pub const fn address(self) -> u32 {
		self.address
	}
}

fn wait_deadline(now_us: u64, due: u32) -> Result<u64, u32> {
	let now_ms = now_us / 1_000;
	let now = tick_at(now_ms);
	let ahead = due.wrapping_sub(now) as i32;
	if ahead > 0 {
		Ok((now_ms + ahead as u64) * 1_000)
	} else {
		Err(now)
	}
}

// Where the original spins on the cycle `spin` until milliseconds() reads
// `due` (compared by wrap-safe difference): a wait in its place, after the
// caller's own test of the time failed. It may return at any time, and the
// caller tests the original's condition again; it does nothing the game can
// see. In real time it sleeps until the clock reads `due`. In deterministic
// mode it moves the virtual clock on by what the spin's queries before its
// last would have, so that the caller's next query reads what the original's
// last one does; there a `due` not ahead of the clock is fatal, as it is not
// the condition's. CIV3R_WAITS=spin makes it return at once.
pub fn wait_until(spin: Spin, due: u32) {
	static SPIN: LazyLock<bool> = LazyLock::new(|| {
		let spin = std::env::var_os("CIV3R_WAITS").is_some_and(|value| value == "spin");
		if spin {
			log(
				Level::Info,
				format_args!(
					"CIV3R_WAITS=spin: the waits in place of the original's spins return at once"
				),
			);
		}
		spin
	});
	if *SPIN {
		return;
	}
	let address = spin.address();
	let now_us = clock::now_us();
	match (clock::deterministic(), wait_deadline(now_us, due)) {
		(true, Ok(due_us)) => {
			clock::skip_queries_until_us(due_us);
			clock::trace(format_args!("wait {address:#x} {due}"));
		}
		(true, Err(now)) => fatal(format_args!(
			"clock wait {address:#x}: wait_until: the due {due:08x} is not ahead of the clock's {now:08x}"
		)),
		(false, Ok(due_us)) => clock::sleep(Duration::from_micros(due_us - now_us)),
		(false, Err(_)) => {}
	}
}

// Browsers have just the window thread, with a real clock.
fn on_window_thread() -> bool {
	cfg!(target_os = "emscripten") || clock::deterministic()
}

static TIMERS: LazyLock<Arc<Timers>> = LazyLock::new(Timers::new);

// A threaded timer started: its id, or 0 where none could be made. `tick`
// runs on a worker in native real time, so it reaches the game only by
// posting to the window's queue. In browsers and deterministic mode the
// window thread runs it on the first event pump after it falls due.
pub fn start_threaded(
	interval: u32,
	periodic: bool,
	tick: impl Fn(u32) + Send + Sync + 'static,
) -> u32 {
	rounds::effect("timer::start");
	let id = TIMERS.start(
		interval,
		periodic,
		on_window_thread().then(clock::now_us),
		move |id| {
			rounds::game_code_ran();
			clock::trace(format_args!("timer {id}"));
			tick(id);
		},
	);
	clock::trace(format_args!("timer start {id} {interval} {periodic}"));
	id
}

// False where there is no such timer (one that ran once is gone).
pub fn cancel_threaded(id: u32) -> bool {
	rounds::effect("timer::cancel");
	clock::trace(format_args!("timer cancel {id}"));
	TIMERS.cancel(id)
}

// The window's thread, as it takes in the host's events: the threaded
// timers due, in deterministic mode and browsers.
pub fn run_due() {
	if on_window_thread() {
		TIMERS.run_due(clock::now_us);
	}
}

// When the next threaded timer is due, u64::MAX if none.
pub fn next_due_us() -> u64 {
	TIMERS.next_due_us()
}

struct Timer {
	id: u32,
	period: Duration,
	periodic: bool,
	cancelled: AtomicBool,
	tick: Box<dyn Fn(u32) + Send + Sync>,
}

struct Entry {
	timer: Arc<Timer>,
	due_us: u64,
}

struct Entries {
	next_id: u32,
	timers: BTreeMap<u32, Entry>,
}

pub(crate) struct Timers(Mutex<Entries>);

impl Timers {
	pub(crate) fn new() -> Arc<Self> {
		Arc::new(Self(Mutex::new(Entries {
			next_id: 1,
			timers: BTreeMap::new(),
		})))
	}

	// A timer with a start time is driven by the event pump. Others own
	// a worker, with the same stack budget as the game thread.
	pub(crate) fn start(
		self: &Arc<Self>,
		delay_ms: u32,
		periodic: bool,
		pump_now_us: Option<u64>,
		tick: impl Fn(u32) + Send + Sync + 'static,
	) -> u32 {
		let period = Duration::from_millis(u64::from(delay_ms.max(1)));
		let timer = {
			let mut entries = self.0.lock().unwrap();
			let id = entries.next_id;
			entries.next_id = id.wrapping_add(1);
			let timer = Arc::new(Timer {
				id,
				period,
				periodic,
				cancelled: AtomicBool::new(false),
				tick: Box::new(tick),
			});
			let due_us = pump_now_us.map_or(0, |time| time + period.as_micros() as u64);
			entries.timers.insert(
				id,
				Entry {
					timer: Arc::clone(&timer),
					due_us,
				},
			);
			timer
		};
		let id = timer.id;
		if pump_now_us.is_none() {
			let timers = Arc::clone(self);
			host_thread::start(8 << 20, move || timers.worker(&timer));
		}
		id
	}

	fn worker(&self, timer: &Timer) {
		host_thread::attach_thread_id();
		let mut next = Instant::now();
		loop {
			next += timer.period;
			if let Some(delay) = next.checked_duration_since(Instant::now()) {
				thread::sleep(delay);
			}
			if timer.cancelled.load(SeqCst) {
				break;
			}
			(timer.tick)(timer.id);
			if !timer.periodic || timer.cancelled.load(SeqCst) {
				break;
			}
		}
		if !timer.periodic {
			// A one-shot is no longer cancellable once its callback returns.
			self.0.lock().unwrap().timers.remove(&timer.id);
		}
		host_thread::detach_thread_id();
	}

	pub(crate) fn cancel(&self, id: u32) -> bool {
		let mut entries = self.0.lock().unwrap();
		let Some(entry) = entries.timers.remove(&id) else {
			return false;
		};
		entry.timer.cancelled.store(true, SeqCst);
		true
	}

	fn take_due(&self, now_us: u64) -> Option<Arc<Timer>> {
		let mut entries = self.0.lock().unwrap();
		// BTreeMap iteration breaks ties in timer ID order.
		let (&id, entry) = entries
			.timers
			.iter_mut()
			.filter(|(_, entry)| entry.due_us <= now_us)
			.min_by_key(|(_, entry)| entry.due_us)?;
		if entry.timer.periodic {
			entry.due_us += entry.timer.period.as_micros() as u64;
			Some(Arc::clone(&entry.timer))
		} else {
			entries.timers.remove(&id).map(|entry| entry.timer)
		}
	}

	pub(crate) fn run_due(&self, now_us: impl Fn() -> u64) {
		while let Some(timer) = self.take_due(now_us()) {
			// Callbacks may start or cancel timers.
			(timer.tick)(timer.id);
		}
	}

	pub(crate) fn next_due_us(&self) -> u64 {
		self.0
			.lock()
			.unwrap()
			.timers
			.values()
			.map(|entry| entry.due_us)
			.min()
			.unwrap_or(u64::MAX)
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use std::sync::mpsc;

	#[test]
	fn performance_counter_increases_across_equal_or_older_reads() {
		let counter = Counter::default();
		let first = counter.read(1_234);
		assert_eq!(counter.read(1_234), first + 1);
		assert_eq!(counter.read(0), first + 2);
		assert_eq!(counter.read(2_000), first + 8);
	}

	#[test]
	fn wait_deadline_handles_tick_wraparound() {
		let now_us = (u64::from(u32::MAX) - TICK_BASE) * 1_000 + 542;
		assert_eq!(wait_deadline(now_us, u32::MAX), Err(u32::MAX));
		assert_eq!(wait_deadline(now_us, 0), Ok(now_us + 458));
		assert_eq!(wait_deadline(now_us, u32::MAX - 1), Err(u32::MAX));
	}

	#[test]
	fn virtual_timers_fire_in_deadline_and_id_order() {
		let timers = Timers::new();
		let (send, receive) = mpsc::channel();
		let periodic = send.clone();
		let first = timers.start(0, true, Some(0), move |id| periodic.send(id).unwrap());
		let second = timers.start(1, false, Some(0), move |id| send.send(id).unwrap());
		assert_eq!(timers.next_due_us(), 1_000);
		timers.run_due(|| 999);
		assert!(receive.try_recv().is_err());
		timers.run_due(|| 2_500);
		assert_eq!(
			receive.try_iter().collect::<Vec<_>>(),
			[first, second, first]
		);
		assert_eq!(timers.next_due_us(), 3_000);
		assert!(!timers.cancel(second));
		assert!(timers.cancel(first));
		assert_eq!(timers.next_due_us(), u64::MAX);
	}

	#[test]
	fn realtime_timer_runs_on_an_attached_worker() {
		let timers = Timers::new();
		let (send, receive) = mpsc::channel();
		let id = timers.start(1, false, None, move |id| {
			send.send((id, host_thread::current_thread_id())).unwrap();
		});
		let (fired, thread_id) = receive.recv_timeout(Duration::from_secs(5)).unwrap();
		assert_eq!(fired, id);
		assert_ne!(thread_id, 0);
		assert_ne!(thread_id, host_thread::current_thread_id());
	}
}

use std::cell::{Cell, RefCell};
use std::ffi::CStr;
use std::sync::LazyLock;
use std::sync::atomic::{
	AtomicBool, AtomicU64, AtomicUsize,
	Ordering::{Relaxed, SeqCst},
};
use std::time::{Duration, Instant};

use civ3_core::{
	clock,
	log::{Level, fatal, log},
};

use crate::bridge::{self, ffi};
use crate::round_logic::{Seen, dropped, slot_end, slot_us, would_sleep};
use crate::{sdl, window};

#[derive(Default)]
struct Round {
	seen: Seen,
	token: u32,
	invocation: u64,
	game_code_runs: u64,
}

#[derive(Clone, Copy)]
struct Snapshot {
	token: u32,
	invocation: u64,
	until: u32,
	memory: u64,
	screen: u64,
	effects: u64,
}

#[derive(Default)]
struct Accounting {
	armed: u64,
	compared: u64,
	hash_us: u64,
	hashed_bytes: u64,
}

thread_local! {
	static ROUND: RefCell<Round> = RefCell::default();
	static ARMED: Cell<Option<Snapshot>> = const { Cell::new(None) };
	static SLOT_END: Cell<u64> = const { Cell::new(0) };
	static SEQUENCE: Cell<u64> = const { Cell::new(0) };
	static ACCOUNTING: RefCell<Accounting> = RefCell::default();
}

static GAME_CODE_RUNS: AtomicU64 = AtomicU64::new(0);
static EFFECTS: AtomicU64 = AtomicU64::new(0);
static LAST_EFFECT: AtomicUsize = AtomicUsize::new(0);
static SLEEPING: AtomicBool = AtomicBool::new(false);
static LOG_ROUNDS: LazyLock<bool> =
	LazyLock::new(|| std::env::var_os("CIV3R_ROUNDS_LOG").is_some());
static SPIN: LazyLock<bool> = LazyLock::new(|| {
	let spin = std::env::var_os("CIV3R_WAITS").is_some_and(|value| value == "spin");
	if spin {
		log(
			Level::Info,
			format_args!("CIV3R_WAITS=spin: the frame waits return at once"),
		);
	}
	spin
});

pub fn reading(ms: u32) {
	ROUND.with_borrow_mut(|round| {
		if round.seen.readings == 0 {
			round.seen.first = ms;
		}
		round.seen.readings = round.seen.readings.wrapping_add(1);
		round.seen.last = ms;
	});
}

pub fn untimed_reading() {
	ROUND.with_borrow_mut(|round| round.seen.untimed = true);
}

pub fn game_code_ran() {
	GAME_CODE_RUNS.fetch_add(1, SeqCst);
	// A timer callback can change the state the next round observes.
	if SLEEPING.load(SeqCst) {
		sdl::wake();
	}
}

pub fn effect(what: &'static CStr) {
	effect_address(what.as_ptr() as usize);
}
pub fn effect_address(what: usize) {
	LAST_EFFECT.store(what, Relaxed);
	EFFECTS.fetch_add(1, Relaxed);
}
pub fn effects() -> u64 {
	EFFECTS.load(Relaxed)
}
pub fn last_effect_address() -> usize {
	let last = LAST_EFFECT.load(Relaxed);
	if last == 0 {
		c"".as_ptr() as usize
	} else {
		last
	}
}

pub fn take(token: u32, invocation: u64) -> Seen {
	ROUND.with_borrow_mut(|round| {
		let runs = GAME_CODE_RUNS.load(Relaxed);
		let seen = Seen {
			same_loop: round.token == token && round.invocation == invocation,
			game_code_ran: runs != round.game_code_runs,
			..round.seen
		};
		*round = Round {
			token,
			invocation,
			game_code_runs: runs,
			seen: Seen::default(),
		};
		seen
	})
}

pub fn sleeping(on: bool) {
	SLEEPING.store(on, SeqCst);
}
pub fn game_code_ran_since_take() -> bool {
	GAME_CODE_RUNS.load(SeqCst) != ROUND.with_borrow(|round| round.game_code_runs)
}

pub fn begin_loop() -> u64 {
	let sequence = SEQUENCE.get().wrapping_add(1);
	SEQUENCE.set(sequence);
	sequence
}

fn verify(seen: Seen, token: u32, invocation: u64, sleep_until: Option<u32>) {
	let compare = ARMED.get().filter(|previous| {
		previous.token == token
			&& previous.invocation == invocation
			&& dropped(seen, previous.until)
	});
	if compare.is_none() && sleep_until.is_none() {
		ARMED.set(None);
		return;
	}
	ACCOUNTING.with_borrow_mut(|counts| {
		let start = Instant::now();
		let memory = ffi::native_memory_hash(&mut counts.hashed_bytes);
		let screen = crate::display::screen_digest();
		counts.hash_us += start.elapsed().as_micros() as u64;
		if let Some(previous) = compare {
			let memory_changed = previous.memory != memory;
			let screen_changed = previous.screen != screen;
			let effects_changed = previous.effects != effects();
			if memory_changed || screen_changed || effects_changed {
				let memory = if memory_changed { " game memory" } else { "" };
				let screen = if screen_changed { " the screen" } else { "" };
				let effects = if effects_changed {
					format!(" the effects (the last: {})", bridge::last_effect().to_string_lossy())
				} else { String::new() };
				let until = previous.until;
				fatal(format_args!("frame wait {token:#x}: frame_wait: a round before {until:08x} of the cycle at {token:08x} changed{memory}{screen}{effects}, which real time would drop"));
			}
			counts.compared += 1;
			if *LOG_ROUNDS {
				log(Level::Info, format_args!("frame_wait {token:08x}: round compared ({} compared, {} armed, {} us hashing {} MiB)",
					counts.compared, counts.armed, counts.hash_us, counts.hashed_bytes >> 20));
			}
		}
		ARMED.set(sleep_until.map(|until| Snapshot { token, invocation, until, memory, screen, effects: effects() }));
		if let Some(until) = sleep_until {
			counts.armed += 1;
			if *LOG_ROUNDS {
				log(Level::Info, format_args!("frame_wait {token:08x}: armed until {until:08x} at {:08x} ({} armed)", seen.last, counts.armed));
			}
		}
	});
}

pub fn frame_wait(token: u32, invocation: u64, still: &ffi::StillCall) {
	let seen = take(token, invocation);
	let deterministic = clock::deterministic();
	if *SPIN && !deterministic {
		return;
	}
	let now = ffi::native_tick_count();
	let mut until = 0;
	let deadline =
		(seen.readings != 0 && ffi::still_at(still, seen.first, &mut until)).then_some(until);
	let sleep_until =
		deadline.filter(|_| would_sleep(seen, deadline, now, window::input_pending()));
	if deterministic {
		verify(seen, token, invocation, sleep_until);
	} else if let Some(until) = sleep_until {
		window::sleep_out(until);
		SLOT_END.set(clock::now_us());
	} else {
		let now = clock::now_us();
		let slot = slot_us(ffi::native_update_rate() as u32);
		let end = slot_end(SLOT_END.get(), now, slot);
		SLOT_END.set(end);
		if end - now >= 1000 {
			std::thread::sleep(Duration::from_micros(end - now));
		}
	}
}

//! Repeated rounds waited out: where the original redraws a screen as fast
//! as it can while nothing changes, frame_wait at the round's end drops the
//! rounds that would repeat the last one.

use std::cell::{Cell, RefCell};
use std::sync::LazyLock;
use std::time::{Duration, Instant};

use civ3_core::{
	clock,
	log::{Level, fatal, log},
	rounds::{self, Seen},
};

use crate::game::Game;
use crate::round_logic::{dropped, slot_end, slot_us, would_sleep};
use crate::window;

// Proof token that a redrawing loop's round writes no memory besides call
// arguments and return addresses, preserves esp, and carries no register or
// flag state across rounds. It carries the address of the cycle's first
// block, and is distinct from civ3_core::timer::Spin so that neither wait
// takes the other's token. Only the game's table of proven rounds makes
// them, each proved against the original's control flow.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Round {
	address: u32,
}

impl Round {
	pub const fn proven_at(address: u32) -> Self {
		Self { address }
	}

	pub const fn address(self) -> u32 {
		self.address
	}
}

// A round that ended: what it did since the last frame_wait of its thread.
#[derive(Clone, Copy, Debug)]
pub struct RoundEnd {
	token: u32,
	invocation: u64,
	seen: Seen,
}

impl RoundEnd {
	// The round's first reading of milliseconds(), which the game's still is
	// asked of; none where it read none.
	pub fn first_reading(&self) -> Option<u32> {
		(self.seen.readings != 0).then_some(self.seen.first)
	}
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
	static ARMED: Cell<Option<Snapshot>> = const { Cell::new(None) };
	static SLOT_END: Cell<u64> = const { Cell::new(0) };
	static ACCOUNTING: RefCell<Accounting> = RefCell::default();
}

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

// A run of a redrawing loop begins: its number, which its rounds' ends pass.
pub fn begin_round_loop() -> u64 {
	rounds::begin_loop()
}

// The round of the loop's run `invocation` ends at the frame_wait `round`.
pub fn end_round(round: Round, invocation: u64) -> RoundEnd {
	RoundEnd {
		token: round.address(),
		invocation,
		seen: rounds::take(round.address(), invocation),
	}
}

fn verify(game: &mut dyn Game, seen: Seen, token: u32, invocation: u64, sleep_until: Option<u32>) {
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
		let memory = game.state_hash(&mut counts.hashed_bytes);
		let screen = crate::display::screen_digest();
		counts.hash_us += start.elapsed().as_micros() as u64;
		if let Some(previous) = compare {
			let memory_changed = previous.memory != memory;
			let screen_changed = previous.screen != screen;
			let effects_changed = previous.effects != rounds::effects();
			if memory_changed || screen_changed || effects_changed {
				let memory = if memory_changed { " game memory" } else { "" };
				let screen = if screen_changed { " the screen" } else { "" };
				let effects = if effects_changed {
					format!(" the effects (the last: {})", rounds::last_effect())
				} else {
					String::new()
				};
				let until = previous.until;
				fatal(format_args!(
					"frame wait {token:#x}: frame_wait: a round before {until:08x} of the cycle at {token:08x} changed{memory}{screen}{effects}, which real time would drop"
				));
			}
			counts.compared += 1;
			if *LOG_ROUNDS {
				log(
					Level::Info,
					format_args!(
						"frame_wait {token:08x}: round compared ({} compared, {} armed, {} us hashing {} MiB)",
						counts.compared,
						counts.armed,
						counts.hash_us,
						counts.hashed_bytes >> 20
					),
				);
			}
		}
		ARMED.set(sleep_until.map(|until| Snapshot {
			token,
			invocation,
			until,
			memory,
			screen,
			effects: rounds::effects(),
		}));
		if let Some(until) = sleep_until {
			counts.armed += 1;
			if *LOG_ROUNDS {
				log(
					Level::Info,
					format_args!(
						"frame_wait {token:08x}: armed until {until:08x} at {:08x} ({} armed)",
						seen.last, counts.armed
					),
				);
			}
		}
	});
}

// Where the original goes round again at once at the end of a round: in
// real time a sleep where the rounds that would come before the still's end
// repeat this one, else the round held to a slot of its own of 1/UpdateRate
// seconds; in deterministic mode nothing, but the repeat check of the rounds
// real time would drop, by the game's state hash, the screen and the
// effects. `still_until` is the game's still for the round's first reading:
// the reading until which the round's draw stays the same (exclusive), none
// while it animates. It returns nothing, so that the game cannot learn why it
// woke; it does nothing the game sees. CIV3R_WAITS=spin makes it return at
// once in real time, the original's rounds.
pub fn frame_wait(game: &mut dyn Game, end: RoundEnd, still_until: Option<u32>) {
	let RoundEnd {
		token,
		invocation,
		seen,
	} = end;
	let deterministic = clock::deterministic();
	if *SPIN && !deterministic {
		return;
	}
	let now = civ3_core::timer::tick_count();
	let deadline = still_until.filter(|_| seen.readings != 0);
	let sleep_until =
		deadline.filter(|_| would_sleep(seen, deadline, now, window::input_pending()));
	if deterministic {
		verify(game, seen, token, invocation, sleep_until);
	} else if let Some(until) = sleep_until {
		window::sleep_out(game, until);
		SLOT_END.set(clock::now_us());
	} else {
		let now = clock::now_us();
		let slot = slot_us(civ3_io::config::current().update_rate as u32);
		let end = slot_end(SLOT_END.get(), now, slot);
		SLOT_END.set(end);
		if end - now >= 1000 {
			std::thread::sleep(Duration::from_micros(end - now));
		}
	}
}

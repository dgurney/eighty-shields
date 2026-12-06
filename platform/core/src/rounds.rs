//! What the platform sees of a round of a redrawing loop, for the window's
//! frame_wait: the clock's readings on the round's thread, the game code the
//! platform runs, and the effects that game code asks for besides drawing.
//! The clocks, the timers, the files, the sound, the movies, the network and
//! the window report here as they serve the game.

use std::cell::{Cell, RefCell};
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering::Relaxed, Ordering::SeqCst};
use std::sync::{Mutex, OnceLock};

// What a round did, as the frame_wait at its end takes it.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Seen {
	// The round ended at the same frame_wait of the same run of its loop.
	pub same_loop: bool,
	pub readings: u32,
	pub first: u32,
	pub last: u32,
	// It read another clock (the performance counter, the calendar).
	pub untimed: bool,
	pub game_code_ran: bool,
}

#[derive(Default)]
struct Round {
	seen: Seen,
	token: u32,
	invocation: u64,
	game_code_runs: u64,
}

thread_local! {
	static ROUND: RefCell<Round> = RefCell::default();
	static SEQUENCE: Cell<u64> = const { Cell::new(0) };
}

static GAME_CODE_RUNS: AtomicU64 = AtomicU64::new(0);
static EFFECTS: AtomicU64 = AtomicU64::new(0);
static LAST_EFFECT: Mutex<&'static str> = Mutex::new("");
static SLEEPING: AtomicBool = AtomicBool::new(false);
static WAKER: OnceLock<fn()> = OnceLock::new();

// A reading of milliseconds() on the calling thread, its value.
pub fn reading(ms: u32) {
	ROUND.with_borrow_mut(|round| {
		if round.seen.readings == 0 {
			round.seen.first = ms;
		}
		round.seen.readings = round.seen.readings.wrapping_add(1);
		round.seen.last = ms;
	});
}

// A reading of another clock on the calling thread (the performance counter,
// the calendar).
pub fn untimed_reading() {
	ROUND.with_borrow_mut(|round| round.seen.untimed = true);
}

// The platform calls game code (the window's handler, a timer's callback,
// an exit callback, a network callback), from any thread. It wakes a
// frame_wait that sleeps, as such a call can change what the next round
// sees.
pub fn game_code_ran() {
	GAME_CODE_RUNS.fetch_add(1, SeqCst);
	if SLEEPING.load(SeqCst)
		&& let Some(wake) = WAKER.get()
	{
		wake();
	}
}

// An effect that game code asks of the platform, besides drawing, reading
// the clock and peeking at events: a sound started, stopped or changed, a
// file written, the pointer or the window changed, a timer started or an
// event posted, and the like. `what` names it for the repeat check's message.
// Of any thread.
pub fn effect(what: &'static str) {
	*LAST_EFFECT.lock().unwrap() = what;
	EFFECTS.fetch_add(1, Relaxed);
}

pub fn effects() -> u64 {
	EFFECTS.load(Relaxed)
}

pub fn last_effect() -> &'static str {
	*LAST_EFFECT.lock().unwrap()
}

// How a frame_wait that sleeps is woken from another thread: the window
// registers it once its host events can be waited on.
pub fn set_waker(wake: fn()) {
	let _ = WAKER.set(wake);
}

pub fn sleeping(on: bool) {
	SLEEPING.store(on, SeqCst);
}

// The round that ends at the frame_wait `token` of the loop's run
// `invocation`: what it did since the last one ended.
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

pub fn game_code_ran_since_take() -> bool {
	GAME_CODE_RUNS.load(SeqCst) != ROUND.with_borrow(|round| round.game_code_runs)
}

// A run of a redrawing loop begins: its number, which its frame_waits pass.
pub fn begin_loop() -> u64 {
	let sequence = SEQUENCE.get().wrapping_add(1);
	SEQUENCE.set(sequence);
	sequence
}

const K1: u64 = 0x9E37_79B1_85EB_CA87;
const K2: u64 = 0xC2B2_AE3D_27D4_EB4F;
const K3: u64 = 0x1656_67B1_9E37_79F9;

fn mix(lane: u64, word: [u8; 8]) -> u64 {
	lane.wrapping_add(u64::from_le_bytes(word).wrapping_mul(K2))
		.rotate_left(31)
		.wrapping_mul(K1)
}

// The hash the repeat check takes of a block of bytes and a seed, for
// comparisons within one run: four lanes of 8 bytes each, which run side by
// side, as one chain of multiplies was most of what a dropped round cost.
pub fn digest(bytes: &[u8], seed: u64) -> u64 {
	let mut a = seed.wrapping_add(K1).wrapping_add(K2);
	let mut b = seed.wrapping_add(K2);
	let mut c = seed;
	let mut d = seed.wrapping_sub(K1);
	let (blocks, rest) = bytes.as_chunks::<32>();
	for block in blocks {
		let (words, _) = block.as_chunks::<8>();
		a = mix(a, words[0]);
		b = mix(b, words[1]);
		c = mix(c, words[2]);
		d = mix(d, words[3]);
	}
	let mut h = a
		.rotate_left(1)
		.wrapping_add(b.rotate_left(7))
		.wrapping_add(c.rotate_left(12))
		.wrapping_add(d.rotate_left(18))
		.wrapping_add(bytes.len() as u64);
	let (words, tail) = rest.as_chunks::<8>();
	for &word in words {
		h = (h ^ mix(0, word))
			.rotate_left(27)
			.wrapping_mul(K1)
			.wrapping_add(K3);
	}
	for &byte in tail {
		h = (h ^ u64::from(byte).wrapping_mul(K3))
			.rotate_left(11)
			.wrapping_mul(K1);
	}
	h
}

// The digest of 32-bit words, as the screen's rows are kept.
pub fn digest_words(words: &[u32], seed: u64) -> u64 {
	let mut bytes = Vec::with_capacity(words.len() * 4);
	for word in words {
		bytes.extend_from_slice(&word.to_le_bytes());
	}
	digest(&bytes, seed)
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn a_round_sees_its_readings_and_whether_game_code_ran() {
		let loop_run = begin_loop();
		take(7, loop_run);
		reading(100);
		reading(103);
		let seen = take(7, loop_run);
		assert_eq!(
			seen,
			Seen {
				same_loop: true,
				readings: 2,
				first: 100,
				last: 103,
				untimed: false,
				game_code_ran: false,
			}
		);
		game_code_ran();
		untimed_reading();
		let seen = take(8, loop_run);
		assert!(!seen.same_loop && seen.untimed && seen.game_code_ran);
		assert!(!game_code_ran_since_take());
	}

	#[test]
	fn effects_count_and_keep_the_last_name() {
		let before = effects();
		effect("test::first");
		effect("test::second");
		assert_eq!(effects(), before + 2);
		assert_eq!(last_effect(), "test::second");
	}

	// Reference digest values for `digest` on fixed byte inputs.
	#[test]
	fn digest_matches_the_native_hash() {
		let bytes: Vec<u8> = (0..77u8)
			.map(|i| i.wrapping_mul(37).wrapping_add(5))
			.collect();
		assert_eq!(digest(&bytes, 0), DIGESTS[0]);
		assert_eq!(digest(&bytes[..31], 0x1234), DIGESTS[1]);
		assert_eq!(digest(&[], 9), DIGESTS[2]);
		assert_eq!(
			digest_words(&[0x0102_0304, 0xa0b0_c0d0], 3),
			digest(&[4, 3, 2, 1, 0xd0, 0xc0, 0xb0, 0xa0], 3)
		);
	}

	const DIGESTS: [u64; 3] = [
		0xcb41_66f7_a606_8a5f,
		0xf26c_d094_fe74_c7a9,
		0x3465_56c2_1c01_2f41,
	];
}

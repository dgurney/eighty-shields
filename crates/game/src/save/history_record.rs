//! The history's HIST record (`score`): its FOURCC, its count of turns and
//! the players they have counted, then each turn's turn, year and count and
//! its arrays of `count` dwords, the victory points' only in games of
//! victory points. Not a DataIO record: the methods write and read the
//! bytes themselves, and the read checks neither the FOURCC nor a size.
//!
//! The write and the read take the game's flags as each turn comes, the
//! size once. The read makes each turn as the turn's constructor inlined
//! there does (the vtable, no next turn and no arrays).

use civ3_base::raw::{load, store};
use civ3_base::vtable;

use crate::score::{Histograph, HistographItem, HistographItemRef};
use crate::state::GameState;

// Game::flags: a game of victory points, whose turns have them.
const POINT_GAMES: u32 = 0x26000;
// The record's header (its FOURCC, its count of turns and its players), and
// each turn's (its turn, year and count).
const HISTORY_HEADER: u32 = 0xc;
const TURN_HEADER: u32 = 0xc;

fn point_game(gs: &GameState) -> bool {
	gs.game.flags & POINT_GAMES != 0
}

/// A turn's arrays' bytes, its count of dwords as the original shifts it.
fn array_bytes(item: &HistographItem) -> u32 {
	(item.count as u32) << 2
}

/// The turn's arrays in the record's order, but the victory points'.
fn arrays(item: &HistographItem) -> [&Option<Vec<i32>>; 4] {
	[&item.players, &item.power, &item.scores, &item.cultures]
}
fn arrays_mut(item: &mut HistographItem) -> [&mut Option<Vec<i32>>; 4] {
	[
		&mut item.players,
		&mut item.power,
		&mut item.scores,
		&mut item.cultures,
	]
}

fn new_turn() -> HistographItem {
	HistographItem {
		vtable: vtable!(HISTOGRAPH_ITEM_VTABLE),
		next: None,
		players: None,
		power: None,
		scores: None,
		cultures: None,
		victory_points: None,
		..HistographItem::default()
	}
}

/// A turn's array copied to the record at `at`; the original copies from
/// its pointer, null or not.
fn write_array(item: &HistographItem, array: &Option<Vec<i32>>, bytes: &mut [u8], at: &mut u32) {
	let n = array_bytes(item);
	if n != 0 {
		let values = array
			.as_ref()
			.expect("a history turn's array written before its allocation");
		for (k, value) in values[..(n / 4) as usize].iter().enumerate() {
			store(bytes, *at as usize + 4 * k, *value);
		}
	}
	*at += n;
}

/// An array of the turn's count allocated into the field, and the record's
/// bytes at `at` copied into it.
fn read_array(count: i32, array: &mut Option<Vec<i32>>, bytes: &[u8], at: &mut u32) {
	let n = (count as u32) << 2;
	let values: Vec<i32> = (0..n / 4)
		.map(|k| load(bytes, *at as usize + 4 * k as usize))
		.collect();
	*array = Some(values);
	*at += n;
}

/// Whether the bytes the reader has hold the turn at `at`, its header and
/// its arrays (the victory points' with `points`), its count's bytes
/// counted without the original's wrap.
fn whole_turn(bytes: &[u8], at: u32, points: bool) -> bool {
	let at = u64::from(at);
	let Some(header) = bytes.get(at as usize..(at + u64::from(TURN_HEADER)) as usize) else {
		return false;
	};
	let count = u64::from(load::<i32>(header, 8) as u32);
	let arrays = if points { 5 } else { 4 };
	at + u64::from(TURN_HEADER) + arrays * 4 * count <= bytes.len() as u64
}

impl Histograph {
	pub fn write(gs: &mut GameState, bytes: &mut [u8]) -> u32 {
		let h = &gs.history;
		let mut t = h.first;
		store(bytes, 0, h.io.fourcc);
		store(bytes, 4, h.turn_count);
		store(bytes, 8, h.players);
		let mut at = HISTORY_HEADER;
		let points = point_game(gs);
		for _ in 0..h.turn_count {
			let turn = &h.turns[t.expect("a history shorter than its count of turns")];
			store(bytes, at as usize, turn.turn);
			store(bytes, at as usize + 4, turn.year);
			store(bytes, at as usize + 8, turn.count);
			at += TURN_HEADER;
			for array in arrays(turn) {
				write_array(turn, array, bytes, &mut at);
			}
			if points {
				write_array(turn, &turn.victory_points, bytes, &mut at);
			}
			t = turn.next;
		}
		at
	}

	/// Each turn goes after the list's last, or starts the list where it
	/// has none.
	pub fn read(gs: &mut GameState, bytes: &[u8]) -> u32 {
		let points = point_game(gs);
		let h = &mut gs.history;
		// A record that the bytes the reader has cut short, where the
		// original reads on past the file's view, is read as far as they
		// hold whole turns, its count of turns then theirs, and fails (0).
		if bytes.len() < HISTORY_HEADER as usize {
			return 0;
		}
		h.turn_count = load(bytes, 4);
		h.players = load(bytes, 8);
		let mut at = HISTORY_HEADER;
		for made in 0..h.turn_count {
			if !whole_turn(bytes, at, points) {
				h.turn_count = made;
				return 0;
			}
			let t: HistographItemRef = h.turns.insert(new_turn());
			match h.last {
				Some(last) => {
					h.turns[last].next = Some(t);
					h.last = h.turns[last].next;
				}
				None => {
					h.last = Some(t);
					h.first = Some(t);
				}
			}
			let turn = &mut h.turns[t];
			turn.turn = load(bytes, at as usize);
			turn.year = load(bytes, at as usize + 4);
			turn.count = load(bytes, at as usize + 8);
			at += TURN_HEADER;
			let count = turn.count;
			for array in arrays_mut(turn) {
				read_array(count, array, bytes, &mut at);
			}
			if points {
				read_array(count, &mut turn.victory_points, bytes, &mut at);
			}
		}
		at
	}

	/// The turns of the list, whatever the count of turns says.
	pub fn record_size(gs: &mut GameState) -> u32 {
		let h = &gs.history;
		let mut n = HISTORY_HEADER;
		let points = h.first.is_some() && point_game(gs);
		let mut t = h.first;
		while let Some(turn) = t {
			let turn = &h.turns[turn];
			let count = turn.count as u32;
			n = n.wrapping_add(TURN_HEADER + (count << 4));
			if points {
				n = n.wrapping_add(count.wrapping_mul(4));
			}
			t = turn.next;
		}
		n
	}
}

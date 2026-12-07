//! The network game's animation and move queues.
//!
//! At capacity the original's insertion moves an entry to index 0x2000 of
//! each array, which is the next array's first, and writes a new entry
//! there; the queue of moves' search for a free entry runs on past the
//! arrays' ends. The game keeps each array to its 0x2000 entries: a move or
//! a write past the last entry is dropped, and the search stops there.

use crate::animation_queue::{QUEUE_ENTRIES, Queues};
use crate::state::GameState;

/// The entry at `i` of an array, where the array has it.
fn put<T>(field: &mut [T; QUEUE_ENTRIES], i: u32, value: T) {
	if let Some(slot) = field.get_mut(i as usize) {
		*slot = value;
	}
}

/// The entry before `i` moved up to `i`, in the original's field order.
fn move_up<T: Copy>(field: &mut [T; QUEUE_ENTRIES], i: u32) {
	let value = field[(i - 1) as usize];
	put(field, i, value);
}

fn shift_entry(q: &mut Queues, i: u32) {
	move_up(&mut q.unit, i);
	move_up(&mut q.kind, i);
	move_up(&mut q.player, i);
	move_up(&mut q.played, i);
	move_up(&mut q.flag_b, i);
	move_up(&mut q.by, i);
	move_up(&mut q.facing, i);
	move_up(&mut q.byte_38268, i);
	move_up(&mut q.time, i);
	move_up(&mut q.other, i);
}

fn shift_move(q: &mut Queues, i: u32) {
	move_up(&mut q.move_unit, i);
	move_up(&mut q.move_x, i);
	move_up(&mut q.move_y, i);
	move_up(&mut q.move_step, i);
	move_up(&mut q.move_follow, i);
	move_up(&mut q.move_fast, i);
	move_up(&mut q.move_done, i);
	move_up(&mut q.move_time, i);
}

/// Queues an animation of a kind of the unit of an id, for a player, at a
/// time: before the first entry not yet started that is later, else after the
/// last of those queued (one with a time). The arrays but one move up past it,
/// and it is written in all of them.
/// The capture's death of the last unit has the entry's dword apart, the
/// attacker's id and the direction it faces set (2, the id, the direction):
/// the others leave all three -1 (`!0`). The attacker's advance's fortifying
/// of the defender sets the entry's byte at 0x1e268 (flag_b), the others clear
/// it.
pub fn queue_animation(
	gs: &mut GameState,
	unit: i32,
	kind: i32,
	player: i32,
	time: u32,
	apart: u32,
	by: u32,
	facing: u32,
	flag_b: u8,
) {
	queue_entry(
		gs, unit, kind, player, flag_b, apart, by, facing, 0, time, !0,
	);
}

/// The same of every field of the entry, as mp_queue_animation (0x0046b9f0)
/// takes them: the byte at 0x38268 (flag_c) and the last dword too.
pub fn queue_entry(
	gs: &mut GameState,
	unit: i32,
	kind: i32,
	player: i32,
	flag_b: u8,
	apart: u32,
	by: u32,
	facing: u32,
	flag_c: u8,
	time: u32,
	last: u32,
) {
	let q = &mut gs.mp_object.animation_queues;
	let mut count = 0u32;
	for i in 0..QUEUE_ENTRIES as u32 {
		if q.time[i as usize] != 0 {
			count = i + 1;
		}
	}
	let mut i = 0u32;
	while i < count && (q.started[i as usize] != 0 || time >= q.time[i as usize]) {
		i += 1;
	}
	let mut j = count;
	while j > i {
		shift_entry(q, j);
		j -= 1;
	}
	put(&mut q.unit, i, unit);
	put(&mut q.kind, i, kind);
	put(&mut q.player, i, player);
	put(&mut q.played, i, 0);
	put(&mut q.flag_b, i, flag_b);
	put(&mut q.action, i, apart as i32);
	put(&mut q.by, i, by as i32);
	put(&mut q.facing, i, facing as i32);
	put(&mut q.byte_38268, i, flag_c);
	put(&mut q.time, i, time);
	put(&mut q.other, i, last as i32);
}

/// Queues a unit's move from (x, y) to the neighbour `step` (map_neighbor_index's)
/// facing `direction`, at a time, in the queue of moves, arrays of 0x2000 after
/// the animations': before the first entry with a later time, the entries up to
/// the next free one moving up, else after the last with a time. Marks the
/// queue as changed.
pub fn queue_move(
	gs: &mut GameState,
	unit: i32,
	x: i32,
	y: i32,
	step: i32,
	direction: u8,
	time: u32,
) {
	let q = &mut gs.mp_object.animation_queues;
	let mut count = 0u32;
	for i in 0..QUEUE_ENTRIES as u32 {
		if q.move_time[i as usize] != 0 {
			count = i + 1;
		}
	}
	let mut i = 0u32;
	while i < count {
		let t = q.move_time[i as usize];
		if t != 0 && time < t {
			// The next free entry from the one after, or the end of the
			// arrays.
			let mut empty = i + 1;
			while (empty as usize) < QUEUE_ENTRIES && q.move_time[empty as usize] != 0 {
				empty += 1;
			}
			let mut j = empty;
			while j > i {
				shift_move(q, j);
				j -= 1;
			}
			break;
		}
		i += 1;
	}
	put(&mut q.move_unit, i, unit);
	put(&mut q.move_x, i, x);
	put(&mut q.move_y, i, y);
	put(&mut q.move_step, i, step);
	put(&mut q.move_follow, i, direction);
	put(&mut q.move_fast, i, 0);
	put(&mut q.move_done, i, 0);
	put(&mut q.move_time, i, time);
	q.moves_changed = 1;
}

/// Whether the queue of moves holds an entry of the unit of an id, as the
/// unit's move asks: all of its 0x2000 entries, used or not.
pub fn move_queued(gs: &GameState, unit: i32) -> bool {
	let q = &gs.mp_object.animation_queues;
	q.move_unit.iter().any(|&id| id == unit)
}

/// The same of the queue of animations.
pub fn animation_queued(gs: &GameState, unit: i32) -> bool {
	let q = &gs.mp_object.animation_queues;
	q.unit.iter().any(|&id| id == unit)
}

/// Every entry of the unit of an id in both queues emptied (mp_forget_unit,
/// 0x0046be70): the ids, players and the dwords of what they do -1, the rest
/// 0, as the queues' reset leaves them, but for the animations' started
/// bytes, their byte at 0x38268 and last dword, and the queue of moves'
/// changed byte, which it leaves.
pub fn forget_unit(gs: &mut GameState, unit: i32) {
	let q = &mut gs.mp_object.animation_queues;
	for i in 0..QUEUE_ENTRIES {
		if q.unit[i] == unit {
			q.unit[i] = -1;
			q.kind[i] = 0;
			q.player[i] = -1;
			q.action[i] = -1;
			q.by[i] = -1;
			q.facing[i] = -1;
			q.time[i] = 0;
			q.played[i] = 0;
			q.flag_b[i] = 0;
		}
		if q.move_unit[i] == unit {
			q.move_unit[i] = -1;
			q.move_x[i] = -1;
			q.move_y[i] = -1;
			q.move_step[i] = 0;
			q.move_time[i] = 0;
			q.move_follow[i] = 0;
			q.move_fast[i] = 0;
			q.move_done[i] = 0;
		}
	}
}

/// Both queues emptied, as mp_reset (0x00468570..0x004685ff) clears them:
/// the moves' changed byte, then every entry's fields, the ids, players,
/// places and directions -1 and the rest 0, but the animations' last dword.
pub fn reset_queues(gs: &mut GameState) {
	let q = &mut gs.mp_object.animation_queues;
	q.moves_changed = 0;
	for i in 0..QUEUE_ENTRIES {
		q.unit[i] = -1;
		q.kind[i] = 0;
		q.player[i] = -1;
		q.action[i] = -1;
		q.by[i] = -1;
		q.facing[i] = -1;
		q.time[i] = 0;
		q.move_unit[i] = -1;
		q.move_x[i] = -1;
		q.move_y[i] = -1;
		q.move_step[i] = 0;
		q.move_time[i] = 0;
		q.started[i] = 0;
		q.move_started[i] = 0;
		q.played[i] = 0;
		q.flag_b[i] = 0;
		q.byte_38268[i] = 0;
		q.move_follow[i] = 0;
		q.move_fast[i] = 0;
		q.move_done[i] = 0;
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use civ3_engine::state::EngineState;

	#[test]
	fn entries_go_before_the_first_later_one() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		reset_queues(&mut gs);
		queue_animation(&mut gs, 1, 6, 0, 100, !0, !0, !0, 0);
		queue_animation(&mut gs, 2, 6, 0, 300, !0, !0, !0, 0);
		queue_animation(&mut gs, 3, 7, 1, 200, 2, 9, 4, 1);
		let q = &gs.mp_object.animation_queues;
		assert_eq!(&q.unit[..4], &[1, 3, 2, -1]);
		assert_eq!(&q.time[..4], &[100, 200, 300, 0]);
		assert_eq!(&q.flag_b[..3], &[0, 1, 0]);
		// The action is written but not moved up.
		assert_eq!(&q.action[..3], &[-1, 2, -1]);
		assert!(animation_queued(&gs, 3));
		forget_unit(&mut gs, 3);
		assert!(!animation_queued(&gs, 3));
	}

	#[test]
	fn moves_shift_up_to_the_next_free_entry() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		reset_queues(&mut gs);
		queue_move(&mut gs, 1, 0, 0, 1, 3, 100);
		queue_move(&mut gs, 2, 0, 0, 1, 3, 300);
		queue_move(&mut gs, 3, 0, 0, 1, 3, 200);
		let q = &gs.mp_object.animation_queues;
		assert_eq!(&q.move_unit[..4], &[1, 3, 2, -1]);
		assert_eq!(q.moves_changed, 1);
		assert!(move_queued(&gs, 2));
	}

	/// FNV-1a digest over the first 24 entries of each animation queue array.
	fn digest(gs: &GameState) -> u64 {
		let q = &gs.mp_object.animation_queues;
		let mut h = 0xcbf2_9ce4_8422_2325u64;
		let mut bytes = |b: &[u8]| {
			for &x in b {
				h ^= u64::from(x);
				h = h.wrapping_mul(0x0100_0000_01b3);
			}
		};
		let ints = |a: &[i32]| {
			a[..24]
				.iter()
				.flat_map(|v| v.to_le_bytes())
				.collect::<Vec<u8>>()
		};
		let words = |a: &[u32]| {
			a[..24]
				.iter()
				.flat_map(|v| v.to_le_bytes())
				.collect::<Vec<u8>>()
		};
		bytes(&q.started[..24]);
		bytes(&ints(&q.unit[..]));
		bytes(&ints(&q.kind[..]));
		bytes(&ints(&q.player[..]));
		bytes(&q.played[..24]);
		bytes(&q.flag_b[..24]);
		bytes(&ints(&q.action[..]));
		bytes(&ints(&q.by[..]));
		bytes(&ints(&q.facing[..]));
		bytes(&q.byte_38268[..24]);
		bytes(&words(&q.time[..]));
		bytes(&q.move_started[..24]);
		bytes(&ints(&q.move_unit[..]));
		bytes(&ints(&q.move_x[..]));
		bytes(&ints(&q.move_y[..]));
		bytes(&ints(&q.move_step[..]));
		bytes(&q.move_follow[..24]);
		bytes(&q.move_fast[..24]);
		bytes(&q.move_done[..24]);
		bytes(&words(&q.move_time[..]));
		bytes(&[q.moves_changed]);
		bytes(&ints(&q.other[..]));
		h
	}

	/// Verifies the queue digest after a scripted sequence of inserts (including
	/// a started entry), moves (including a mid-queue removal), forgets, and a
	/// reset.
	#[test]
	fn the_queues_as_the_cpp() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		reset_queues(&mut gs);
		queue_animation(&mut gs, 1, 6, 0, 100, !0, !0, !0, 0);
		queue_animation(&mut gs, 2, 3, 1, 300, 2, 9, 4, 1);
		queue_animation(&mut gs, 3, 7, -1, 200, !0, !0, !0, 0);
		gs.mp_object.animation_queues.started[0] = 1;
		queue_entry(&mut gs, 4, 10, 2, 1, 5, 6, 7, 1, 50, 8);
		queue_animation(&mut gs, 5, 1, 3, 300, !0, !0, !0, 0);
		queue_animation(&mut gs, 6, 1, 3, 250, !0, !0, !0, 0);
		queue_move(&mut gs, 1, 3, 4, 2, 5, 100);
		queue_move(&mut gs, 2, 5, 6, 3, 1, 300);
		queue_move(&mut gs, 3, 7, 8, 4, 0, 200);
		gs.mp_object.animation_queues.move_time[1] = 0;
		queue_move(&mut gs, 4, 9, 10, 5, 2, 150);
		queue_move(&mut gs, 5, 1, 1, 6, 3, 50);
		assert_eq!(digest(&gs), 0xcffb_ee03_f0c8_7dc4);
		forget_unit(&mut gs, 3);
		forget_unit(&mut gs, 1);
		assert_eq!(digest(&gs), 0xd462_430c_10a9_0e44);
		assert_eq!(
			(
				animation_queued(&gs, 3),
				move_queued(&gs, 3),
				animation_queued(&gs, 2),
				move_queued(&gs, 5)
			),
			(false, false, true, true)
		);
		reset_queues(&mut gs);
		assert_eq!(digest(&gs), 0x283f_158a_5e98_c463);
	}

	#[test]
	fn a_full_queue_keeps_to_its_arrays() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		reset_queues(&mut gs);
		for k in 0..QUEUE_ENTRIES as u32 {
			gs.mp_object.animation_queues.time[k as usize] = 10 + k;
			gs.mp_object.animation_queues.move_time[k as usize] = 10 + k;
		}
		queue_animation(&mut gs, 7, 6, 0, 1, !0, !0, !0, 0);
		queue_move(&mut gs, 7, 0, 0, 1, 3, 1);
		queue_move(&mut gs, 8, 0, 0, 1, 3, 0x10000);
		let q = &gs.mp_object.animation_queues;
		assert_eq!(q.unit[0], 7);
		assert_eq!(q.move_unit[0], 7);
		assert_eq!(q.kind[0], 6);
	}
}

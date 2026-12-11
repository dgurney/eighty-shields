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

/// The entries in use: up to the last with a time.
fn queued(times: &[u32; QUEUE_ENTRIES]) -> usize {
	times
		.iter()
		.rposition(|&t| t != 0)
		.map_or(0, |last| last + 1)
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
	let count = queued(&q.time);
	let i = (0..count)
		.position(|k| q.started[k] == 0 && time < q.time[k])
		.unwrap_or(count);
	for j in (i + 1..=count).rev() {
		shift_entry(q, j as u32);
	}
	let i = i as u32;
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
	let count = queued(&q.move_time);
	let later = (0..count).position(|k| q.move_time[k] != 0 && time < q.move_time[k]);
	if let Some(i) = later {
		// The next free entry from the one after, or the end of the arrays.
		let empty = (i + 1..QUEUE_ENTRIES)
			.find(|&k| q.move_time[k] == 0)
			.unwrap_or(QUEUE_ENTRIES);
		for j in (i + 1..=empty).rev() {
			shift_move(q, j as u32);
		}
	}
	let i = later.unwrap_or(count) as u32;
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
	gs.mp_object.animation_queues.move_unit.contains(&unit)
}

/// The same of the queue of animations.
pub fn animation_queued(gs: &GameState, unit: i32) -> bool {
	gs.mp_object.animation_queues.unit.contains(&unit)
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
	q.unit.fill(-1);
	q.kind.fill(0);
	q.player.fill(-1);
	q.action.fill(-1);
	q.by.fill(-1);
	q.facing.fill(-1);
	q.time.fill(0);
	q.move_unit.fill(-1);
	q.move_x.fill(-1);
	q.move_y.fill(-1);
	q.move_step.fill(0);
	q.move_time.fill(0);
	q.started.fill(0);
	q.move_started.fill(0);
	q.played.fill(0);
	q.flag_b.fill(0);
	q.byte_38268.fill(0);
	q.move_follow.fill(0);
	q.move_fast.fill(0);
	q.move_done.fill(0);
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

	// Only the first six animations and four moves have been queued. Inserts
	// and removals must leave the rest of the parallel arrays untouched.
	fn check_unused_slots(q: &Queues) {
		macro_rules! check_tail {
			($field:ident, $first:expr, $empty:expr) => {
				for i in $first..QUEUE_ENTRIES {
					assert_eq!(q.$field[i], $empty, "{}[{i}]", stringify!($field));
				}
			};
		}
		check_tail!(unit, 6, -1);
		check_tail!(kind, 6, 0);
		check_tail!(player, 6, -1);
		check_tail!(time, 6, 0);
		check_tail!(started, 6, 0);
		check_tail!(played, 0, 0);
		check_tail!(flag_b, 6, 0);
		check_tail!(action, 6, -1);
		check_tail!(by, 6, -1);
		check_tail!(facing, 6, -1);
		check_tail!(byte_38268, 6, 0);
		check_tail!(other, 6, 0);
		check_tail!(move_unit, 4, -1);
		check_tail!(move_x, 4, -1);
		check_tail!(move_y, 4, -1);
		check_tail!(move_step, 4, 0);
		check_tail!(move_time, 4, 0);
		check_tail!(move_follow, 4, 0);
		check_tail!(move_started, 0, 0);
		check_tail!(move_fast, 0, 0);
		check_tail!(move_done, 0, 0);
	}

	/// Verifies every queue field after a scripted sequence of inserts (including
	/// a started entry), moves (including a mid-queue removal), forgets, and a
	/// reset.
	#[test]
	fn animation_queue_operations() {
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

		let q = &gs.mp_object.animation_queues;
		assert_eq!(&q.unit[..7], &[1, 4, 3, 6, 2, 5, -1]);
		assert_eq!(&q.kind[..6], &[6, 10, 7, 1, 3, 1]);
		assert_eq!(&q.player[..6], &[0, 2, -1, 3, 1, 3]);
		assert_eq!(&q.time[..7], &[100, 50, 200, 250, 300, 300, 0]);
		assert_eq!(&q.started[..6], &[1, 0, 0, 0, 0, 0]);
		assert_eq!(&q.flag_b[..6], &[0, 1, 0, 0, 1, 0]);
		assert_eq!(&q.action[..6], &[-1, 5, -1, -1, -1, -1]);
		assert_eq!(&q.by[..6], &[-1, 6, -1, -1, 9, -1]);
		assert_eq!(&q.facing[..6], &[-1, 7, -1, -1, 4, -1]);
		assert_eq!(&q.byte_38268[..6], &[0, 1, 0, 0, 0, 0]);
		assert_eq!(&q.other[..6], &[-1, 8, -1, -1, -1, -1]);
		assert_eq!(&q.move_unit[..5], &[5, 1, 4, 2, -1]);
		assert_eq!(&q.move_x[..4], &[1, 3, 9, 5]);
		assert_eq!(&q.move_y[..4], &[1, 4, 10, 6]);
		assert_eq!(&q.move_step[..4], &[6, 2, 5, 3]);
		assert_eq!(&q.move_time[..5], &[50, 100, 150, 300, 0]);
		assert_eq!(&q.move_follow[..4], &[3, 5, 2, 1]);
		check_unused_slots(q);
		assert_eq!(q.moves_changed, 1);

		forget_unit(&mut gs, 3);
		forget_unit(&mut gs, 1);
		let q = &gs.mp_object.animation_queues;
		assert_eq!(&q.unit[..6], &[-1, 4, -1, 6, 2, 5]);
		assert_eq!(&q.kind[..6], &[0, 10, 0, 1, 3, 1]);
		assert_eq!(&q.player[..6], &[-1, 2, -1, 3, 1, 3]);
		assert_eq!(&q.time[..6], &[0, 50, 0, 250, 300, 300]);
		assert_eq!(&q.started[..6], &[1, 0, 0, 0, 0, 0]);
		assert_eq!(&q.action[..6], &[-1, 5, -1, -1, -1, -1]);
		assert_eq!(&q.move_unit[..4], &[5, -1, 4, 2]);
		assert_eq!(&q.move_x[..4], &[1, -1, 9, 5]);
		assert_eq!(&q.move_y[..4], &[1, -1, 10, 6]);
		assert_eq!(&q.move_step[..4], &[6, 0, 5, 3]);
		assert_eq!(&q.move_time[..4], &[50, 0, 150, 300]);
		assert_eq!(&q.move_follow[..4], &[3, 0, 2, 1]);
		assert_eq!(&q.flag_b[..6], &[0, 1, 0, 0, 1, 0]);
		assert_eq!(&q.by[..6], &[-1, 6, -1, -1, 9, -1]);
		assert_eq!(&q.facing[..6], &[-1, 7, -1, -1, 4, -1]);
		assert_eq!(&q.byte_38268[..6], &[0, 1, 0, 0, 0, 0]);
		assert_eq!(&q.other[..6], &[-1, 8, -1, -1, -1, -1]);
		assert_eq!(q.moves_changed, 1);
		check_unused_slots(q);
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
		let q = &gs.mp_object.animation_queues;
		assert!(q.unit.iter().all(|&v| v == -1));
		assert!(q.kind.iter().all(|&v| v == 0));
		assert!(q.player.iter().all(|&v| v == -1));
		assert!(q.action.iter().all(|&v| v == -1));
		assert!(q.by.iter().all(|&v| v == -1));
		assert!(q.facing.iter().all(|&v| v == -1));
		assert!(q.time.iter().all(|&v| v == 0));
		assert!(q.started.iter().all(|&v| v == 0));
		assert!(q.played.iter().all(|&v| v == 0));
		assert!(q.flag_b.iter().all(|&v| v == 0));
		assert!(q.byte_38268.iter().all(|&v| v == 0));
		assert!(q.move_unit.iter().all(|&v| v == -1));
		assert!(q.move_x.iter().all(|&v| v == -1));
		assert!(q.move_y.iter().all(|&v| v == -1));
		assert!(q.move_step.iter().all(|&v| v == 0));
		assert!(q.move_time.iter().all(|&v| v == 0));
		assert!(q.move_started.iter().all(|&v| v == 0));
		assert!(q.move_follow.iter().all(|&v| v == 0));
		assert!(q.move_fast.iter().all(|&v| v == 0));
		assert!(q.move_done.iter().all(|&v| v == 0));
		assert_eq!(q.moves_changed, 0);
		assert!(q.other[6..].iter().all(|&v| v == 0));
		assert_eq!(&q.other[..6], &[-1, 8, -1, -1, -1, -1]);
	}

	#[test]
	fn a_full_queue_keeps_to_its_arrays() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		reset_queues(&mut gs);
		let q = &mut gs.mp_object.animation_queues;
		for (k, (time, move_time)) in q.time.iter_mut().zip(q.move_time.iter_mut()).enumerate() {
			*time = 10 + k as u32;
			*move_time = 10 + k as u32;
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

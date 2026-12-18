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

fn shift_entry(queues: &mut Queues, i: u32) {
	move_up(&mut queues.unit, i);
	move_up(&mut queues.kind, i);
	move_up(&mut queues.player, i);
	move_up(&mut queues.played, i);
	move_up(&mut queues.reset_or_interceptor_won, i);
	move_up(&mut queues.by, i);
	move_up(&mut queues.facing, i);
	move_up(&mut queues.auto_bombard, i);
	move_up(&mut queues.time, i);
	move_up(&mut queues.bomber, i);
}

fn shift_move(queues: &mut Queues, i: u32) {
	move_up(&mut queues.move_unit, i);
	move_up(&mut queues.move_x, i);
	move_up(&mut queues.move_y, i);
	move_up(&mut queues.move_step, i);
	move_up(&mut queues.move_follow, i);
	move_up(&mut queues.move_fast, i);
	move_up(&mut queues.move_done, i);
	move_up(&mut queues.move_time, i);
}

/// Queues an animation of a kind of the unit of an id, for a player, at a
/// time: before the first entry not yet started that is later, else after the
/// last of those queued (one with a time). The arrays but one move up past it,
/// and it is written in all of them.
/// The capture's death of the last unit has the entry's action, the
/// attacker's id and the direction it faces set (2, the id, the direction):
/// the others leave all three -1 (`!0`). The attacker's advance's fortifying
/// of the defender requests a return to idle after playback.
pub fn queue_animation(
	gs: &mut GameState,
	unit: i32,
	kind: i32,
	player: i32,
	time: u32,
	action: u32,
	by: u32,
	facing: u32,
	reset_or_interceptor_won: u8,
) {
	queue_entry(
		gs,
		unit,
		kind,
		player,
		reset_or_interceptor_won,
		action,
		by,
		facing,
		0,
		time,
		!0,
	);
}

/// The full entry point (mp_queue_animation, 0x0046b9f0) also carries
/// the auto-bombard flag and the intercepted bomber's ID.
pub fn queue_entry(
	gs: &mut GameState,
	unit: i32,
	kind: i32,
	player: i32,
	reset_or_interceptor_won: u8,
	action: u32,
	by: u32,
	facing: u32,
	auto_bombard: u8,
	time: u32,
	bomber: u32,
) {
	let queue = &mut gs.mp_peer.animation_queues;
	let count = queued(&queue.time);
	let i = (0..count)
		.position(|k| queue.started[k] == 0 && time < queue.time[k])
		.unwrap_or(count);
	for j in (i + 1..=count).rev() {
		shift_entry(queue, j as u32);
	}
	let i = i as u32;
	put(&mut queue.unit, i, unit);
	put(&mut queue.kind, i, kind);
	put(&mut queue.player, i, player);
	put(&mut queue.played, i, 0);
	put(
		&mut queue.reset_or_interceptor_won,
		i,
		reset_or_interceptor_won,
	);
	put(&mut queue.action, i, action as i32);
	put(&mut queue.by, i, by as i32);
	put(&mut queue.facing, i, facing as i32);
	put(&mut queue.auto_bombard, i, auto_bombard);
	put(&mut queue.time, i, time);
	put(&mut queue.bomber, i, bomber as i32);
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
	let queue = &mut gs.mp_peer.animation_queues;
	let count = queued(&queue.move_time);
	let later = (0..count).position(|k| queue.move_time[k] != 0 && time < queue.move_time[k]);
	if let Some(i) = later {
		// The next free entry from the one after, or the end of the arrays.
		let empty = (i + 1..QUEUE_ENTRIES)
			.find(|&k| queue.move_time[k] == 0)
			.unwrap_or(QUEUE_ENTRIES);
		for j in (i + 1..=empty).rev() {
			shift_move(queue, j as u32);
		}
	}
	let i = later.unwrap_or(count) as u32;
	put(&mut queue.move_unit, i, unit);
	put(&mut queue.move_x, i, x);
	put(&mut queue.move_y, i, y);
	put(&mut queue.move_step, i, step);
	put(&mut queue.move_follow, i, direction);
	put(&mut queue.move_fast, i, 0);
	put(&mut queue.move_done, i, 0);
	put(&mut queue.move_time, i, time);
	queue.moves_changed = 1;
}

/// Whether the queue of moves holds an entry of the unit of an id, as the
/// unit's move asks: all of its 0x2000 entries, used or not.
pub fn move_queued(gs: &GameState, unit: i32) -> bool {
	gs.mp_peer.animation_queues.move_unit.contains(&unit)
}

/// The same of the queue of animations.
pub fn animation_queued(gs: &GameState, unit: i32) -> bool {
	gs.mp_peer.animation_queues.unit.contains(&unit)
}

/// Remove this unit's entries from both queues (mp_forget_unit, 0x0046be70).
/// Unlike a full reset, this preserves the animation's started and auto-bombard
/// flags and the move queue's changed flag. Both paths preserve bomber IDs.
pub fn clean_unit_for_animation_queue(gs: &mut GameState, unit: i32) {
	let queue = &mut gs.mp_peer.animation_queues;
	for i in 0..QUEUE_ENTRIES {
		if queue.unit[i] == unit {
			queue.unit[i] = -1;
			queue.kind[i] = 0;
			queue.player[i] = -1;
			queue.action[i] = -1;
			queue.by[i] = -1;
			queue.facing[i] = -1;
			queue.time[i] = 0;
			queue.played[i] = 0;
			queue.reset_or_interceptor_won[i] = 0;
		}
		if queue.move_unit[i] == unit {
			queue.move_unit[i] = -1;
			queue.move_x[i] = -1;
			queue.move_y[i] = -1;
			queue.move_step[i] = 0;
			queue.move_time[i] = 0;
			queue.move_follow[i] = 0;
			queue.move_fast[i] = 0;
			queue.move_done[i] = 0;
		}
	}
}

/// Both queues emptied, as mp_reset (0x00468570..0x004685ff) clears them:
/// the moves' changed byte, then every entry's fields, the ids, players,
/// places, and directions -1 and the rest 0, except for the bomber IDs.
pub fn reset_queues(gs: &mut GameState) {
	let queue = &mut gs.mp_peer.animation_queues;
	queue.moves_changed = 0;
	queue.unit.fill(-1);
	queue.kind.fill(0);
	queue.player.fill(-1);
	queue.action.fill(-1);
	queue.by.fill(-1);
	queue.facing.fill(-1);
	queue.time.fill(0);
	queue.move_unit.fill(-1);
	queue.move_x.fill(-1);
	queue.move_y.fill(-1);
	queue.move_step.fill(0);
	queue.move_time.fill(0);
	queue.started.fill(0);
	queue.move_started.fill(0);
	queue.played.fill(0);
	queue.reset_or_interceptor_won.fill(0);
	queue.auto_bombard.fill(0);
	queue.move_follow.fill(0);
	queue.move_fast.fill(0);
	queue.move_done.fill(0);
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
		let queue = &gs.mp_peer.animation_queues;
		assert_eq!(&queue.unit[..4], &[1, 3, 2, -1]);
		assert_eq!(&queue.time[..4], &[100, 200, 300, 0]);
		assert_eq!(&queue.reset_or_interceptor_won[..3], &[0, 1, 0]);
		// The action is written but not moved up.
		assert_eq!(&queue.action[..3], &[-1, 2, -1]);
		assert!(animation_queued(&gs, 3));
		clean_unit_for_animation_queue(&mut gs, 3);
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
		let queue = &gs.mp_peer.animation_queues;
		assert_eq!(&queue.move_unit[..4], &[1, 3, 2, -1]);
		assert_eq!(queue.moves_changed, 1);
		assert!(move_queued(&gs, 2));
	}

	// Only the first six animations and four moves have been queued. Inserts
	// and removals must leave the rest of the parallel arrays untouched.
	fn check_unused_slots(queues: &Queues) {
		macro_rules! check_tail {
			($field:ident, $first:expr, $empty:expr) => {
				for i in $first..QUEUE_ENTRIES {
					assert_eq!(queues.$field[i], $empty, "{}[{i}]", stringify!($field));
				}
			};
		}
		check_tail!(unit, 6, -1);
		check_tail!(kind, 6, 0);
		check_tail!(player, 6, -1);
		check_tail!(time, 6, 0);
		check_tail!(started, 6, 0);
		check_tail!(played, 0, 0);
		check_tail!(reset_or_interceptor_won, 6, 0);
		check_tail!(action, 6, -1);
		check_tail!(by, 6, -1);
		check_tail!(facing, 6, -1);
		check_tail!(auto_bombard, 6, 0);
		check_tail!(bomber, 6, 0);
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
		gs.mp_peer.animation_queues.started[0] = 1;
		queue_entry(&mut gs, 4, 10, 2, 1, 5, 6, 7, 1, 50, 8);
		queue_animation(&mut gs, 5, 1, 3, 300, !0, !0, !0, 0);
		queue_animation(&mut gs, 6, 1, 3, 250, !0, !0, !0, 0);
		queue_move(&mut gs, 1, 3, 4, 2, 5, 100);
		queue_move(&mut gs, 2, 5, 6, 3, 1, 300);
		queue_move(&mut gs, 3, 7, 8, 4, 0, 200);
		gs.mp_peer.animation_queues.move_time[1] = 0;
		queue_move(&mut gs, 4, 9, 10, 5, 2, 150);
		queue_move(&mut gs, 5, 1, 1, 6, 3, 50);

		let queue = &gs.mp_peer.animation_queues;
		assert_eq!(&queue.unit[..7], &[1, 4, 3, 6, 2, 5, -1]);
		assert_eq!(&queue.kind[..6], &[6, 10, 7, 1, 3, 1]);
		assert_eq!(&queue.player[..6], &[0, 2, -1, 3, 1, 3]);
		assert_eq!(&queue.time[..7], &[100, 50, 200, 250, 300, 300, 0]);
		assert_eq!(&queue.started[..6], &[1, 0, 0, 0, 0, 0]);
		assert_eq!(&queue.reset_or_interceptor_won[..6], &[0, 1, 0, 0, 1, 0]);
		assert_eq!(&queue.action[..6], &[-1, 5, -1, -1, -1, -1]);
		assert_eq!(&queue.by[..6], &[-1, 6, -1, -1, 9, -1]);
		assert_eq!(&queue.facing[..6], &[-1, 7, -1, -1, 4, -1]);
		assert_eq!(&queue.auto_bombard[..6], &[0, 1, 0, 0, 0, 0]);
		assert_eq!(&queue.bomber[..6], &[-1, 8, -1, -1, -1, -1]);
		assert_eq!(&queue.move_unit[..5], &[5, 1, 4, 2, -1]);
		assert_eq!(&queue.move_x[..4], &[1, 3, 9, 5]);
		assert_eq!(&queue.move_y[..4], &[1, 4, 10, 6]);
		assert_eq!(&queue.move_step[..4], &[6, 2, 5, 3]);
		assert_eq!(&queue.move_time[..5], &[50, 100, 150, 300, 0]);
		assert_eq!(&queue.move_follow[..4], &[3, 5, 2, 1]);
		check_unused_slots(queue);
		assert_eq!(queue.moves_changed, 1);

		clean_unit_for_animation_queue(&mut gs, 3);
		clean_unit_for_animation_queue(&mut gs, 1);
		let queue = &gs.mp_peer.animation_queues;
		assert_eq!(&queue.unit[..6], &[-1, 4, -1, 6, 2, 5]);
		assert_eq!(&queue.kind[..6], &[0, 10, 0, 1, 3, 1]);
		assert_eq!(&queue.player[..6], &[-1, 2, -1, 3, 1, 3]);
		assert_eq!(&queue.time[..6], &[0, 50, 0, 250, 300, 300]);
		assert_eq!(&queue.started[..6], &[1, 0, 0, 0, 0, 0]);
		assert_eq!(&queue.action[..6], &[-1, 5, -1, -1, -1, -1]);
		assert_eq!(&queue.move_unit[..4], &[5, -1, 4, 2]);
		assert_eq!(&queue.move_x[..4], &[1, -1, 9, 5]);
		assert_eq!(&queue.move_y[..4], &[1, -1, 10, 6]);
		assert_eq!(&queue.move_step[..4], &[6, 0, 5, 3]);
		assert_eq!(&queue.move_time[..4], &[50, 0, 150, 300]);
		assert_eq!(&queue.move_follow[..4], &[3, 0, 2, 1]);
		assert_eq!(&queue.reset_or_interceptor_won[..6], &[0, 1, 0, 0, 1, 0]);
		assert_eq!(&queue.by[..6], &[-1, 6, -1, -1, 9, -1]);
		assert_eq!(&queue.facing[..6], &[-1, 7, -1, -1, 4, -1]);
		assert_eq!(&queue.auto_bombard[..6], &[0, 1, 0, 0, 0, 0]);
		assert_eq!(&queue.bomber[..6], &[-1, 8, -1, -1, -1, -1]);
		assert_eq!(queue.moves_changed, 1);
		check_unused_slots(queue);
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
		let queue = &gs.mp_peer.animation_queues;
		assert!(queue.unit.iter().all(|&v| v == -1));
		assert!(queue.kind.iter().all(|&v| v == 0));
		assert!(queue.player.iter().all(|&v| v == -1));
		assert!(queue.action.iter().all(|&v| v == -1));
		assert!(queue.by.iter().all(|&v| v == -1));
		assert!(queue.facing.iter().all(|&v| v == -1));
		assert!(queue.time.iter().all(|&v| v == 0));
		assert!(queue.started.iter().all(|&v| v == 0));
		assert!(queue.played.iter().all(|&v| v == 0));
		assert!(queue.reset_or_interceptor_won.iter().all(|&v| v == 0));
		assert!(queue.auto_bombard.iter().all(|&v| v == 0));
		assert!(queue.move_unit.iter().all(|&v| v == -1));
		assert!(queue.move_x.iter().all(|&v| v == -1));
		assert!(queue.move_y.iter().all(|&v| v == -1));
		assert!(queue.move_step.iter().all(|&v| v == 0));
		assert!(queue.move_time.iter().all(|&v| v == 0));
		assert!(queue.move_started.iter().all(|&v| v == 0));
		assert!(queue.move_follow.iter().all(|&v| v == 0));
		assert!(queue.move_fast.iter().all(|&v| v == 0));
		assert!(queue.move_done.iter().all(|&v| v == 0));
		assert_eq!(queue.moves_changed, 0);
		assert!(queue.bomber[6..].iter().all(|&v| v == 0));
		assert_eq!(&queue.bomber[..6], &[-1, 8, -1, -1, -1, -1]);
	}

	#[test]
	fn a_full_queue_keeps_to_its_arrays() {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		reset_queues(&mut gs);
		let queue = &mut gs.mp_peer.animation_queues;
		for (k, (time, move_time)) in queue
			.time
			.iter_mut()
			.zip(queue.move_time.iter_mut())
			.enumerate()
		{
			*time = 10 + k as u32;
			*move_time = 10 + k as u32;
		}
		queue_animation(&mut gs, 7, 6, 0, 1, !0, !0, !0, 0);
		queue_move(&mut gs, 7, 0, 0, 1, 3, 1);
		queue_move(&mut gs, 8, 0, 0, 1, 3, 0x10000);
		let queue = &gs.mp_peer.animation_queues;
		assert_eq!(queue.unit[0], 7);
		assert_eq!(queue.move_unit[0], 7);
		assert_eq!(queue.kind[0], 6);
	}
}

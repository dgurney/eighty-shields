//! The network game's queue of animations, arrays of 0x2000 in the network
//! object (C3X's p_mp_object), by the order they play in. The original
//! inlines its insertion wherever a battle queues an animation for the
//! other players. Its functions are `crate::unit::animation_queue`'s.

use civ3_base::Fields;

use crate::state::HeapArray;

/// The entries of each of the two queues.
pub const queue_entries: usize = 0x2000;

/// The two queues' arrays, in the network object from 0x2268 (mp_object's
/// queues_at) to its meetings: an entry's fields at the same index of each.
#[derive(Clone, Default, Fields)]
pub struct Queues {
	/// 0x00000 (mp_object+0x2268), set as it is taken: the queue of
	/// animations, by the order they play in (queue_animation).
	pub started: HeapArray<u8, queue_entries>,
	/// 0x02000, the unit's id, or -1 for none
	pub unit: HeapArray<i32, queue_entries>,
	/// 0x0a000, the Animation::Kind it plays
	pub kind: HeapArray<i32, queue_entries>,
	/// 0x12000, the player it is queued for, or -1
	pub player: HeapArray<i32, queue_entries>,
	/// 0x1a000, set as it plays
	pub played: HeapArray<u8, queue_entries>,
	/// 0x1c000, the attacker's advance's fortifying of the defender
	pub flag_b: HeapArray<u8, queue_entries>,
	/// 0x1e000, what its end sends (mp_play_animations' cases, 0 to 9) and
	/// how it plays: 1 to 9 as the unit's attack, an interception's message
	/// or none, the others as its kind; -1 for none. The insertion moves the
	/// other arrays but not this one.
	pub action: HeapArray<i32, queue_entries>,
	/// 0x26000, an action's other unit's id or a place's x
	pub by: HeapArray<i32, queue_entries>,
	/// 0x2e000, a direction or a place's y
	pub facing: HeapArray<i32, queue_entries>,
	/// 0x36000, what a unit's order (case 1) carries [what: not known]
	pub byte_38268: HeapArray<u8, queue_entries>,
	/// 0x38000, when it was queued, 0 for a free entry
	pub time: HeapArray<u32, queue_entries>,
	/// 0x40000: the queue of moves, after it (queue_move).
	pub move_started: HeapArray<u8, queue_entries>,
	/// 0x42000, the unit's id, or -1
	pub move_unit: HeapArray<i32, queue_entries>,
	/// 0x4a000, where it moves from
	pub move_x: HeapArray<i32, queue_entries>,
	/// 0x52000
	pub move_y: HeapArray<i32, queue_entries>,
	/// 0x5a000, the neighbour it moves to
	pub move_step: HeapArray<i32, queue_entries>,
	/// 0x62000, the direction it faces, which its animation takes as
	/// `follow`
	pub move_follow: HeapArray<u8, queue_entries>,
	/// 0x64000
	pub move_fast: HeapArray<u8, queue_entries>,
	/// 0x66000, set as it plays
	pub move_done: HeapArray<u8, queue_entries>,
	/// 0x68000
	pub move_time: HeapArray<u32, queue_entries>,
	/// 0x70000, set by a move queued, cleared as the animations start
	pub moves_changed: u8,
	/// 0x70004, an action 6's other unit's id
	pub other: HeapArray<i32, queue_entries>,
}

impl Queues {
	/// Where the queues start in the network object.
	pub const at: u32 = 0x2268;
}

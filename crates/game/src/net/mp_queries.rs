//! The network object's queries and changes that the rules' crate holds
//! (the others, which use the layer or the main screen, are the
//! interface's).

use crate::net::mp_object::MpObject;
use crate::net::net_queue::NetQueue;
use crate::state::GameState;
use crate::unit::UnitRef;
use crate::unit::animation_queue as mp;

impl NetQueue {
	/// (0x004845c0, net_queue_remove) The node at the cursor of the queue
	/// removed and deleted, where there is one: the first's makes the next the
	/// first and leaves the cursor at the deleted node (the original's, which its
	/// callers move on from at once: mp_forget_city's walk), any other's makes
	/// the node before it the cursor. Its one caller's walk sets the cursor
	/// in the queue and starts past the first node, so the cursor is a node
	/// of the queue, and the first's case is not reached.
	pub fn remove(&mut self) {
		let Some(current) = self.cursor else {
			return;
		};
		let first = self.head.expect("a queue with a cursor has a first node");
		if first == current {
			self.head = self.nodes[first].next;
			self.nodes.remove(current);
			return;
		}
		let mut before = first;
		while self.nodes[before].next != Some(current) {
			before = self.nodes[before]
				.next
				.expect("the cursor's node in the queue");
		}
		self.nodes[before].next = self.nodes[current].next;
		if let Some(cursor) = self.cursor {
			self.nodes.remove(cursor);
		}
		self.cursor = Some(before);
	}
}

impl MpObject {
	/// (0x0046f640, mp_due_step) The step from which a message made now is
	/// handled, two after this one (mp_message_make inlines it).
	pub fn due_step(&mut self) -> i32 {
		(self.step as u32).wrapping_add(2) as i32
	}

	/// (0x0046f650, mp_step_time) The ms since the step began, timeGetTime's.
	pub fn step_time(&mut self) -> u32 {
		civ3_core::timer::milliseconds().wrapping_sub(self.step_began)
	}

	/// (0x0046f7d0, mp_moves_held) Whether the unit with id `unit` has its moves
	/// held back: never, the original's answer whatever it is asked (its `xor
	/// al, al`), which the senders of a unit's moves test.
	pub fn moves_held(&mut self, unit: i32) -> bool {
		false
	}

	/// (0x0046be30, mp_holds_unit) Whether the queue of animations holds an
	/// entry of the unit (mp::animation_queued, all 0x2000 entries).
	pub fn holds_unit(gs: &mut GameState, unit: UnitRef) -> bool {
		mp::animation_queued(gs, gs.units[unit].id)
	}

	/// (0x0046b9f0, mp_queue_animation) An animation of the unit queued for the
	/// other players' screens (mp::queue_entry), of none where there is no unit;
	/// its name was mp_send_unit_animation, but it sends nothing.
	pub fn queue_animation(
		gs: &mut GameState,
		unit: Option<UnitRef>,
		kind: i32,
		player: i32,
		flag_b: u8,
		apart: i32,
		by: i32,
		facing: i32,
		flag_c: u8,
		time: u32,
		last: i32,
	) {
		let Some(unit) = unit else {
			return;
		};
		let id = gs.units[unit].id;
		mp::queue_entry(
			gs,
			id,
			kind,
			player,
			flag_b,
			apart as u32,
			by as u32,
			facing as u32,
			flag_c,
			time,
			last as u32,
		);
	}

	/// (0x0046be70, mp_forget_unit) The unit with id `unit` out of both queues
	/// (mp::forget_unit), which are the network object's own.
	pub fn forget_unit(gs: &mut GameState, unit: i32) {
		mp::forget_unit(gs, unit);
	}

	/// (0x00469590, mp_unit_busy) Whether the unit with id `unit` is busy with
	/// the network game's actions: where the unit list holds it and it is not
	/// network_ready; 1 or 0 in eax.
	pub fn unit_busy(gs: &mut GameState, unit: i32) -> i32 {
		match gs.unit_list.object(unit) {
			Some(u) if gs.units[u].network_ready == 0 => 1,
			_ => 0,
		}
	}
}

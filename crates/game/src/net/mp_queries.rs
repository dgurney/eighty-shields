//! The network object's queries and changes that the rules' crate holds
//! (the others, which use the layer or the main screen, are the
//! interface's).

use crate::net::civ3_peer::Civ3Peer;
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
	pub fn remove_current(&mut self) {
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

impl Civ3Peer {
	/// The first eligible turn slice for a new message (0x0046f640).
	pub fn due_turn_slice(&mut self) -> i32 {
		(self.turn_slice as u32).wrapping_add(2) as i32
	}

	/// (0x0046f650, Civ3Peer::GetTimeStamp) The ms since the step began, timeGetTime's.
	pub fn time_stamp(&mut self) -> u32 {
		civ3_core::timer::milliseconds().wrapping_sub(self.turn_slice_started_at)
	}

	/// (0x0046f7d0, mp_moves_held) Whether a unit has its moves held back:
	/// never, the original's answer whatever it is asked (its `xor
	/// al, al`), which the senders of a unit's moves test.
	pub fn moves_held(&mut self) -> bool {
		false
	}

	/// (0x0046be30, Civ3Peer::UnitInAnimationArray) Whether the queue of animations holds an
	/// entry of the unit (mp::animation_queued, all 0x2000 entries).
	pub fn unit_in_animation_array(gs: &mut GameState, unit: UnitRef) -> bool {
		mp::animation_queued(gs, gs.units[unit].id)
	}

	/// (0x0046b9f0, Civ3Peer::AddAnimation) An animation of the unit queued for the
	/// other players' screens (mp::queue_entry), of none where there is no unit;
	/// its name was mp_send_unit_animation, but it sends nothing.
	pub fn add_animation(
		gs: &mut GameState,
		unit: Option<UnitRef>,
		kind: i32,
		player: i32,
		reset_or_interceptor_won: u8,
		action: i32,
		by: i32,
		facing: i32,
		auto_bombard: u8,
		time: u32,
		bomber: i32,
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
			reset_or_interceptor_won,
			action as u32,
			by as u32,
			facing as u32,
			auto_bombard,
			time,
			bomber as u32,
		);
	}

	/// (0x0046be70, Civ3Peer::CleanUnitForAnimationQueue) The unit with id `unit` out of both queues
	/// (mp::forget_unit), which are the network object's own.
	pub fn clean_unit_for_animation_queue(gs: &mut GameState, unit: i32) {
		mp::clean_unit_for_animation_queue(gs, unit);
	}

	/// (0x00469590, Civ3Peer::IsInCombat) Whether the unit with id `unit` is busy with
	/// the network game's actions: where the unit list holds it and it is not
	/// network_ready; 1 or 0 in eax.
	pub fn is_in_combat(gs: &mut GameState, unit: i32) -> i32 {
		match gs.unit_list.object(unit) {
			Some(u) if gs.units[u].network_ready == 0 => 1,
			_ => 0,
		}
	}
}

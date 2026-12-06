//! The network game's players' records (`mp_player_records`), one per
//! player from the barbarians' on, which a hotseat game's players come from
//! too. The fields that hand-written code reads, from the custom leader's
//! name to the kind of player. The records stay in the network layer's
//! state; the rules reach them through `Network::mp_player_record`.
//!
//! A record starts with its machine's DirectPlay id, the dword before
//! `mp_player_records`, which names the record's second field, the leader's
//! name: record(c, k) is the whole record k. The setup's messages carry
//! records whole, and its code fills them as the record's constructor
//! (0x00484830, 0x00495fa0) does.

use civ3_base::{Fields, FixedString};

pub const size: u32 = 0x63c;
/// Its machine's DirectPlay id in the session, in the dword before the
/// record: none (0) where no machine plays it. mp_message_send addresses a
/// message to the machine of a record (1 to 8) by it (0x0047b4c6).
pub const id_before: u32 = 4;
/// The player that the machine plays.
pub const player_at: u32 = 0x62c;
/// The setup's slot of the record, by which the reply check finds the
/// machine of a slot (0x0046e95e) [what: who sets it].
pub const slot_at: u32 = 0x61c;
pub const machines: u32 = 8;
/// The setup's records: the barbarians' (0), which no machine plays, and
/// the eight machines'; and all of them, one per player, which the setup's
/// loops up to the map's count of civilizations reach
/// (mp_session_take_leader_civs) and mp_player_records_clear clears
/// (0x00485870).
pub const records: u32 = machines + 1;
pub const all: u32 = 32;
/// The records the static initialiser constructs (0x0048467a), from the
/// barbarians' on.
pub const count: u32 = 33;

// Who plays a record's player (`kind`): nobody, a slot the host closed, the
// AI, a person at the host's machine [guess: a hotseat game's, which the
// setup's type change turns into the AI or a machine's, 0x004905aa], and a
// person at a machine of the session (a new machine's, 0x004918f0). The
// game's start counts 0 and 1 out of the game and 3 and 4 as people
// (0x0048df7e, 0x0048e031).
pub const open: i32 = 0;
pub const closed: i32 = 1;
pub const ai: i32 = 2;
pub const person: i32 = 3;
pub const remote: i32 = 4;

/// The record as the constructor makes it (0x00484830): no id, the texts
/// empty, the slot and the civilization none (-1), the leader the first.
#[derive(Clone, Default, Fields)]
#[layout(size = 0x63c)]
pub struct Record {
	/// 0x000, the machine's DirectPlay id, 0 for none
	pub id: u32,
	/// 0x004, the leader's name
	pub name: FixedString<0x104>,
	/// 0x108
	pub formal_name: FixedString<0x104>,
	/// 0x20c
	pub noun: FixedString<0x104>,
	/// 0x310
	pub adjective: FixedString<0x104>,
	/// 0x414
	pub title: FixedString<0x104>,
	/// 0x518
	pub gender: i32,
	/// 0x51c, emptied as a machine joins (0x004918b1) [what: not known]
	pub unknown_51c: FixedString<0x104>,
	/// 0x620, its own index among the records, which a message of it
	/// carries (net::SetupPlayerMessage), -1 from the constructor
	pub slot: i32,
	/// 0x624, the person's ready state, which cancels the countdown where
	/// it is clear (0x0048bb70)
	pub ready: u8,
	/// 0x628, 2 from the constructor and as a machine joins [what: not
	/// known]
	pub unknown_628: i32,
	/// 0x62c, a RACE index, the count of them for a random one, -1 for none
	pub civ: i32,
	/// 0x630, the leader the record takes, from 1 (the scenario's LEAD
	/// record less one)
	pub player: i32,
	/// 0x634, who plays it
	pub kind: i32,
	/// 0x638, the game's preference bit 17 that this machine had as its
	/// record came (0x00490933) [what: which preference]
	pub repeat_unit_production: u8,
}

impl Record {
	/// The constructor (0x00484830, which the setup's message of a player
	/// constructs its record with, 0x0048fb69; and its copy 0x00495fa0,
	/// which the records' arrays are constructed with): the fields reset()
	/// writes, the rest zero. Its destructor is empty.
	pub fn new() -> Self {
		let mut record = Self::default();
		record.reset();
		record
	}

	/// The constructor's fields (0x00484830), which a record emptied takes
	/// too (0x004916c1, 0x0049170b).
	pub fn reset(&mut self) {
		self.id = 0;
		self.name.chars[0] = 0;
		self.formal_name.chars[0] = 0;
		self.noun.chars[0] = 0;
		self.adjective.chars[0] = 0;
		self.title.chars[0] = 0;
		self.gender = 0;
		self.unknown_51c.chars[0] = 0;
		self.slot = -1;
		self.ready = 0;
		self.unknown_628 = 2;
		self.civ = -1;
		self.kind = open;
		self.player = 1;
		self.repeat_unit_production = 0;
	}

	/// A person plays it, at a machine of the session or at the host's.
	pub fn human(&self) -> bool {
		self.kind == remote || self.kind == person
	}
}

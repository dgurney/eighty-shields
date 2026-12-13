//! The setup's messages (the kinds 1 to 8, 0x4c, 0x4d, 0x69, 0x6a, 0x6f and
//! 0x70), which the staging screen's poll passes to its handler
//! (mp_session_handle, 0x00490400), and the resynchronisation's saved game
//! (kind 0x54), which the received messages' poll passes to its own
//! (mp_apply_resynch, 0x00478eb0) but no code makes: one layout per kind,
//! each the head and the fields that its sender writes (0x54's, those its
//! handler reads). The setup's countdown (3) and the session's being full
//! (8) are heads alone (MessageHead), and kind 7 no code makes;
//! mp_session_handle's table sends it to its default case (0x004913ab).
//!
//! The messages that carry a file (the saved game, the rules, the scenario,
//! the resynchronisation's saved game) are their fixed fields here, the
//! file's bytes after them from `data_at`, as many as the head's size
//! says.

use civ3_base::{Fields, FixedString};
use civ3_game::net::message::MessageHead;
use civ3_game::net::mp_player::{self, PlayerData};

use crate::net::messages::messages;
use crate::net::mp_setup::SessionData;

/// A player's record (mp_send_player, 0x0048fb30), its slot in the record's
/// own `slot`: the receiver puts it in that slot (0x0049092a).
#[derive(Clone, Default, Fields)]
pub struct SetupPlayerMessage {
	/// 0x000
	pub head: MessageHead,
	/// 0x030
	pub record: PlayerData,
}

/// The host's setup, whole (mp_send_game_setup, 0x0048fa60).
#[derive(Clone, Debug, Default, Fields)]
pub struct SetupGameMessage {
	/// 0x000
	pub head: MessageHead,
	/// 0x030
	pub setup: SessionData,
}

/// A line of the staging screen's log and its colour: a machine joined or
/// left (0x004917c0, 0x00491be0) or a person's chat (0x00492c10). The senders
/// copy the text to its NUL; the receiver hands it to the log
/// (mp_session_add_line, 0x00491460), whose copy stops at the NUL too.
#[derive(Clone, Debug, Default, Fields)]
pub struct SetupChatMessage {
	/// 0x000
	pub head: MessageHead,
	/// 0x030
	pub text: FixedString<0x104>,
	/// 0x134
	pub colour: u32,
}

/// A machine left (0x00491be0): the slot of its record, which the receiver
/// empties (mp_session_remove_player, 0x00491590).
#[derive(Clone, Debug, Default, Fields)]
pub struct SetupLeaveMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub slot: i32,
}

/// The saved game the setup starts from, compressed (mp_send_save_file,
/// 0x00493300): the file's bytes from `data_at`, as many as the head's size
/// less the head.
#[derive(Clone, Debug, Default, Fields)]
pub struct SetupSaveMessage {
	/// 0x00
	pub head: MessageHead,
}

impl SetupSaveMessage {
	/// 0x30, the file's first byte
	pub const DATA_AT: u32 = 0x30;
}

/// The host's rules (mp_send_rules_file, 0x00493480), compressed: whether
/// they are the defaults, the file's size, and its bytes from `data_at`.
/// The sender makes the head itself, its size and kind only, and the
/// message a byte longer than the file (0x004934ff), which nothing writes
/// or reads.
#[derive(Clone, Debug, Default, Fields)]
pub struct RulesFileMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30, 1 where the setup's scenario has no rules of its own
	/// (game_has_setup_kind(2))
	pub defaults: i32,
	/// 0x34
	pub size: u32,
}

impl RulesFileMessage {
	/// 0x38, the file's first byte
	pub const DATA_AT: u32 = 0x38;
	/// The bytes past the head and the fields: the file's and the one more.
	pub const EXTRA: u32 = 0x39;
}

/// The host's scenario (mp_send_scenario_file, 0x004935b0), compressed: its
/// path, as lstrcpynA copies it (to its NUL, of at most 0x103 characters),
/// the file's size and its bytes from `data_at`; made as the rules' are, a
/// byte longer.
#[derive(Clone, Debug, Default, Fields)]
pub struct ScenarioFileMessage {
	/// 0x000
	pub head: MessageHead,
	/// 0x030, globals::scenario_file
	pub path: FixedString<0x104>,
	/// 0x134
	pub size: u32,
}

impl ScenarioFileMessage {
	/// 0x138, the file's first byte
	pub const DATA_AT: u32 = 0x138;
	pub const EXTRA: u32 = 0x139;
}

/// The saved game of a resynchronisation (no maker found): its bytes from
/// `data_at`, the head's size less the head, which the receiver loads
/// (mp_apply_resynch).
#[derive(Clone, Debug, Default, Fields)]
pub struct ResynchMessage {
	/// 0x00
	pub head: MessageHead,
}

impl ResynchMessage {
	/// 0x30, the file's first byte
	pub const DATA_AT: u32 = 0x30;
}

/// A machine has the game's files (to every machine, from the handler of
/// kinds 2, 6, 0x4c, 0x4d and 0x6f): its record's slot. The receiver marks
/// the machines of slots 1 to it ready (0x004910b8), or all of them for 0,
/// which is the host's or a hotseat game's (mp_local_player_slot's 0).
#[derive(Clone, Debug, Default, Fields)]
pub struct SetupReadyMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub slot: i32,
}

/// Every record (mp_send_records, 0x0048f7d0), which the receiver takes
/// whole.
#[derive(Clone, Default, Fields)]
pub struct SetupRecordsMessage {
	/// 0x000
	pub head: MessageHead,
	/// 0x030
	pub records: [PlayerData; mp_player::RECORDS as usize],
}

impl SetupRecordsMessage {
	/// (0x004966f0, SetupRecordsMessage::copy_record) Record `k` of the
	/// message, copied.
	pub fn copy_record(&self, k: i32) -> PlayerData {
		self.records[k as usize].clone()
	}
}

/// The host's question to a machine whether it has the setup's saved game
/// (mp_session_poll): its path, as strcpy copies it, and the game's GUID.
#[derive(Clone, Debug, Default, Fields)]
pub struct SaveQueryMessage {
	/// 0x000
	pub head: MessageHead,
	/// 0x030, globals::mp_load_path
	pub path: FixedString<0x104>,
	/// 0x134, globals::save_guid
	pub guid: [u8; 16],
}

/// The machine's answer (to the host): its slot, and whether it lacks the
/// saved game, a byte, which the host then sends it (0x00491301).
#[derive(Clone, Debug, Default, Fields)]
pub struct SaveReplyMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub slot: i32,
	/// 0x34
	pub missing: u8,
}

messages! {
	SetupPlayerMessage => SetupPlayer,
	SetupGameMessage => SetupGame,
	SetupChatMessage => SetupChat,
	SetupLeaveMessage => SetupLeave,
	SetupSaveMessage => SetupSave,
	RulesFileMessage => RulesFile,
	ScenarioFileMessage => ScenarioFile,
	ResynchMessage => Resynch,
	SetupReadyMessage => SetupReady,
	SetupRecordsMessage => SetupRecords,
	SaveQueryMessage => SaveQuery,
	SaveReplyMessage => SaveReply,
}

//! The layouts of the session's messages, which the poll (0x00468b70) acts
//! on at once, and of those that the poll's functions make (`net::poll`):
//! one per kind, each the head and the fields that its senders write, as
//! `net::messages`' are. A kind of a head alone has none.

use civ3_base::{Fields, FixedString};
use civ3_game::net::message::MessageHead;

use crate::net::messages::messages;

/// A go's reply (the host's 0x00467f00 and a client's go, 0x00468d9a): the
/// player replying (the screen player), its step, and a draw of the game's
/// generator below 0x400 (random_int's, its low word), which the receiver
/// checks against the other replies of the step (0x0046f020).
#[derive(Clone, Debug, Default, Fields)]
pub struct TurnDoneMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub step: i32,
	/// 0x38
	pub draw: i32,
}

/// A turn's end (the step's, 0x00469233 and 0x004692de; mp_send_end_turn's):
/// the player whose turn ended.
#[derive(Clone, Debug, Default, Fields)]
pub struct EndTurnMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
}

/// A turn's begin (the host's poll, 0x00467e1e), due three steps on rather
/// than two: the player whose turn begins.
#[derive(Clone, Debug, Default, Fields)]
pub struct TurnBeginMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
}

/// The latency (the host's reply to a go reply, 0x0046ebf0): the ms that the
/// receiver adds to its steps' delay (Civ3Peer::turn_slice_ms), 10 or 20 to a
/// machine behind or -10 to every machine; and a reserved word sent as -1.
#[derive(Clone, Debug, Default, Fields)]
pub struct MeteringMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub ms: i32,
	/// 0x34
	pub reserved: i32,
}

/// A chat (0x00472410, DiplomacyWindow::send_dialog): the player, then the text
/// to its NUL, which the poll gives the message log (0x00554050).
#[derive(Clone, Debug, Default, Fields)]
pub struct DialogMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub text: FixedString<0x100>,
}

/// A player dropped (0x00475de0): the record (1 to 8) whose name the poll
/// copies into the setup's slots.
#[derive(Clone, Debug, Default, Fields)]
pub struct DropPlayerMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub slot: i32,
}

/// An audience asked for (mp_send_contact_civ, 0x004726a0): the player who asks
/// and the one asked, on whose machine the poll answers it (0x00477740).
#[derive(Clone, Debug, Default, Fields)]
pub struct ContactCivMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub asker: i32,
	/// 0x34
	pub asked: i32,
}

/// An audience's answer (0x00477740), to the asker's machine: the audience's
/// players, and the answer (AudienceAnswer).
#[derive(Clone, Debug, Default, Fields)]
pub struct DiplomacyResponseMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub asker: i32,
	/// 0x34
	pub asked: i32,
	/// 0x38
	pub answer: i32,
}

/// What the asked player's machine answers an audience (0x00477740): met, the
/// person refused or gave no answer, refused for twenty turns (the person's
/// third choice, which also makes the asker wait twenty turns before asking
/// again), the diplomacy screen open there already, or its screens busy; the
/// asker's machine shows each refusal's text (0x00477a30).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(i32)]
pub enum AudienceAnswer {
	Met = 0,
	Refused = 1,
	TwentyTurns = 2,
	InDiplomacy = 3,
	Busy = 4,
}

/// An audience's end (mp_send_diplo_exit, 0x004728b0, to the player's
/// machine and to its own): the player whose audience ends. An audience's
/// reply that was accepted where the asker's machine cannot open the
/// diplomacy screen sends one too (0x00477a30), with the index of a record
/// there instead, the record whose slot is the asked player's (0x00477aef):
/// the original's, kept.
#[derive(Clone, Debug, Default, Fields)]
pub struct DiploExitMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
}

/// A pause or its end (0x00474f20): the player who paused or resumed the game
/// (-1 for the pause of a resynchronisation by saved game), and the pauses it
/// has left (Civ3Peer+0x208c's by player), which the log shows.
#[derive(Clone, Debug, Default, Fields)]
pub struct PauseMessage {
	/// 0x00
	pub head: MessageHead,
	/// 0x30
	pub player: i32,
	/// 0x34
	pub pauses_left: i32,
}

messages! {
	TurnDoneMessage => TurnDone,
	EndTurnMessage => EndTurn,
	TurnBeginMessage => TurnBegin,
	MeteringMessage => Metering,
	DialogMessage => Dialog,
	DropPlayerMessage => DropPlayer,
	ContactCivMessage => ContactCiv,
	DiplomacyResponseMessage => DiplomacyResponse,
	DiploExitMessage => DiploExit,
	PauseMessage => Pause,
}

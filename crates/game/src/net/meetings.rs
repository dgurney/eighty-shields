//! What the start of an AI's turn leaves for this machine's person in a
//! network game (`crate::player::player_turn`), which the game poll hands
//! on once the screens are free (`civ3_ui::net::poll`): the meetings the
//! AIs ask for (`mp_meetings`, at the network object's
//! MpObject::meetings_at) and the deal one offers (`mp_pending_deal`,
//! MpObject::pending_deal_at).

use civ3_base::Fields;

use crate::player::TripleList;

/// By the AI's id, whether it asks for a meeting (bytes), and from 0xc the
/// meeting's kind (dwords, which the bytes past 12 players overlap): the
/// meeting (MeetingKind).
#[derive(Clone, Default, Fields)]
pub struct MpMeetings {
	/// 0x00
	pub asked: [u8; 0xc],
	/// 0x0c
	pub kinds: [i32; 32],
}

/// The kinds of a meeting: the AI's own (player_hold_meeting), its threat to
/// the person's units in its land (player_ai_threaten_intruder) and its
/// warning of them (player_ai_warn_intruder).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(i32)]
pub enum MeetingKind {
	meeting = 0,
	threat = 1,
	warning = 2,
}

/// An AI's deal offered to this machine's person (one at a time): its
/// diplomacy screen's message, argument and the AI, three flags, and the
/// deal's two lists of items.
#[derive(Default, Fields)]
pub struct MpPendingDeal {
	/// 0x00
	pub open: u8,
	/// 0x04
	pub message: i32,
	/// 0x08
	pub arg: i32,
	/// 0x0c
	pub civ: i32,
	/// 0x10
	pub no_audience: u8,
	/// 0x11
	pub meeting: u8,
	/// 0x12
	pub their_proposal: u8,
	/// 0x14
	pub our_offers: TripleList,
	/// 0x24
	pub their_offers: TripleList,
}

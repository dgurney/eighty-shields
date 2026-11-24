// What the start of an AI's turn leaves for this machine's person in a
// network game (civ3/game/player_turn.cpp), which the game poll hands on once
// the screens are free (civ3/net/poll.cpp): the meetings the AIs ask for
// (globals::mp_meetings, at the network object's MpObject::meetings_at) and
// the deal one offers (globals::mp_pending_deal, MpObject::pending_deal_at).
#pragma once

#include "civ3/guest/override.h"
#include "civ3/game/player.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3::net {

// By the AI's id, whether it asks for a meeting (bytes), and from 0xc the
// meeting's kind (dwords, which the bytes past 12 players overlap): the
// meeting (MeetingKind).
struct MpMeetingsLayout {
	uint8_t asked[0xc];                // 0x00
	int32_t kinds[32];                 // 0x0c
};
static_assert(offsetof(MpMeetingsLayout, kinds) == 0x0c);
static_assert(sizeof(MpMeetingsLayout) == 0x8c);

struct MpMeetings : View<MpMeetings, MpMeetingsLayout> {
	using View::View;
	CIV3_FIELDS(asked, kinds)
};

// The kinds of a meeting: the AI's own (player_hold_meeting), its threat to
// the person's units in its land (player_ai_threaten_intruder) and its
// warning of them (player_ai_warn_intruder).
enum class MeetingKind : int32_t { meeting = 0, threat = 1, warning = 2 };

// An AI's deal offered to this machine's person (one at a time): its
// diplomacy screen's message, argument and the AI, three flags, and the
// deal's two lists of items.
struct MpPendingDealLayout {
	uint8_t open;                      // 0x00
	uint8_t pad0[3];
	int32_t message;                   // 0x04
	int32_t arg;                       // 0x08
	int32_t civ;                       // 0x0c
	uint8_t no_audience;               // 0x10
	uint8_t meeting;                   // 0x11
	uint8_t their_proposal;            // 0x12
	uint8_t pad1;
	embed<TripleList> our_offers;      // 0x14
	embed<TripleList> their_offers;    // 0x24
};
static_assert(offsetof(MpPendingDealLayout, message) == 0x04);
static_assert(offsetof(MpPendingDealLayout, no_audience) == 0x10);
static_assert(offsetof(MpPendingDealLayout, our_offers) == 0x14);
static_assert(offsetof(MpPendingDealLayout, their_offers) == 0x24);
static_assert(sizeof(MpPendingDealLayout) == 0x34);

struct MpPendingDeal : View<MpPendingDeal, MpPendingDealLayout> {
	using View::View;
	CIV3_FIELDS(open, message, arg, civ, no_audience, meeting, their_proposal, our_offers, their_offers)
};

CIV3_GLOBAL(the_meetings, mp_meetings, MpMeetings);
CIV3_GLOBAL(the_pending_deal, mp_pending_deal, MpPendingDeal);

} // namespace civ3::net

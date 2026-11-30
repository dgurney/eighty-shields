// The layouts of the session's messages, which the poll (0x00468b70) acts on
// at once, and of those that the poll's functions make (civ3/net/poll.cpp):
// one per kind (net/message.h), each the head and the fields that its
// senders write, as senders.h's are. A kind of a head alone has none.
#pragma once

#include "civ3/net/message.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3::net {

// A go's reply (the host's 0x00467f00 and a client's go, 0x00468d9a): the
// player replying (the screen player), its step, and a draw of the game's
// generator below 0x400 (random_int's, its low word), which the receiver
// checks against the other replies of the step (0x0046f020).
struct GoReplyMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t step;                      // 0x34
	int32_t draw;                      // 0x38
	CIV3_FIELDS(head, player, step, draw)
	static constexpr MessageKind kind = MessageKind::go_reply;
};
static_assert(offsetof(GoReplyMessage, step) == 0x34);
static_assert(sizeof(GoReplyMessage) == 0x3c);

// A turn's end (the step's, 0x00469233 and 0x004692de; mp_send_end_turn's):
// the player whose turn ended.
struct EndTurnMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::end_turn;
};
static_assert(sizeof(EndTurnMessage) == 0x34);

// A turn's begin (the host's poll, 0x00467e1e), due three steps on rather
// than two: the player whose turn begins.
struct TurnBeginMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::turn_begin;
};
static_assert(sizeof(TurnBeginMessage) == 0x34);

// The latency (the host's reply to a go reply, 0x0046ebf0): the ms that the
// receiver adds to its steps' delay (MpObject::latency), 10 or 20 to a
// machine behind or -10 to every machine; and -1 [what: nothing reads it].
struct LatencyMessage {
	MessageHead head;           // 0x00
	int32_t ms;                        // 0x30
	int32_t unknown_34;                // 0x34
	CIV3_FIELDS(head, ms, unknown_34)
	static constexpr MessageKind kind = MessageKind::latency;
};
static_assert(sizeof(LatencyMessage) == 0x38);

// A chat (0x00472410, diplomacy_form_send_chat): the player, then the text
// to its NUL, which the poll gives the message log (0x00554050).
struct ChatMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	FixedString<0x100> text;           // 0x34
	CIV3_FIELDS(head, player, text)
	static constexpr MessageKind kind = MessageKind::chat;
};
static_assert(offsetof(ChatMessage, text) == 0x34);
static_assert(sizeof(ChatMessage) == 0x134);

// A slot joined (0x00475de0): the record (1 to 8) whose name the poll
// copies into the setup's slots.
struct SlotJoinedMessage {
	MessageHead head;           // 0x00
	int32_t slot;                      // 0x30
	CIV3_FIELDS(head, slot)
	static constexpr MessageKind kind = MessageKind::slot_joined;
};
static_assert(sizeof(SlotJoinedMessage) == 0x34);

// An audience asked for (mp_send_audience, 0x004726a0): the player who asks
// and the one asked, on whose machine the poll answers it (0x00477740).
struct AudienceMessage {
	MessageHead head;           // 0x00
	int32_t asker;                     // 0x30
	int32_t asked;                     // 0x34
	CIV3_FIELDS(head, asker, asked)
	static constexpr MessageKind kind = MessageKind::audience;
};
static_assert(sizeof(AudienceMessage) == 0x38);

// An audience's answer (0x00477740), to the asker's machine: the audience's
// players, and the answer (AudienceAnswer).
struct AudienceReplyMessage {
	MessageHead head;           // 0x00
	int32_t asker;                     // 0x30
	int32_t asked;                     // 0x34
	int32_t answer;                    // 0x38
	CIV3_FIELDS(head, asker, asked, answer)
	static constexpr MessageKind kind = MessageKind::audience_reply;
};
static_assert(sizeof(AudienceReplyMessage) == 0x3c);

// What the asked player's machine answers an audience (0x00477740): met, the
// person refused or gave no answer, refused for twenty turns (the person's
// third choice, which also makes the asker wait twenty turns before asking
// again), the diplomacy screen open there already, or its screens busy; the
// asker's machine shows each refusal's text (0x00477a30).
enum class AudienceAnswer : int32_t { met = 0, refused = 1, twenty_turns = 2, in_diplomacy = 3, busy = 4 };

// An audience's end (mp_send_end_audience, 0x004728b0, to the player's
// machine and to its own): the player whose audience ends. An audience's
// reply that was accepted where the asker's machine cannot open the
// diplomacy screen sends one too (0x00477a30), with the index of a record
// there instead, the record whose slot is the asked player's (0x00477aef):
// the original's, kept.
struct EndAudienceMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::end_audience;
};
static_assert(sizeof(EndAudienceMessage) == 0x34);

// A pause or its end (0x00474f20): the player who paused or resumed the game
// (-1 for the pause of a resynchronisation by saved game), and the pauses it
// has left (mp_object+0x208c's by player), which the log shows.
struct PauseMessage {
	MessageHead head;           // 0x00
	int32_t player;                    // 0x30
	int32_t pauses_left;               // 0x34
	CIV3_FIELDS(head, player, pauses_left)
	static constexpr MessageKind kind = MessageKind::pause;
};
static_assert(sizeof(PauseMessage) == 0x38);

} // namespace civ3::net

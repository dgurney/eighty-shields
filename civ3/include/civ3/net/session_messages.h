// The layouts of the session's messages, which the poll (0x00468b70) acts on
// at once, and of those that the poll's functions make (civ3/net/poll.cpp):
// one per kind (net/message.h), each the head and the fields that its
// senders write, as senders.h's are. A kind of a head alone has none.
#pragma once

#include "civ3/net/message.h"
#include "civ3/view.h"

#include <cstdint>

namespace civ3::net {

// A go's reply (the host's 0x00467f00 and a client's go, 0x00468d9a): the
// player replying (the screen player), its step, and a draw of the game's
// generator below 0x400 (random_int's, its low word), which the receiver
// checks against the other replies of the step (0x0046f020).
struct GoReplyMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	int32_t step;                      // 0x34
	int32_t draw;                      // 0x38
};
static_assert(offsetof(GoReplyMessageLayout, step) == 0x34);
static_assert(sizeof(GoReplyMessageLayout) == 0x3c);

struct GoReplyMessage : View<GoReplyMessage, GoReplyMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, step, draw)
	static constexpr MessageKind kind = MessageKind::go_reply;
};

// A turn's end (the step's, 0x00469233 and 0x004692de; mp_send_end_turn's):
// the player whose turn ended.
struct EndTurnMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
};
static_assert(sizeof(EndTurnMessageLayout) == 0x34);

struct EndTurnMessage : View<EndTurnMessage, EndTurnMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::end_turn;
};

// A turn's begin (the host's poll, 0x00467e1e), due three steps on rather
// than two: the player whose turn begins.
struct TurnBeginMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
};
static_assert(sizeof(TurnBeginMessageLayout) == 0x34);

struct TurnBeginMessage : View<TurnBeginMessage, TurnBeginMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player)
	static constexpr MessageKind kind = MessageKind::turn_begin;
};

// The latency (the host's reply to a go reply, 0x0046ebf0): the ms that the
// receiver adds to its steps' delay (MpObject::latency), 10 or 20 to a
// machine behind or -10 to every machine; and -1 [what: nothing reads it].
struct LatencyMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t ms;                        // 0x30
	int32_t unknown_34;                // 0x34
};
static_assert(sizeof(LatencyMessageLayout) == 0x38);

struct LatencyMessage : View<LatencyMessage, LatencyMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, ms, unknown_34)
	static constexpr MessageKind kind = MessageKind::latency;
};

// A chat (0x00472410, diplomacy_form_send_chat): the player, then the text
// to its NUL, which the poll gives the message log (0x00554050).
struct ChatMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t player;                    // 0x30
	char text[0x100];                  // 0x34
};
static_assert(offsetof(ChatMessageLayout, text) == 0x34);
static_assert(sizeof(ChatMessageLayout) == 0x134);

struct ChatMessage : View<ChatMessage, ChatMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, player, text)
	static constexpr MessageKind kind = MessageKind::chat;
};

// A slot joined (0x00475de0): the record (1 to 8) whose name the poll
// copies into the setup's slots.
struct SlotJoinedMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t slot;                      // 0x30
};
static_assert(sizeof(SlotJoinedMessageLayout) == 0x34);

struct SlotJoinedMessage : View<SlotJoinedMessage, SlotJoinedMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, slot)
	static constexpr MessageKind kind = MessageKind::slot_joined;
};

} // namespace civ3::net

// The setup's messages (net/message.h's kinds 1 to 8, 0x4c, 0x4d, 0x69,
// 0x6a, 0x6f and 0x70), which the staging screen's poll passes to its
// handler (mp_session_handle, 0x00490400), and the resynchronisation's saved
// game (kind 0x54), which the received messages' poll passes to its own
// (mp_apply_resynch, 0x00478eb0) but no code makes: one layout per kind, each
// the head and the fields that its sender writes (0x54's, those its handler
// reads). The setup's countdown (3) and the session's being full (8) are
// heads alone (MessageHead), and kind 7 no code makes; mp_session_handle's
// table sends it to its default case (0x004913ab).
#pragma once

#include "civ3/net/message.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/mp_setup.h"
#include "civ3/guest/view.h"

namespace civ3::net {

// A player's record (mp_send_player, 0x0048fb30), its slot in the record's
// own `slot`: the receiver puts it in that slot (0x0049092a).
struct SetupPlayerMessageLayout {
	embed<MessageHead> head;           // 0x000
	embed<mp_player::Record> record;   // 0x030
};
static_assert(offsetof(SetupPlayerMessageLayout, record) == 0x30);
static_assert(sizeof(SetupPlayerMessageLayout) == 0x66c);

struct SetupPlayerMessage : View<SetupPlayerMessage, SetupPlayerMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, record)
	static constexpr MessageKind kind = MessageKind::setup_player;
};

// The host's setup, whole (mp_send_game_setup, 0x0048fa60).
struct SetupGameMessageLayout {
	embed<MessageHead> head;           // 0x000
	embed<mp_setup::MpSetup> setup;    // 0x030
};
static_assert(offsetof(SetupGameMessageLayout, setup) == 0x30);
static_assert(sizeof(SetupGameMessageLayout) == 0x3c0);

struct SetupGameMessage : View<SetupGameMessage, SetupGameMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, setup)
	static constexpr MessageKind kind = MessageKind::setup_game;
};

// A line of the staging screen's log and its colour: a machine joined or
// left (0x004917c0, 0x00491be0) or a person's chat (0x00492c10). The senders
// copy the text to its NUL; the receiver hands it to the log
// (mp_session_add_line, 0x00491460), whose copy stops at the NUL too.
struct SetupChatMessageLayout {
	embed<MessageHead> head;           // 0x000
	char text[0x104];                  // 0x030
	uint32_t colour;                   // 0x134
};
static_assert(offsetof(SetupChatMessageLayout, colour) == 0x134);
static_assert(sizeof(SetupChatMessageLayout) == 0x138);

struct SetupChatMessage : View<SetupChatMessage, SetupChatMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, text, colour)
	static constexpr MessageKind kind = MessageKind::setup_chat;
};

// A machine left (0x00491be0): the slot of its record, which the receiver
// empties (mp_session_remove_player, 0x00491590).
struct SetupLeaveMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t slot;                      // 0x30
};
static_assert(sizeof(SetupLeaveMessageLayout) == 0x34);

struct SetupLeaveMessage : View<SetupLeaveMessage, SetupLeaveMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, slot)
	static constexpr MessageKind kind = MessageKind::setup_leave;
};

// The saved game the setup starts from, compressed (mp_send_save_file,
// 0x00493300): the file's bytes, as many as the head's size less the head.
struct SetupSaveMessageLayout {
	static constexpr bool partial = true;
	embed<MessageHead> head;           // 0x00
	uint8_t data[4];                   // 0x30, the first of them
};
static_assert(offsetof(SetupSaveMessageLayout, data) == 0x30);

struct SetupSaveMessage : View<SetupSaveMessage, SetupSaveMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, data)
	static constexpr MessageKind kind = MessageKind::setup_save;
};

// The host's rules (mp_send_rules_file, 0x00493480), compressed: whether
// they are the defaults, the file's size, and its bytes. The sender makes
// the head itself, its size and kind only, and the message a byte longer
// than the file (0x004934ff), which nothing writes or reads.
struct RulesFileMessageLayout {
	static constexpr bool partial = true;
	embed<MessageHead> head;           // 0x00
	int32_t defaults;                  // 0x30, 1 where the setup's scenario has no rules of its own (game_has_setup_kind(2))
	uint32_t size;                     // 0x34
	uint8_t data[4];                   // 0x38, the first of them
};
static_assert(offsetof(RulesFileMessageLayout, size) == 0x34);
static_assert(offsetof(RulesFileMessageLayout, data) == 0x38);

struct RulesFileMessage : View<RulesFileMessage, RulesFileMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, defaults, size, data)
	static constexpr MessageKind kind = MessageKind::rules_file;
	// The bytes past the head and the fields: the file's and the one more.
	static constexpr uint32_t extra = 0x39;
};

// The host's scenario (mp_send_scenario_file, 0x004935b0), compressed: its
// path, as lstrcpynA copies it (to its NUL, of at most 0x103 characters),
// the file's size and its bytes; made as the rules' are, a byte longer.
struct ScenarioFileMessageLayout {
	static constexpr bool partial = true;
	embed<MessageHead> head;           // 0x000
	char path[0x104];                  // 0x030, globals::scenario_file
	uint32_t size;                     // 0x134
	uint8_t data[4];                   // 0x138, the first of them
};
static_assert(offsetof(ScenarioFileMessageLayout, size) == 0x134);
static_assert(offsetof(ScenarioFileMessageLayout, data) == 0x138);

struct ScenarioFileMessage : View<ScenarioFileMessage, ScenarioFileMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, path, size, data)
	static constexpr MessageKind kind = MessageKind::scenario_file;
	static constexpr uint32_t extra = 0x139;
};

// The saved game of a resynchronisation (no maker found): its bytes, the
// head's size less the head, which the receiver loads (mp_apply_resynch).
struct ResynchMessageLayout {
	static constexpr bool partial = true;
	embed<MessageHead> head;           // 0x00
	uint8_t data[4];                   // 0x30, the first of them
};

struct ResynchMessage : View<ResynchMessage, ResynchMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, data)
	static constexpr MessageKind kind = MessageKind::resynch;
};

// A machine has the game's files (to every machine, from the handler of
// kinds 2, 6, 0x4c, 0x4d and 0x6f): its record's slot. The receiver marks
// the machines of slots 1 to it ready (0x004910b8), or all of them for 0,
// which is the host's or a hotseat game's (mp_local_player_slot's 0).
struct SetupReadyMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t slot;                      // 0x30
};
static_assert(sizeof(SetupReadyMessageLayout) == 0x34);

struct SetupReadyMessage : View<SetupReadyMessage, SetupReadyMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, slot)
	static constexpr MessageKind kind = MessageKind::setup_ready;
};

// Every record (mp_send_records, 0x0048f7d0), which the receiver takes
// whole.
struct SetupRecordsMessageLayout {
	embed<MessageHead> head;           // 0x000
	embed<mp_player::Record> records[mp_player::records]; // 0x030
};
static_assert(offsetof(SetupRecordsMessageLayout, records) == 0x30);
static_assert(sizeof(SetupRecordsMessageLayout) == 0x384c);

struct SetupRecordsMessage : View<SetupRecordsMessage, SetupRecordsMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, records)
	static constexpr MessageKind kind = MessageKind::setup_records;
};

// The host's question to a machine whether it has the setup's saved game
// (mp_session_poll): its path, as strcpy copies it, and the game's GUID.
struct SaveQueryMessageLayout {
	embed<MessageHead> head;           // 0x000
	char path[0x104];                  // 0x030, globals::mp_load_path
	uint8_t guid[16];                  // 0x134, globals::save_guid
};
static_assert(offsetof(SaveQueryMessageLayout, guid) == 0x134);
static_assert(sizeof(SaveQueryMessageLayout) == 0x144);

struct SaveQueryMessage : View<SaveQueryMessage, SaveQueryMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, path, guid)
	static constexpr MessageKind kind = MessageKind::save_query;
};

// The machine's answer (to the host): its slot, and whether it lacks the
// saved game, a byte, which the host then sends it (0x00491301).
struct SaveReplyMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t slot;                      // 0x30
	uint8_t missing;                   // 0x34
	uint8_t pad0[3];
};
static_assert(offsetof(SaveReplyMessageLayout, missing) == 0x34);
static_assert(sizeof(SaveReplyMessageLayout) == 0x38);

struct SaveReplyMessage : View<SaveReplyMessage, SaveReplyMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, slot, missing)
	static constexpr MessageKind kind = MessageKind::save_reply;
};

// (0x004966f0, setup_records_copy) Record `k` of the message copied to
// `out`, which it returns.
gaddr<mp_player::RecordLayout> setup_records_copy(rc::Cpu& c, SetupRecordsMessage self,
                                                   gaddr<mp_player::RecordLayout> out, int32_t k);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::setup_records_copy, setup_records_copy);

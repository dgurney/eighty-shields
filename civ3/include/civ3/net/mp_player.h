// The network game's players' records (globals::mp_player_records), one per
// player from the barbarians' on, which a hotseat game's players come from
// too. The fields that hand-written code reads, from the custom leader's
// name to the kind of player.
//
// A record starts with its machine's DirectPlay id, the dword before
// globals::mp_player_records, which names the record's second field, the
// leader's name: record(c, k) is the whole record k. The setup's messages
// carry records whole (net/setup_messages.h), and its code fills them as the
// record's constructor (0x00484830, 0x00495fa0) does.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/net/mp_object.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

#include <cstdint>

namespace civ3::mp_player {

inline constexpr uint32_t size = 0x63c;
// Its machine's DirectPlay id in the session, in the dword before the
// record: none (0) where no machine plays it. mp_message_send addresses a
// message to the machine of a record (1 to 8) by it (0x0047b4c6).
inline constexpr uint32_t id_before = 4;
// The player that the machine plays.
inline constexpr uint32_t player_at = 0x62c;
// The setup's slot of the record, by which the reply check finds the
// machine of a slot (0x0046e95e) [what: who sets it].
inline constexpr uint32_t slot_at = 0x61c;
inline constexpr uint32_t machines = 8;
// The setup's records: the barbarians' (0), which no machine plays, and the
// eight machines'; and all of them, one per player, which the setup's loops
// up to the map's count of civilizations reach (mp_session_take_leader_civs)
// and mp_player_records_clear clears (0x00485870).
inline constexpr uint32_t records = machines + 1;
inline constexpr uint32_t all = 32;
// The records the static initialiser constructs (0x0048467a), from the
// barbarians' on.
inline constexpr uint32_t count = 33;

// Who plays a record's player (`kind`): nobody, a slot the host closed, the
// AI, a person at the host's machine [guess: a hotseat game's, which the
// setup's type change turns into the AI or a machine's, 0x004905aa], and a
// person at a machine of the session (a new machine's, 0x004918f0). The
// game's start counts 0 and 1 out of the game and 3 and 4 as people
// (0x0048df7e, 0x0048e031).
enum Kind : int32_t { open = 0, closed = 1, ai = 2, person = 3, remote = 4 };

// The record as the constructor makes it (0x00484830): no id, the texts
// empty, the slot and the civilization none (-1), the leader the first.
struct RecordLayout {
	uint32_t id;                       // 0x000, the machine's DirectPlay id, 0 for none
	char name[0x104];                  // 0x004, the leader's name
	char formal_name[0x104];           // 0x108
	char noun[0x104];                  // 0x20c
	char adjective[0x104];             // 0x310
	char title[0x104];                 // 0x414
	int32_t gender;                    // 0x518
	char unknown_51c[0x104];           // 0x51c, emptied as a machine joins (0x004918b1) [what: not known]
	// Its own index among the records, which a message of it carries
	// (net::SetupPlayerMessage), -1 from the constructor.
	int32_t slot;                      // 0x620
	uint8_t ready;                     // 0x624, the person's ready state, which cancels the countdown where it is clear (0x0048bb70)
	uint8_t pad0[0x628 - 0x625];
	int32_t unknown_628;               // 0x628, 2 from the constructor and as a machine joins [what: not known]
	int32_t civ;                       // 0x62c, a RACE index, the count of them for a random one, -1 for none
	int32_t player;                    // 0x630, the leader the record takes, from 1 (the scenario's LEAD record less one)
	int32_t kind;                      // 0x634, a Kind
	// The game's preference bit 17 that this machine had as its record came
	// (0x00490933) [what: which preference].
	uint8_t unknown_638;               // 0x638
	uint8_t pad1[size - 0x639];
};
static_assert(offsetof(RecordLayout, name) == 0x004);
static_assert(offsetof(RecordLayout, title) == 0x414);
static_assert(offsetof(RecordLayout, gender) == 0x518);
static_assert(offsetof(RecordLayout, unknown_51c) == 0x51c);
static_assert(offsetof(RecordLayout, slot) == 0x620);
static_assert(offsetof(RecordLayout, ready) == 0x624);
static_assert(offsetof(RecordLayout, unknown_628) == 0x628);
static_assert(offsetof(RecordLayout, civ) == 0x62c);
static_assert(offsetof(RecordLayout, player) == 0x630);
static_assert(offsetof(RecordLayout, kind) == 0x634);
static_assert(offsetof(RecordLayout, unknown_638) == 0x638);
static_assert(sizeof(RecordLayout) == size);
static_assert(offsetof(RecordLayout, player) - offsetof(RecordLayout, name) == player_at);

struct Record : View<Record, RecordLayout> {
	using View::View;
	CIV3_FIELDS(id, name, formal_name, noun, adjective, title, gender, unknown_51c, slot, ready, unknown_628, civ,
	            player, kind, unknown_638)

	// The constructor's fields (0x00484830), which a record emptied takes too
	// (0x004916c1, 0x0049170b).
	void reset() const {
		id() = 0;
		rc::wr8(mem, name().addr, 0);
		rc::wr8(mem, formal_name().addr, 0);
		rc::wr8(mem, noun().addr, 0);
		rc::wr8(mem, adjective().addr, 0);
		rc::wr8(mem, title().addr, 0);
		gender() = 0;
		rc::wr8(mem, unknown_51c().addr, 0);
		slot() = -1;
		ready() = 0;
		unknown_628() = 2;
		civ() = -1;
		kind() = open;
		player() = 1;
		unknown_638() = 0;
	}
	// A person plays it, at a machine of the session or at the host's.
	bool human() const { return kind() == remote || kind() == person; }
};

inline Record record(const rc::Cpu& c, uint32_t k) {
	return {c.mem, globals::mp_player_records - id_before + k * size};
}

// The record `k`, its machine's DirectPlay id (none where no machine plays
// it), its player and its slot.
inline uint32_t record(int32_t k) { return globals::mp_player_records + static_cast<uint32_t>(k) * size; }
inline uint32_t id_of(const rc::Cpu& c, int32_t k) { return rc::rd32(c.mem, record(k) - id_before); }
inline int32_t player_of(const rc::Cpu& c, int32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, record(k) + player_at)); }
inline int32_t slot_of(const rc::Cpu& c, int32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, record(k) + slot_at)); }

// The record (1 to 8) of the machine that plays `player`: the first with
// the player and an id, or 9, past them, where none has both (the senders'
// loop, mp_send_clear_deal's at 0x00472c32).
inline int32_t machine_of(const rc::Cpu& c, int32_t player) {
	uint32_t k = 1;
	for (; k <= machines; ++k) {
		const uint32_t record = globals::mp_player_records + k * size;
		if (static_cast<int32_t>(rc::rd32(c.mem, record + player_at)) == player &&
		    rc::rd32(c.mem, record - id_before) != 0)
			break;
	}
	return static_cast<int32_t>(k);
}

// This machine's record (mp_local_player_slot, 0x00495ab0, which most of its
// callers inline): the screen player's where the network object finds no
// machine's (MpObject::unknown_1c), else the first of 1 to 8 whose id is this
// machine's (the network layer's getter of globals::mp_local_id, 0x0049a340,
// which each step of the loop calls), or 0.
inline int32_t local_slot(const rc::Cpu& c) {
	if (!the_mp_object(c).unknown_1c()) return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
	const uint32_t local = rc::rd32(c.mem, globals::mp_local_id);
	for (uint32_t k = 1; k <= machines; ++k)
		if (record(c, k).id() == local) return static_cast<int32_t>(k);
	return 0;
}

} // namespace civ3::mp_player

namespace civ3::net {

// The record's constructor (0x00484830), which the setup's message of a
// record makes one in its frame with (0x0048fb69).
void player_record_reset(rc::Cpu& c, mp_player::Record self);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::player_record_reset, mp_player_record_reset);

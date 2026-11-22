// The network game's senders (civ3/net/senders.cpp): each makes a message of
// its kind (net/message.h) in its frame, writes its fields and sends it. The
// messages' layouts are here, one per kind, each the head and the fields that
// its sender writes; a field that the sender leaves unset is padding of the
// layout, and the tester's stub of mp_message_send leaves it out of what it
// records only where the receiver is shown not to read it
// (tools/tester/crates/gen-stubs/src/messages.rs).
#pragma once

#include "civ3/native.h"
#include "civ3/net/message.h"
#include "civ3/net/mp_object.h"
#include "civ3/view.h"

CIV3_RECOMPILED(mp_message_send);

namespace civ3::net {

// A city's rush (mp_send_hurry's): the city, the player that rushes it (the
// screen player) and why, as city_hurry takes it.
struct HurryMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t city;                      // 0x30, its id
	int32_t player;                    // 0x34
	int32_t reason;                    // 0x38
};
static_assert(offsetof(HurryMessageLayout, city) == 0x30);
static_assert(offsetof(HurryMessageLayout, reason) == 0x38);
static_assert(sizeof(HurryMessageLayout) == 0x3c);

struct HurryMessage : View<HurryMessage, HurryMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, city, player, reason)
	static constexpr MessageKind kind = MessageKind::hurry;
};

// A unit's new name (mp_send_unit_name's): the unit's id and the name, a C
// string that the sender copies up to its NUL and the receiver
// (0x0046f8b0's case, 0x004701a8) copies so into the unit's.
struct UnitNameMessageLayout {
	embed<MessageHead> head;           // 0x00
	int32_t unit;                      // 0x30
	char name[0x3c];                   // 0x34
};
static_assert(offsetof(UnitNameMessageLayout, name) == 0x34);
static_assert(sizeof(UnitNameMessageLayout) == 0x70);

struct UnitNameMessage : View<UnitNameMessage, UnitNameMessageLayout> {
	using View::View;
	CIV3_FIELDS(head, unit, name)
	static constexpr MessageKind kind = MessageKind::unit_name;
};

// A message of `M` made at the entry esp less its size, where every
// sender's `sub esp, <size>` puts it, with its calls below it.
template <class M> M make_in_frame(rc::Cpu& c) {
	constexpr uint32_t size = sizeof(typename M::Layout);
	const M message(c, c.esp - size);
	direct_at<message_make>(c, size, message.head(), M::kind, size, 0u, int32_t{to_all});
	return message;
}

// The message, `depth` deep in the frame, sent to every player once the
// game's first steps have run, or at once where its kind is one of the
// session's: the test that every sender inlines after making its message.
inline void send_to_all(rc::Cpu& c, uint32_t depth, MpObject self, MessageHead message) {
	if (self.started() || sent_before_start(message.kind()))
		call_at(c, depth, civ3_mp_message_send, {static_cast<uint32_t>(to_all), message.addr, guaranteed});
}

// (0x00475ec0, mp_request_end) The request to end the game, a head alone,
// which game_check_victory sends where the time limit is reached and the
// end not yet agreed (civ3/game/victory.cpp).
void request_end(rc::Cpu& c, MpObject self);
// (0x00472270, mp_send_hurry) The rush of the city with id `city` by the
// screen player, for `reason` (city_hurry, civ3/game/city_hurry.cpp).
void send_hurry(rc::Cpu& c, MpObject self, int32_t city, int32_t reason);
// (0x00474650, mp_send_unit_name) The unit with id `unit` named `name`,
// which main_screen_name_unit sends in a network game for the name the
// person entered, at most 0x38 characters.
void send_unit_name(rc::Cpu& c, MpObject self, int32_t unit, gaddr<const char> name);
// (0x00472c10, mp_send_clear_deal) The deal on the diplomacy screen's table
// with `player` cleared [guess: kind 0x5e's handler, 0x004780f0, clears the
// screen's offers]: a head alone, sent to the machine of `player`'s record
// and then, made again, to this machine; whatever the game's steps. The
// diplomacy screen's acceptance of a deal (0x0051c300) sends it.
void send_clear_deal(rc::Cpu& c, MpObject self, int32_t player);

} // namespace civ3::net

CIV3_NATIVE(thiscall, civ3::net::request_end, mp_request_end);
CIV3_NATIVE(thiscall, civ3::net::send_hurry, mp_send_hurry);
CIV3_NATIVE(thiscall, civ3::net::send_unit_name, mp_send_unit_name);
CIV3_NATIVE(thiscall, civ3::net::send_clear_deal, mp_send_clear_deal);

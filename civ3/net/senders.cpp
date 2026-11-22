// The network game's senders (civ3/include/civ3/net/senders.h).

#include "civ3/net/senders.h"

#include "civ3/net/mp_player.h"

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

void request_end(rc::Cpu& c, MpObject self) {
	constexpr uint32_t size = head_size;
	const MessageHead message(c, c.esp - size);
	direct_at<message_make>(c, size, message, MessageKind::request_end, size, 0u, int32_t{to_all});
	send_to_all(c, size, self, message);
}

void send_hurry(rc::Cpu& c, MpObject self, int32_t city, int32_t reason) {
	const HurryMessage message = make_in_frame<HurryMessage>(c);
	message.city() = city;
	message.player() = Field<int32_t>(c.mem, globals::screen_player).get();
	message.reason() = reason;
	send_to_all(c, sizeof(HurryMessageLayout), self, message.head());
}

void send_unit_name(rc::Cpu& c, MpObject self, int32_t unit, gaddr<const char> name) {
	const UnitNameMessage message = make_in_frame<UnitNameMessage>(c);
	message.unit() = unit;
	// strcpy's copy, to the NUL and no further: the name's bytes past it
	// stay what the frame held.
	uint32_t from = name.addr, to = message.name().addr;
	for (uint8_t b = 1; b;) rc::wr8(c.mem, to++, b = rc::rd8(c.mem, from++));
	send_to_all(c, sizeof(UnitNameMessageLayout), self, message.head());
}

void send_clear_deal(rc::Cpu& c, MpObject, int32_t player) {
	constexpr uint32_t size = head_size;
	const MessageHead message(c, c.esp - size);
	direct_at<message_make>(c, size, message, MessageKind::clear_deal, size, 0u, int32_t{to_all});
	call_at(c, size, civ3_mp_message_send, {u32(mp_player::machine_of(c, player)), message.addr, guaranteed});
	direct_at<message_make>(c, size, message, MessageKind::clear_deal, size, 0u, int32_t{to_all});
	call_at(c, size, civ3_mp_message_send, {u32(to_self), message.addr, guaranteed});
}

} // namespace civ3::net

CIV3_ADAPTER(mp_request_end, civ3::net::request_end);
CIV3_ADAPTER(mp_send_hurry, civ3::net::send_hurry);
CIV3_ADAPTER(mp_send_unit_name, civ3::net::send_unit_name);
CIV3_ADAPTER(mp_send_clear_deal, civ3::net::send_clear_deal);

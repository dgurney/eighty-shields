// The network game's messages of the diplomacy screen's clicks
// (civ3/include/civ3/ui/diplomacy_click.h).

#include "civ3/guest/frame.h"
#include "civ3/ui/diplomacy_click.h"
#include "civ3/net/layer.h"

#include <array>

#include "civ3/net/mp_player.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A message of `kind` made in the original's frame, `depth` deep, with its
// fields after its head.
template <size_t N>
void make(rc::Cpu& c, uint32_t depth, uint32_t message, net::MessageKind kind, const std::array<int32_t, N>& fields) {
	direct_at<net::message_make>(c, depth, net::MessageHead(c, message), kind, net::head_size + 4 * static_cast<uint32_t>(N),
	                             0u, int32_t{net::to_all});
	const Bytes payload(c, message + net::head_size);
	for (uint32_t k = 0; k < N; ++k) payload.at<int32_t>(sizeof(int32_t) * k) = fields[k];
}

// The message made and sent to the machine of `other`, then made anew and
// sent to this machine itself, whatever the game's steps.
template <size_t N>
void send_both(rc::Cpu& c, uint32_t depth, uint32_t message, net::MessageKind kind, const std::array<int32_t, N>& fields,
               int32_t other) {
	make(c, depth, message, kind, fields);
	direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(u32(mp_player::machine_of(c, other))), civ3::net::MessageHead(c, message), static_cast<uint32_t>(net::guaranteed));
	make(c, depth, message, kind, fields);
	direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(u32(net::to_self)), civ3::net::MessageHead(c, message), static_cast<uint32_t>(net::guaranteed));
}

} // namespace

void mp_send_accept_deal(rc::Cpu& c, uint32_t, int32_t other) {
	send_both(c, 0x38, Frame(c).local<uint8_t>(0x34).addr, net::MessageKind::accept_deal, std::array<int32_t, 1>{other}, other);
}

void mp_send_offer(rc::Cpu& c, uint32_t, int32_t other, int32_t kind, int32_t id, int32_t amount, int32_t change,
                   int32_t index) {
	send_both(c, 0x58, Frame(c).local<uint8_t>(0x48).addr, net::MessageKind::offer, std::array<int32_t, 6>{other, index, kind, id, amount, change},
	          other);
}

void mp_send_bounce_trespassers(rc::Cpu& c, uint32_t self, int32_t whose, int32_t from) {
	constexpr uint32_t depth = 0x3c;
	const uint32_t message = Frame(c).local<uint8_t>(0x38).addr;
	make(c, depth, message, net::MessageKind::bounce_trespassers, std::array<int32_t, 2>{whose, from});
	net::send_to_all(c, depth, MpObject(c, self), net::MessageHead(c, message));
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_send_accept_deal, civ3::ui::mp_send_accept_deal);
CIV3_ADAPTER(mp_send_offer, civ3::ui::mp_send_offer);
CIV3_ADAPTER(mp_send_bounce_trespassers, civ3::ui::mp_send_bounce_trespassers);

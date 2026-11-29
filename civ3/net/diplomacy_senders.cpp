// The network game's messages of the diplomacy screen's clicks
// (civ3/include/civ3/ui/diplomacy_click.h).

#include "civ3/guest/frame.h"
#include "civ3/net/state.h"
#include "civ3/raw.h"
#include "civ3/ui/diplomacy_click.h"
#include "civ3/net/layer.h"

#include <array>

#include "civ3/net/mp_player.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"

namespace civ3::ui {

namespace {

// A message of `kind` made in the original's frame, `depth` deep, with its
// fields after its head.
template <size_t N>
void make(net::MessageHead message, net::MessageKind kind, const std::array<int32_t, N>& fields) {
	net::message_make(message, kind, net::head_size + 4 * static_cast<uint32_t>(N), 0u, int32_t{net::to_all});
	uint8_t* const payload = civ3::raw_bytes(message.ptr()) + net::head_size;
	for (uint32_t k = 0; k < N; ++k) civ3::store<int32_t>(payload + sizeof(int32_t) * k, fields[k]);
}

// The message made and sent to the machine of `other`, then made anew and
// sent to this machine itself, whatever the game's steps.
template <size_t N>
void send_both(net::MessageKind kind, const std::array<int32_t, N>& fields, int32_t other) {
	alignas(net::MessageHeadLayout) uint8_t storage[net::head_size + N * sizeof(int32_t)]{};
	const net::MessageHead message(local_view<uint8_t[sizeof storage]>(storage).ptr().template as<net::MessageHead>());
	make(message, kind, fields);
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(mp_player::machine_of(other))), message, static_cast<uint32_t>(net::guaranteed));
	make(message, kind, fields);
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(net::to_self)), message, static_cast<uint32_t>(net::guaranteed));
}

} // namespace

void mp_send_accept_deal(MpObject, int32_t other) {
	send_both(net::MessageKind::accept_deal, std::array<int32_t, 1>{other}, other);
}

void mp_send_offer(MpObject, int32_t other, int32_t kind, int32_t id, int32_t amount, int32_t change, int32_t index) {
	send_both(net::MessageKind::offer, std::array<int32_t, 6>{other, index, kind, id, amount, change}, other);
}

void mp_send_bounce_trespassers(MpObject self, int32_t whose, int32_t from) {
	alignas(net::MessageHeadLayout) uint8_t storage[net::head_size + 2 * sizeof(int32_t)]{};
	const net::MessageHead message(local_view<uint8_t[sizeof storage]>(storage).ptr().as<net::MessageHead>());
	make(message, net::MessageKind::bounce_trespassers, std::array<int32_t, 2>{whose, from});
	net::send_to_all(self, message);
}

} // namespace civ3::ui


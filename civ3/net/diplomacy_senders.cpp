// The network game's messages of the diplomacy screen's clicks
// (civ3/include/civ3/ui/diplomacy_click.h).

#include "civ3/ui/diplomacy_click.h"

#include <array>

#include "civ3/game/mp_player.h"
#include "civ3/override.h"

CIV3_RECOMPILED(mp_message_make);
CIV3_RECOMPILED(mp_message_send);

namespace civ3::ui {

namespace {

// A message's head, which its maker fills for its kind and size; its fields
// follow.
constexpr uint32_t head_size = 0x30;
// To every machine [guess].
constexpr uint32_t to_all = 0xfffffffe;
// A player's record's id, and its connection, which the dword before the
// record holds: 0 where no machine plays it [guess].
constexpr uint32_t record_player = 0x62c, records = 8;
constexpr int32_t record_connection = -4;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The record of the machine that plays `player`: the first of the eight
// with its id and a connection, or the one past them.
uint32_t machine_of(rc::Cpu& c, int32_t player) {
	uint32_t k = 1;
	for (; k <= records; ++k) {
		const uint32_t record = globals::mp_player_records + k * mp_player::size;
		if (Field<int32_t>(c.mem, record + record_player) == player &&
		    rc::rd32(c.mem, record + u32(record_connection)) != 0)
			break;
	}
	return k;
}

// A message of `kind` made in the original's frame, `depth` deep, with its
// fields after its head.
template <size_t N>
void make(rc::Cpu& c, uint32_t depth, uint32_t message, uint32_t kind, const std::array<int32_t, N>& fields) {
	method_at(c, depth, civ3_mp_message_make, message, {kind, head_size + 4 * static_cast<uint32_t>(N), 0, 0});
	for (uint32_t k = 0; k < N; ++k) rc::wr32(c.mem, message + head_size + 4 * k, u32(fields[k]));
}

// The message made and sent to the machine of `other`, then made anew and
// sent to all.
template <size_t N>
void send_both(rc::Cpu& c, uint32_t depth, uint32_t message, uint32_t kind, const std::array<int32_t, N>& fields,
               int32_t other) {
	make(c, depth, message, kind, fields);
	call_at(c, depth, civ3_mp_message_send, {machine_of(c, other), message, 8});
	make(c, depth, message, kind, fields);
	call_at(c, depth, civ3_mp_message_send, {to_all, message, 8});
}

} // namespace

void mp_send_accept_deal(rc::Cpu& c, uint32_t, int32_t other) {
	send_both(c, 0x38, c.esp - 0x34, 0x23, std::array<int32_t, 1>{other}, other);
}

void mp_send_offer(rc::Cpu& c, uint32_t, int32_t other, int32_t kind, int32_t id, int32_t amount, int32_t change,
                   int32_t index) {
	send_both(c, 0x58, c.esp - 0x48, 0x24, std::array<int32_t, 6>{other, index, kind, id, amount, change}, other);
}

void mp_send_bounce_trespassers(rc::Cpu& c, uint32_t self, int32_t whose, int32_t from) {
	// Its kind is none of the few that go out in any state of the
	// connection.
	constexpr uint32_t depth = 0x3c;
	const uint32_t message = c.esp - 0x38;
	make(c, depth, message, 0x39, std::array<int32_t, 2>{whose, from});
	if (static_cast<int32_t>(rc::rd32(c.mem, self + 0x2060)) > 2) call_at(c, depth, civ3_mp_message_send, {0, message, 8});
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_send_accept_deal, civ3::ui::mp_send_accept_deal);
CIV3_ADAPTER(mp_send_offer, civ3::ui::mp_send_offer);
CIV3_ADAPTER(mp_send_bounce_trespassers, civ3::ui::mp_send_bounce_trespassers);

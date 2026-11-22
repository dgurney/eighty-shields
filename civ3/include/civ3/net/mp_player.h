// The network game's players' records (globals::mp_player_records), one per
// player from the barbarians' on, which a hotseat game's players come from
// too. The fields that hand-written code reads, from the custom leader's
// name to the kind of player.
#pragma once

#include "civ3/override.h"
#include "civ3/view.h"

#include <cstdint>

namespace civ3::mp_player {

inline constexpr uint32_t size = 0x63c;
// Its machine's DirectPlay id in the session, in the dword before the
// record: none (0) where no machine plays it. mp_message_send addresses a
// message to the machine of a record (1 to 8) by it (0x0047b4c6).
inline constexpr uint32_t id_before = 4;
// The player that the machine plays.
inline constexpr uint32_t player_at = 0x62c;
inline constexpr uint32_t machines = 8;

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

} // namespace civ3::mp_player

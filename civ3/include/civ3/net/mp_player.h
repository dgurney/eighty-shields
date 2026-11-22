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
// Its id in the network session [guess: DirectPlay's], in the dword before
// the record: none (0) where nobody plays it.
inline constexpr uint32_t id_before = 4;

} // namespace civ3::mp_player

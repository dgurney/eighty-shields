// The network game's players' records (globals::mp_player_records), one per
// player from the barbarians' on, which a hotseat game's players come from
// too. The fields that hand-written code reads, from the custom leader's
// name to the kind of player, are at the same offsets in both releases; a
// record is 8 bytes shorter in GOG.
#pragma once

#include "civ3/view.h"

#include <cstdint>

namespace civ3::mp_player {

inline constexpr uint32_t size = off(0x644, 0x63c);

} // namespace civ3::mp_player

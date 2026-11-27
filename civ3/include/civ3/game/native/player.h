#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::Player player_construct(civ3::Player p);
civ3::Player player_base_construct(civ3::Player p);
uint32_t player_record_size(civ3::Player p);
uint32_t player_write(civ3::Player p, gaddr<void> bytes);
uint32_t player_read(civ3::Player p, gaddr<void> bytes);

} // namespace civ3::game


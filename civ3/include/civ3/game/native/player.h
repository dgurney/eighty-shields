#pragma once

#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::Player player_construct(rc::Cpu& c, civ3::Player p);
civ3::Player player_base_construct(rc::Cpu& c, civ3::Player p);
uint32_t player_record_size(rc::Cpu& c, civ3::Player p);
uint32_t player_write(rc::Cpu& c, civ3::Player p, gaddr<void> bytes);
uint32_t player_read(rc::Cpu& c, civ3::Player p, gaddr<void> bytes);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::player_construct, player_construct);
CIV3_NATIVE(thiscall, civ3::game::player_base_construct, player_base_construct);
CIV3_NATIVE(thiscall, civ3::game::player_record_size, player_record_size);
CIV3_NATIVE(thiscall, civ3::game::player_write, player_write);
CIV3_NATIVE(thiscall, civ3::game::player_read, player_read);

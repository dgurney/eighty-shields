#pragma once

#include "civ3/guest/native.h"
#include "civ3/game/biq/flavor.h"

namespace civ3::game {

void save_version_reset(rc::Cpu& c);
void game_start_single(rc::Cpu& c);
void append_trait_name(rc::Cpu& c, biq::Flavors flavors, int32_t trait);

} // namespace civ3::game

CIV3_NATIVE(cdecl, civ3::game::save_version_reset, save_version_reset);
CIV3_NATIVE(cdecl, civ3::game::game_start_single, game_start_single);
CIV3_NATIVE(thiscall, civ3::game::append_trait_name, append_trait_name);

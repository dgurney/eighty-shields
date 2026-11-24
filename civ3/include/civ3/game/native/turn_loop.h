#pragma once

#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t game_prepare_start(rc::Cpu& c);

} // namespace civ3::game

CIV3_NATIVE(cdecl, civ3::game::game_prepare_start, game_prepare_start);

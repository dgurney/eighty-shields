#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t lava_at(rc::Cpu& c, civ3::biq::IntVector v, uint32_t i);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::lava_at, lava_at);

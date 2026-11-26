#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"

namespace civ3::game {

// The i-th pair of the lava's vector: a pointer to its first int.
gaddr<int32_t> lava_at(rc::Cpu& c, civ3::biq::IntVector v, uint32_t i);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::lava_at, lava_at);

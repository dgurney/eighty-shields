#pragma once

#include "civ3/game/unit.h"
#include "civ3/guest/native.h"

namespace civ3::game {

void unit_set_moving(rc::Cpu& c, civ3::Unit u, uint8_t moving);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::unit_set_moving, unit_set_moving);

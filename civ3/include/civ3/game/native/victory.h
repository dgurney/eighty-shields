#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/end_screens.h"
#include "civ3/ui/victory_status.h"

namespace civ3::game {

void victory_screen_destruct(rc::Cpu& c, VictoryScreen self);
VictoryScreen victory_screen_delete(rc::Cpu& c, VictoryScreen self, uint32_t flags);
VictoryScreen victory_screen_part_delete(rc::Cpu& c, Surface surface, uint32_t flags);

void victory_status_reset(rc::Cpu& c, VictoryStatus self);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::victory_status_reset, victory_status_reset);
CIV3_NATIVE(thiscall, civ3::game::victory_screen_destruct, victory_screen_destruct);
CIV3_NATIVE(thiscall, civ3::game::victory_screen_delete, victory_screen_delete);
CIV3_NATIVE(thiscall, civ3::game::victory_screen_part_delete, victory_screen_part_delete);

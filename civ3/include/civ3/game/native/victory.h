#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/end_screens.h"
#include "civ3/ui/victory_status.h"

namespace civ3::game {

void victory_screen_destruct(VictoryScreen self);
VictoryScreen victory_screen_delete(VictoryScreen self, uint32_t flags);
VictoryScreen victory_screen_part_delete(Surface surface, uint32_t flags);

void victory_status_reset(VictoryStatus self);

} // namespace civ3::game


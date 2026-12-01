// AI attitude, mood, race affinity, demand responses, and war-target selection.
#pragma once

#include "civ3/game/player.h"
#include "civ3/by_value.h"

namespace civ3 { struct GameState; }

namespace civ3::diplomacy {

// Scale `value` by race affinity (0..100, 50 = neutral) according to scenario FlavorRelationType/Portion.
int32_t by_affinity(GameState&, int32_t affinity, int32_t value, bool toward);

} // namespace civ3::diplomacy

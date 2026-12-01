#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/state.h"

#include <climits>

namespace civ3 { struct GameState; }

namespace civ3::units::ai_movement {

inline bool strategy(GameState& rules_state, int32_t type, int32_t s) { return (civ3::scenario::unit_type(rules_state, type)->ai_strategies & civ3::bit(s)) != 0; }

} // namespace civ3::units::ai_movement

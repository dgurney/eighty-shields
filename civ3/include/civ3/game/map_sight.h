#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"

namespace civ3::map {

// Recomputes the 25-tile line-of-sight mask around (x, y).
void refresh_tile(Map* map, int32_t x, int32_t y);

} // namespace civ3::map

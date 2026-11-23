// The line of sight of a tile (civ3/game/map_sight.cpp).
#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"

namespace civ3::map {

// The tile's sight_mask made anew: a bit per tile of the 25 around (x, y)
// (neighbor_offset's 0 to 24) that a unit there sees.
void refresh_tile(rc::Cpu& c, Map map, int32_t x, int32_t y);

} // namespace civ3::map

CIV3_NATIVE(thiscall, civ3::map::refresh_tile, map_refresh_tile);

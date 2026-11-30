#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/guest/native.h"

namespace civ3::map {

// Tile yields for player/city; assume_improved counts missing irrigation, mine, or road.
int32_t food_yield_at(Map* map, int32_t x, int32_t y, int32_t terrain, int32_t player, int32_t assume_improved, City* city);
int32_t shield_yield_at(Map* map, int32_t x, int32_t y, int32_t terrain, int32_t player, int32_t assume_improved, City* city);
int32_t commerce_yield_at(Map* map, int32_t x, int32_t y, int32_t terrain, int32_t player, int32_t assume_improved, City* city);

} // namespace civ3::map

namespace civ3::cities {

bool builds_for_mobilization(City* city);

} // namespace civ3::cities

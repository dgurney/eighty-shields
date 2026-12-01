#pragma once

#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/by_value.h"

namespace civ3 { struct GameState; }

namespace civ3::map {

// Maximum tile count for a water body to count as a fresh-water lake.
inline constexpr int32_t lake_tiles = 20;

enum ColonyBlock : int32_t {
	colony_ok = 0,
	colony_no_resource = 1,
	colony_taken = 2,
	colony_water = 3,
	colony_terrain = 4,
	colony_territory = 6,
};

int32_t direction(GameState&, int32_t dx, int32_t dy);
// Nearest city matching filters (-1 = any); writes distance/steps to globals.
City* nearest_city(GameState&, int32_t x, int32_t y, int32_t owner, int32_t landmass, int32_t not_owner, int32_t seen_by, City* exclude);
int32_t military_owner_at(GameState&, int32_t x, int32_t y, int32_t player, bool by_sight);
int32_t river_defence_bonus(GameState&, int32_t from_x, int32_t from_y, int32_t x, int32_t y);

} // namespace civ3::map

namespace civ3::path_finder {

bool tile_defended(GameState&, int32_t x, int32_t y, bool weak_land, bool weak_sea);

} // namespace civ3::path_finder

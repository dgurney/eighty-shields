#pragma once

#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/guest/native.h"

namespace civ3::map {

CIV3_GLOBAL(nearest_city_distance, nearest_city_distance, int32_t);
CIV3_GLOBAL(nearest_city_steps, nearest_city_steps, int32_t);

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

int32_t direction(int32_t dx, int32_t dy);
bool sea_direction(Map map, int32_t x, int32_t y, int32_t player, gaddr<int32_t> out_direction, gaddr<int32_t> out_landmass);
int32_t largest_adjacent_sea(Map map, int32_t x, int32_t y);
bool has_fresh_water(Map map, int32_t x, int32_t y);
bool river_within(Map map, int32_t x, int32_t y, int32_t count);
bool water_within(Map map, int32_t x, int32_t y, int32_t count);
bool lake_within(Map map, int32_t x, int32_t y, int32_t count);
bool near_fresh_water(Map map, int32_t x, int32_t y, bool through_cities);
bool territory_near(Map map, int32_t x, int32_t y, int32_t player);
int32_t colony_block_at(Map map, int32_t x, int32_t y, int32_t player, uint32_t colonies);
int32_t colony_block(Map map, Tile t, int32_t player, bool colonies);
int32_t colony_blocked(Map map, int32_t x, int32_t y, int32_t player);
// Nearest city matching filters (-1 = any); writes distance/steps to globals.
City nearest_city(int32_t x, int32_t y, int32_t owner, int32_t landmass, int32_t not_owner, int32_t seen_by, City exclude);
int32_t military_owner_at(int32_t x, int32_t y, int32_t player, bool by_sight);
int32_t river_defence_bonus(int32_t from_x, int32_t from_y, int32_t x, int32_t y);

} // namespace civ3::map

namespace civ3::path_finder {

bool tile_defended(int32_t x, int32_t y, bool weak_land, bool weak_sea);

} // namespace civ3::path_finder

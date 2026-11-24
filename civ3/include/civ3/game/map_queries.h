// The map's queries of the tiles around a place and of what holds a place
// (civ3/game/map_queries.cpp).
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/guest/native.h"

namespace civ3::map {

CIV3_GLOBAL(nearest_city_distance, nearest_city_distance, int32_t);
CIV3_GLOBAL(nearest_city_steps, nearest_city_steps, int32_t);

// A lake: water of a landmass of so many tiles or fewer.
inline constexpr int32_t lake_tiles = 20;

// The site checks' answers for a colony on a resource (colony_block,
// colony_blocked).
enum ColonyBlock : int32_t {
	colony_ok = 0,
	colony_no_resource = 1, // none, or none the player sees or can trade
	colony_taken = 2,       // a city, a colony where asked, or a camp
	colony_water = 3,       // a terrain that allows none, of water
	colony_terrain = 4,     // of land
	colony_territory = 6,   // another player's territory
};

// The direction (neighbor_offset's 1 to 8) of the offset (dx, dy) on the
// game's map, taken the shorter way round where it wraps.
int32_t direction(rc::Cpu& c, int32_t dx, int32_t dy);
// Of the sea tiles beside a land tile (x, y), whether one that no other
// player than `player` holds (-1 for any) is there, and in the out
// pointers, where not null, the direction and the landmass of the largest.
bool sea_direction(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t player, gaddr<int32_t> out_direction,
                   gaddr<int32_t> out_landmass);
// The largest sea beside (x, y), or -1.
int32_t largest_adjacent_sea(rc::Cpu& c, Map map, int32_t x, int32_t y);
// Slot 0x60: a lake within the 9 tiles of (x, y), or a river there.
bool has_fresh_water(rc::Cpu& c, Map map, int32_t x, int32_t y);
// Slots 0x58, 0x5c and 0x54: a river, water, or a lake among the first
// `count` tiles around (x, y) (neighbor_offset's), the tile itself first.
bool river_within(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t count);
bool water_within(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t count);
bool lake_within(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t count);
// Fresh water at (x, y), irrigation beside it, or with `through_cities` a
// city beside it with fresh water or irrigation beside it.
bool near_fresh_water(rc::Cpu& c, Map map, int32_t x, int32_t y, bool through_cities);
// The player's territory at (x, y) or beside it.
bool territory_near(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t player);
// Slot 0x6c: colony_block of the tile at (x, y).
int32_t colony_block_at(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t player, uint32_t colonies);
// Slot 0x68: whether a colony may go on the tile for its resource
// (ColonyBlock): a tradable resource, no city there, no colony where
// `colonies`, no camp, and a terrain that allows colonies.
int32_t colony_block(rc::Cpu& c, Map map, Tile t, int32_t player, bool colonies);
// colony_block_at's answer for the player's colony, but for a site it
// allows the resource the player must see and trade, and none in another's
// territory.
int32_t colony_blocked(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t player);
// The city nearest (x, y) of those that the filters (-1 for none) leave:
// `owner`'s, on `landmass` or beside it where it is a sea, not
// `not_owner`'s, on a tile `seen_by` has explored, not `exclude`; its
// distance and steps in nearest_city_distance and nearest_city_steps.
City nearest_city(rc::Cpu& c, int32_t x, int32_t y, int32_t owner, int32_t landmass, int32_t not_owner, int32_t seen_by,
                  City exclude);
// The owner of the first unit of combat on (x, y) that `player` sees where
// `by_sight`, or -1.
int32_t military_owner_at(rc::Cpu& c, int32_t x, int32_t y, int32_t player, bool by_sight);
// The terrain's defence bonus at (x, y), and the river bonus of a river on
// its side toward (from_x, from_y).
int32_t river_defence_bonus(rc::Cpu& c, int32_t from_x, int32_t from_y, int32_t x, int32_t y);

} // namespace civ3::map

namespace civ3::path_finder {

// Whether a unit with a defence holds (x, y): of the land or the sea one of
// more than a hit point unless `weak_land` or `weak_sea`. A method of the
// path finder's that reads nothing of it.
bool tile_defended(rc::Cpu& c, int32_t x, int32_t y, bool weak_land, bool weak_sea);

} // namespace civ3::path_finder

CIV3_NATIVE(stdcall, civ3::map::direction, map_direction);
CIV3_NATIVE(thiscall, civ3::map::sea_direction, map_sea_direction);
CIV3_NATIVE(thiscall, civ3::map::largest_adjacent_sea, map_largest_adjacent_sea);
CIV3_NATIVE(thiscall, civ3::map::has_fresh_water, map_has_fresh_water);
CIV3_NATIVE(thiscall, civ3::map::river_within, map_river_within);
CIV3_NATIVE(thiscall, civ3::map::water_within, map_water_within);
CIV3_NATIVE(thiscall, civ3::map::lake_within, map_lake_within);
CIV3_NATIVE(thiscall, civ3::map::near_fresh_water, map_near_fresh_water);
CIV3_NATIVE(thiscall, civ3::map::territory_near, map_territory_near);
CIV3_NATIVE(thiscall, civ3::map::colony_block_at, map_colony_block_at);
CIV3_NATIVE(thiscall, civ3::map::colony_block, map_colony_block);
CIV3_NATIVE(thiscall, civ3::map::colony_blocked, map_colony_blocked);
CIV3_NATIVE(cdecl, civ3::map::nearest_city, find_nearest_city);
CIV3_NATIVE(cdecl, civ3::map::military_owner_at, map_military_owner_at);
CIV3_NATIVE(stdcall, civ3::path_finder::tile_defended, path_finder_tile_defended);
CIV3_NATIVE(cdecl, civ3::map::river_defence_bonus, map_river_defence_bonus);

// A tile's yields for a player (civ3/game/map_yields.cpp).
#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/guest/native.h"

namespace civ3::map {

// The food, shields and commerce of (x, y) for `player`, as its city `city`
// (or none) works it; `terrain` is the tile's terrain type, which the
// shields' grassland bonus asks; `assume_improved` counts the irrigation,
// mine or road the tile lacks. None on a polluted tile.
int32_t food_yield_at(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t terrain, int32_t player, int32_t assume_improved,
                      City city);
int32_t shield_yield_at(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t terrain, int32_t player, int32_t assume_improved,
                        City city);
int32_t commerce_yield_at(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t terrain, int32_t player,
                          int32_t assume_improved, City city);

// The tile's yields for `player` drawn on `surface`, centred on (sx, sy):
// its food, shields and commerce icons side by side, squeezed together
// where they are wider than half a tile, highlighted or not, or the icon of
// none (0x005d7ff0).
void draw_tile_yields(rc::Cpu& c, Map map, Surface surface, int32_t x, int32_t y, int32_t sx, int32_t sy, int32_t player,
                      bool highlight);

} // namespace civ3::map

namespace civ3::cities {

// Whether the city builds a unit whose shields a mobilized owner's tiles
// give one more.
bool builds_for_mobilization(rc::Cpu& c, City city);

} // namespace civ3::cities

CIV3_NATIVE(thiscall, civ3::map::food_yield_at, map_food_yield_at);
CIV3_NATIVE(thiscall, civ3::map::draw_tile_yields, map_draw_tile_yields);
CIV3_NATIVE(thiscall, civ3::map::shield_yield_at, map_shield_yield_at);
CIV3_NATIVE(thiscall, civ3::map::commerce_yield_at, map_commerce_yield_at);
CIV3_NATIVE(thiscall, civ3::cities::builds_for_mobilization, city_builds_for_mobilization);

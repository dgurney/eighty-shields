// A scenario's map at a new game (docs/re/map.md, "A scenario's map"): the
// map the scenario holds taken instead of a generated one, the players
// placed at its start locations, and the camps, colonies, cities and units
// its records hold placed once the game starts, then the tiles revealed.
// Hand-written in civ3/game/map_scenario.cpp.
#pragma once

#include "civ3/game/biq/map_objects.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3::map {

// The scenario's map (0x005e0ac0 / 0x005d1840): the world's settings'
// final values, the resources' counts, the start locations of
// `player_count` players, whose civilizations are `player_civs`' (-2 for
// any), then as a generated map: the tiles surveyed, refreshed, the
// landmasses counted into the game and the trade network set up, each step
// a step of the progress dialog, under the busy cursor.
void set_up_scenario(rc::Cpu& c, Map map, int32_t player_count, gaddr<int32_t> player_civs);
// The start locations from the SLOC records (0x005e0c40 / 0x005d1980), made
// from the tiles' start bits where there are none, in an order drawn on
// the game's generator: first those of a player (owner_type 3), then of a
// civilization (2), then anyone's (0, or a civilization's for a player of
// any, -2, which becomes that one's); for fewer than `player_count`, the
// generator's place_start_locations for the rest.
void place_scenario_start_locations(rc::Cpu& c, Map map, int32_t player_count, gaddr<int32_t> player_civs);

// What the scenario places once the game starts (0x005e1140 / 0x005d1ea0,
// C3X's Map_place_scenario_things), the game loop's at a new game of a
// scenario: the camps and victory points, the colonies, cities and units,
// then the records' arrays emptied, each live player's automatic
// improvements and the trade network recomputed and each city's AI given
// its production.
void place_scenario_things(rc::Cpu& c, Map map);
// The tiles' camps, each given its tribe (0x4b where it has none) and two
// units, and their victory points, each made a victory location where the
// list has none there (0x005e1480 / 0x005d21e0).
void place_scenario_camps(rc::Cpu& c, Map map);
// The CLNY records in an order drawn on the game's generator (0x005e1650 /
// 0x005d2370), each of a civilization in play or a live player.
void place_scenario_colonies(rc::Cpu& c, Map map);
// One: its tile's colony, airfield, radar tower and outpost bits cleared,
// then the player's colony, airfield, radar tower or outpost there by its
// `improvement`, none for another (0x005e17b0 / 0x005d24b0).
void place_scenario_colony(rc::Cpu& c, Map map, int32_t player, biq::Colony record);
// The CITY records (0x005e18f0 / 0x005d25f0): those named, then those
// named automatically, each of a civilization in play or a live player;
// the wonders and other buildings the records give, in orders drawn on the
// game's generator; then each city's cultural level and the borders.
void place_scenario_cities(rc::Cpu& c, Map map);
// One (0x005e1df0 / 0x005d2b20): the player's city of the civilization,
// with its size, culture and buildings but the wonders, and its AI's
// production.
void place_scenario_city(rc::Cpu& c, Map map, int32_t player, int32_t civ, biq::City record);
// The UNIT records in an order drawn on the game's generator (0x005e1f90 /
// 0x005d2cc0), each the barbarians', of a civilization in play or of a
// live player.
void place_scenario_units(rc::Cpu& c, Map map);
// One (0x005e2130 / 0x005d2e40): of the record's type (its civilization's
// king's where it asks), or of a strategy of it, by the record's strategy
// or else one drawn among them; with its experience and name.
void place_scenario_unit(rc::Cpu& c, Map map, int32_t player, biq::Unit record);

// The tiles revealed to every live player (0x005e2330 / 0x005d3030,
// C3X's Map_process_after_placing): all of them, or those with bit 15 of
// the features; then the map view's tiles redrawn.
void reveal(rc::Cpu& c, Map map, bool all);

} // namespace civ3::map

namespace civ3::scenario {

// The SLOC records made anew from the map's tiles with a start location's
// bit (0x005a7ae0 / 0x0059a020), anyone's, in the tiles' order.
void start_locations_from_tiles(rc::Cpu& c, Scenario s);

} // namespace civ3::scenario

namespace civ3::players {

// A camp's tribe in play and two of the scenario's basic barbarian units at
// (x, y) for it, as conscripts (0x0056ba00 / 0x0055f990), of the barbarian
// player.
void place_camp_units(rc::Cpu& c, Player p, int32_t tribe, int32_t x, int32_t y);

} // namespace civ3::players

CIV3_NATIVE(thiscall, civ3::map::set_up_scenario, map_set_up_scenario);
CIV3_NATIVE(thiscall, civ3::map::place_scenario_start_locations, map_place_scenario_start_locations);
CIV3_NATIVE(thiscall, civ3::map::place_scenario_things, map_place_scenario_things);
CIV3_NATIVE(thiscall, civ3::map::place_scenario_camps, map_place_scenario_camps);
CIV3_NATIVE(thiscall, civ3::map::place_scenario_colonies, map_place_scenario_colonies);
CIV3_NATIVE(thiscall, civ3::map::place_scenario_colony, map_place_scenario_colony);
CIV3_NATIVE(thiscall, civ3::map::place_scenario_cities, map_place_scenario_cities);
CIV3_NATIVE(thiscall, civ3::map::place_scenario_city, map_place_scenario_city);
CIV3_NATIVE(thiscall, civ3::map::place_scenario_units, map_place_scenario_units);
CIV3_NATIVE(thiscall, civ3::map::place_scenario_unit, map_place_scenario_unit);
CIV3_NATIVE(thiscall, civ3::map::reveal, map_reveal);
CIV3_NATIVE(thiscall, civ3::scenario::start_locations_from_tiles, scenario_start_locations_from_tiles);
CIV3_NATIVE(thiscall, civ3::players::place_camp_units, player_place_camp_units);

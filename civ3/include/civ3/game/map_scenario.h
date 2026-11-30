// Scenario map setup and placement of scenario camps, colonies, cities, and units.
#pragma once

#include "civ3/game/biq/map_objects.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::map {

// 0x005d1840
void set_up_scenario(Map* map, int32_t player_count, gaddr<int32_t> player_civs);
// 0x005d1980
void place_scenario_start_locations(Map* map, int32_t player_count, gaddr<int32_t> player_civs);
// 0x005d1ea0
void place_scenario_things(Map* map);
// 0x005d21e0
void place_scenario_camps(Map* map);
// 0x005d2370
void place_scenario_colonies(Map* map);
// 0x005d24b0
void place_scenario_colony(Map* map, int32_t player, biq::Colony* record);
// 0x005d25f0
void place_scenario_cities(Map* map);
// 0x005d2b20
void place_scenario_city(Map* map, int32_t player, int32_t civ, biq::City* record);
// 0x005d2cc0
void place_scenario_units(Map* map);
// 0x005d2e40
void place_scenario_unit(Map* map, int32_t player, biq::Unit* record);
// 0x005d3030
void reveal(Map* map, bool all);

} // namespace civ3::map

namespace civ3::scenario {

// 0x0059a020
void start_locations_from_tiles(Scenario* s);

} // namespace civ3::scenario

namespace civ3::players {

// 0x0055f990
void place_camp_units(Player* p, int32_t tribe, int32_t x, int32_t y);

} // namespace civ3::players

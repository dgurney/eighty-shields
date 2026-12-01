// A city's pollution (civ3/include/civ3/game/city.h): what its population and
// its buildings make, and the pollution that may appear on a tile of its area
// each turn.
//
// The original inlines the tests of its buildings in the total, and the
// tiles' index as tile_at's; neighbor_offset's offsets are locals whose
// addresses it passes, which stay where its frame has them.

#include "civ3/globals.h"
#include "civ3/game/interface.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/scenario.h"
#include "civ3/exe_names.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/game/state.h"
#include <algorithm>

namespace {
namespace source_literals {

CIV3_STRING(str_pollution, "POLLUTION");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Map;
using civ3::Tile;
using civ3::biq::Building;
// The tiles of a city's area besides its own, from which the pollution's
// tile is taken, the chance in a hundred of pollution, and the message's
// pause.
constexpr int32_t area_tiles = 20, percent = 100;
constexpr uint32_t message_pause = 1;

// The city's largest size (RULE city_level_max_size[1]), above which its
// citizens pollute.
int32_t city_max_size(civ3::GameState& rules_state) {
	return rules_state.scenario.rules.city_level_max_size[1];
}

// Whether one of its improvements that is not obsolete for its owner has the
// flag.
bool any_with(civ3::GameState& rules_state, City* city, uint32_t flag) {
	int32_t count = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true)) continue;
		const int32_t tech = civ3::scenario::building(rules_state, b)->obsolete_by;
		if (tech >= 0 && civ3::player(rules_state, city->owner)->has_tech(rules_state, tech)) continue;
		if (civ3::scenario::building(rules_state, b)->flags & flag) ++count;
	}
	return count != 0;
}

// Its citizens' over the city's largest size, 1 with mass transit [likely]
// (a building that removes the population's pollution).
int32_t from_population(civ3::GameState& rules_state, City* city) {
	const int32_t size = city->population.size, largest = city_max_size(rules_state);
	if (size <= largest) return 0;
	int32_t p = size - largest;
	if (p > 0 && any_with(rules_state, city, Building::removes_population_pollution)) p = 1;
	return std::max<int32_t>(p, 0);
}

// Its improvements', 1 with a building that reduces it [likely: a recycling
// centre].
int32_t from_buildings(civ3::GameState& rules_state, City* city) {
	int32_t p = city->pollution;
	if (p > 0 && any_with(rules_state, city, Building::reduces_buildings_pollution)) p = 1;
	return std::max<int32_t>(p, 0);
}

} // namespace

int32_t civ3::City::pollution_from_population(civ3::GameState& rules_state) {
	City* city = this;
	return from_population(rules_state, city);
}

int32_t civ3::City::pollution_from_buildings(civ3::GameState& rules_state) {
	City* city = this;
	return from_buildings(rules_state, city);
}

int32_t civ3::City::total_pollution(civ3::GameState& rules_state) {
	City* city = this;
	const int32_t population = from_population(rules_state, city);
	return from_buildings(rules_state, city) + population;
}

// The chance is the total pollution in a hundred, of the game's random
// numbers; the tile is the first in the city's area, from a random one of
// the 20 round, that is on the map, the city's and not water.
// neighbor_offset's offsets are locals 0xc and 8 below the entry esp.
void civ3::City::spawn_pollution(civ3::GameState& rules_state) {
	City* city = this;
	const int32_t buildings = city->pollution_from_buildings(rules_state);
	const int32_t total = buildings + city->pollution_from_population(rules_state);
	if (total <= 0) return;
	Random* random = &rules_state.game.random;
	if ((random->draw(percent) & 0xFFFF) >= total) return;
	const int32_t start = random->draw(area_tiles) & 0xFFFF;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	for (int32_t i = 1; i <= area_tiles; ++i) {
		map::neighbor_offset((i + start) % area_tiles + 1, dx, dy);
		Map* map = &rules_state.scenario.map;
		const int32_t x = map->wrap_x(city->x + (*dx));
		const int32_t y = map->wrap_y(city->y + (*dy));
		if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
		const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
		const auto tile = [&] { return map->tile(rules_state, index); };
		if (tile()->city_area != city->id) continue;
		if (static_cast<uint8_t>(tile()->is_water())) continue;
		tile()->set_flags(rules_state, static_cast<int32_t>(Tile::overlays), Tile::pollution, x, y);
		if (int32_t{city->owner} != civ3::game::the_interface().screen_player()) return;
		civ3::engine::text_param_string(0, city->name.ptr(), -1, -1);
		civ3::game::the_interface().map_message(city->x, city->y, ::source_literals::str_pollution.ptr(), static_cast<int32_t>(message_pause));
		return;
	}
}


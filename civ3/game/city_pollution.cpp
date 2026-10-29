// A city's pollution (civ3/include/civ3/game/city.h, docs/re/cities.md,
// "Pollution and culture"): what its population and its buildings make, and
// the pollution that may appear on a tile of its area each turn. The code is
// the same in both releases.
//
// The original inlines the tests of its buildings in the total, and the
// tiles' index as tile_at's; neighbor_offset's offsets are locals whose
// addresses it passes, which stay where its frame has them.

#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/override.h"

CIV3_RECOMPILED(text_param_string);
CIV3_HAND_WRITTEN(main_screen_map_message);

namespace {

using civ3::City;
using civ3::Map;
using civ3::Tile;
using civ3::biq::Building;
using rc::Cpu;

// The tiles of a city's area besides its own, from which the pollution's
// tile is taken, the chance in a hundred of pollution, and the message's
// pause.
constexpr int32_t area_tiles = 20, percent = 100;
constexpr uint32_t pause = 1;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t at_least_0(int32_t v) { return v < 0 ? 0 : v; }

int32_t building_count(const Cpu& c) { return civ3::Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
Building building(const Cpu& c, int32_t b) {
	return civ3::Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)];
}
// The city's largest size (RULE city_level_max_size[1]), above which its
// citizens pollute.
int32_t city_max_size(const Cpu& c) {
	return civ3::Field<int32_t>(c.mem, civ3::globals::scenario_city_level_max_size + 4);
}

// Whether one of its improvements that is not obsolete for its owner has the
// flag.
bool any_with(Cpu& c, const City& city, uint32_t flag) {
	int32_t count = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!civ3::direct<civ3::cities::has_improvement>(c, city, b, true)) continue;
		const int32_t tech = building(c, b).obsolete_by();
		if (tech >= 0 && civ3::direct<civ3::players::has_tech>(c, civ3::player(c, city.owner()), tech)) continue;
		if (building(c, b).flags() & flag) ++count;
	}
	return count != 0;
}

// Its citizens' over the city's largest size, 1 with mass transit [likely]
// (a building that removes the population's pollution).
int32_t from_population(Cpu& c, const City& city) {
	const int32_t size = city.population().size(), largest = city_max_size(c);
	if (size <= largest) return 0;
	int32_t p = minus(size, largest);
	if (p > 0 && any_with(c, city, Building::removes_population_pollution)) p = 1;
	return at_least_0(p);
}

// Its improvements', 1 with a building that reduces it [likely: a recycling
// centre].
int32_t from_buildings(Cpu& c, const City& city) {
	int32_t p = city.pollution();
	if (p > 0 && any_with(c, city, Building::reduces_buildings_pollution)) p = 1;
	return at_least_0(p);
}

} // namespace

namespace civ3::cities {

int32_t pollution_from_population(rc::Cpu& c, City city) { return from_population(c, city); }
int32_t pollution_from_buildings(rc::Cpu& c, City city) { return from_buildings(c, city); }

int32_t total_pollution(rc::Cpu& c, City city) {
	const int32_t population = from_population(c, city);
	return plus(from_buildings(c, city), population);
}

// The chance is the total pollution in a hundred, of the game's random
// numbers; the tile is the first in the city's area, from a random one of
// the 20 round, that is on the map, the city's and not water.
// neighbor_offset's offsets are locals 0xc and 8 below the entry esp.
void spawn_pollution(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0xc;
	const int32_t buildings = direct<pollution_from_buildings>(c, city);
	const int32_t total = plus(buildings, direct<pollution_from_population>(c, city));
	if (total <= 0) return;
	const Random random = the_game(c).random();
	if ((direct<random::draw>(c, random, percent) & 0xFFFF) >= total) return;
	const int32_t start = direct<random::draw>(c, random, area_tiles) & 0xFFFF;
	const gaddr<int32_t> dx(c.esp - 0xc), dy(c.esp - 8);
	for (int32_t i = 1; i <= area_tiles; ++i) {
		direct_at<map::neighbor_offset>(c, depth, plus(i, start) % area_tiles + 1, dx, dy);
		const Map map = the_map(c);
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, dx.addr)));
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(city.y(), Field<int32_t>(c.mem, dy.addr)));
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
		const auto tile = [&] { return direct_at<map::tile>(c, depth, map, index); };
		if (tile().city_area() != city.id()) continue;
		if (static_cast<uint8_t>(tile().call_virtual(c, Tile::is_water))) continue;
		tile().call_virtual(c, Tile::set_flags, {Tile::overlays, Tile::pollution, u32(x), u32(y)});
		if (int32_t{city.owner()} != Field<int32_t>(c.mem, globals::screen_player)) return;
		call(c, civ3_text_param_string, {0, city.name().addr, ~0u, ~0u});
		call_method(c, civ3_main_screen_map_message, globals::main_screen,
		            {u32(city.x()), u32(city.y()), globals::str_pollution, pause});
		return;
	}
}

} // namespace civ3::cities

CIV3_ADAPTER(city_pollution_from_population, civ3::cities::pollution_from_population);
CIV3_ADAPTER(city_pollution_from_buildings, civ3::cities::pollution_from_buildings);
CIV3_ADAPTER(city_total_pollution, civ3::cities::total_pollution);
CIV3_ADAPTER(city_spawn_pollution, civ3::cities::spawn_pollution);

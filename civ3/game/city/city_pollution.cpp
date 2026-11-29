// A city's pollution (civ3/include/civ3/game/city.h): what its population and
// its buildings make, and the pollution that may appear on a tile of its area
// each turn.
//
// The original inlines the tests of its buildings in the total, and the
// tiles' index as tile_at's; neighbor_offset's offsets are locals whose
// addresses it passes, which stay where its frame has them.

#include "civ3/guest/frame.h"
#include "civ3/game/interface.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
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
int32_t city_max_size() {
	return civ3::the_scenario().rules().city_level_max_size()[1];
}

// Whether one of its improvements that is not obsolete for its owner has the
// flag.
bool any_with(const City& city, uint32_t flag) {
	int32_t count = 0;
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
		if (!civ3::cities::has_improvement(city, b, true)) continue;
		const int32_t tech = civ3::scenario::building(b).obsolete_by();
		if (tech >= 0 && civ3::players::has_tech(civ3::player(city.owner()), tech)) continue;
		if (civ3::scenario::building(b).flags() & flag) ++count;
	}
	return count != 0;
}

// Its citizens' over the city's largest size, 1 with mass transit [likely]
// (a building that removes the population's pollution).
int32_t from_population(const City& city) {
	const int32_t size = city.population().size(), largest = city_max_size();
	if (size <= largest) return 0;
	int32_t p = size - largest;
	if (p > 0 && any_with(city, Building::removes_population_pollution)) p = 1;
	return std::max<int32_t>(p, 0);
}

// Its improvements', 1 with a building that reduces it [likely: a recycling
// centre].
int32_t from_buildings(const City& city) {
	int32_t p = city.pollution();
	if (p > 0 && any_with(city, Building::reduces_buildings_pollution)) p = 1;
	return std::max<int32_t>(p, 0);
}

} // namespace

namespace civ3::cities {

int32_t pollution_from_population(City city) { return from_population(city); }
int32_t pollution_from_buildings(City city) { return from_buildings(city); }

int32_t total_pollution(City city) {
	const int32_t population = from_population(city);
	return from_buildings(city) + population;
}

// The chance is the total pollution in a hundred, of the game's random
// numbers; the tile is the first in the city's area, from a random one of
// the 20 round, that is on the map, the city's and not water.
// neighbor_offset's offsets are locals 0xc and 8 below the entry esp.
void spawn_pollution(City city) {
	const int32_t buildings = pollution_from_buildings(city);
	const int32_t total = buildings + pollution_from_population(city);
	if (total <= 0) return;
	const Random random = the_game().random();
	if ((random::draw(random, percent) & 0xFFFF) >= total) return;
	const int32_t start = random::draw(random, area_tiles) & 0xFFFF;
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	for (int32_t i = 1; i <= area_tiles; ++i) {
		map::neighbor_offset((i + start) % area_tiles + 1, dx, dy);
		const Map map = the_map();
		const int32_t x = map::wrap_x(map, city.x() + deref(dx));
		const int32_t y = map::wrap_y(map, city.y() + deref(dy));
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
		const auto tile = [&] { return map::tile(map, index); };
		if (tile().city_area() != city.id()) continue;
		if (static_cast<uint8_t>(tile().is_water())) continue;
		tile().set_flags(static_cast<int32_t>(Tile::overlays), Tile::pollution, x, y);
		if (int32_t{city.owner()} != civ3::game::the_interface().screen_player()) return;
		civ3::engine::text_param_string(0, city.name().ptr(), -1, -1);
		civ3::game::the_interface().map_message(city.x(), city.y(), ::source_literals::str_pollution.ptr(), static_cast<int32_t>(message_pause));
		return;
	}
}

} // namespace civ3::cities


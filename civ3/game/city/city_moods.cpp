// The steps of a city's happiness (civ3/include/civ3/game/city.h) that
// city_recompute_happiness (civ3/game/city_yields.cpp) takes: its citizens'
// first moods, the content faces of a war that others started, the unhappy
// faces of war weariness and of citizens of an enemy's nation, the moods
// changed, and its owner's cities on its landmass with a building.
//
// The original reads the players' fields at their players_ globals,
// indexed by the player, as the tester keeps them.

#include "civ3/guest/bytes.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"
#include <algorithm>

namespace {

using civ3::Citizen;
using civ3::City;
using civ3::IdList;
using civ3::Tile;
using civ3::biq::Building;
constexpr int32_t player_count = 32;
// The war weariness toward a player (Player's unknown_cb0) past which its
// unhappiness is doubled, whole and halved.
constexpr int32_t doubled_past = 120, whole_past = 60, halved_past = 30;
// A government whose war weariness is its city's whole size, not half
// (GOVT war_weariness 2, a democracy's).
constexpr int32_t whole_weariness = 2;
// The wonder flag of a wonder that reduces war weariness in all its
// owner's cities.
constexpr uint32_t wonder_reduces_weariness = 1u << 11;

int32_t weariness(int32_t player, int32_t other) {
	return civ3::player(player).unknown_cb0()[other];
}
// A citizen that neither resists nor is a specialist: one whose mood counts.
bool has_mood(const Citizen& z) { return !z.status() && !civ3::citizens::is_specialist(z); }
Tile city_tile(const City& city) {
	const civ3::Map map = civ3::the_map();
	return civ3::map::tile_at(map, city.x(), city.y());
}

} // namespace

namespace civ3::cities {

// Its citizens' unhappiness cleared, and each that neither resists nor is a
// specialist content up to its owner's difficulty's content citizens, the
// others unhappy, whom crowding counts.
void set_base_moods(City city) {
	for (uint32_t k = 0; k < City::unhappy_causes; ++k) city.unhappiness()[k] = 0;
	const int32_t limit = civ3::the_scenario().difficulties()[
		civ3::player(city.owner()).difficulty()].content_citizens();
	const IdList zs = city.citizens();
	int32_t content = 0, unhappy = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z(zs.object(i).as<Citizen>());
		if (!z || !has_mood(z)) continue;
		if (content < limit) {
			z.mood() = Citizen::content;
			++content;
		} else {
			z.mood() = Citizen::unhappy;
			++unhappy;
		}
	}
	city.unhappiness()[City::unhappy_crowding] = static_cast<uint8_t>(city.unhappiness()[City::unhappy_crowding] + unhappy);
}

// A quarter of its size for each player in the game it is at war with whose
// war weariness toward its owner is below 0, at most its size, to `happy`.
void add_war_happiness(City city, gaddr<int32_t>, gaddr<int32_t> happy) {
	int32_t faces = 0;
	for (int32_t j = 1; j < player_count; ++j) {
		if (!civ3::game::player_in_game(civ3::player(j).id()) || !civ3::player(city.owner()).is_at_war_with(j) || weariness(city.owner(), j) >= 0) continue;
		faces = faces + city.population().size() / 4;
	}
	const int32_t size = city.population().size();
	deref(happy) += size < faces ? size : faces;
}

// Of a government with war weariness, for each player in the game it is at
// war with: its size (half of it but under a government of whole
// weariness), doubled, whole or halved by the weariness toward that player,
// none at 30 or below. Less a quarter of its size for each building it has
// that reduces it and one for each such wonder of its owner's, at least 0
// and at most its size, taken from `happy` and counted as the war's.
void add_war_weariness(City city, gaddr<int32_t>, gaddr<int32_t> happy) {
	const int32_t owner = city.owner();
	const int32_t kind = civ3::the_scenario().governments()[
		civ3::player(owner).government()].war_weariness();
	if (!kind) return;
	int32_t faces = 0;
	for (int32_t j = 1; j < player_count; ++j) {
		if (!civ3::game::player_in_game(civ3::player(j).id()) || !civ3::player(owner).is_at_war_with(j)) continue;
		const int32_t w = weariness(owner, j);
		int32_t v = 0;
		if (w > 0) {
			const int32_t size = city.population().size();
			v = kind == whole_weariness ? size : size / 2;
			if (w > doubled_past) v = v + v;
			else if (w <= whole_past) v = w > halved_past ? v / 2 : 0;
		}
		faces = faces + v;
	}
	int32_t police = 0;
	for (int32_t b = 0; b < civ3::the_scenario().building_count().get(); ++b) {
		if (!has_improvement(city, b, true)) continue;
		const int32_t tech = civ3::scenario::building(b).obsolete_by();
		if (tech >= 0 && players::has_tech(player(city.owner()), tech)) continue;
		if (civ3::scenario::building(b).flags() & Building::reduces_war_weariness) ++police;
	}
	const int32_t reduced = static_cast<int32_t>(static_cast<uint32_t>(city.population().size() / 4) * static_cast<uint32_t>(police));
	if (reduced > 0) faces = std::max<int32_t>(faces - reduced, 0);
	const int32_t wonders =
		players::count_wonders_with_flag(player(city.owner()), wonder_reduces_weariness, City{0});
	if (wonders > 0) faces = std::max<int32_t>(faces - wonders, 0);
	const int32_t size = city.population().size();
	if (size < faces) faces = size;
	deref(happy) -= faces;
	city.unhappiness()[City::unhappy_war_weariness] =
		static_cast<uint8_t>(city.unhappiness()[City::unhappy_war_weariness] + faces);
}

// One for each citizen that does not resist, of another race than its
// owner's, whose race a player in the game plays that its owner is at war
// with, taken from `happy` and counted as aggression's.
void add_nationality_unhappiness(City city, gaddr<int32_t>, gaddr<int32_t> happy) {
	const IdList zs = city.citizens();
	int32_t faces = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z(zs.object(i).as<Citizen>());
		if (!z || z.status()) continue;
		const int32_t race = z.race();
		if (race == civ3::player(city.owner()).race()) continue;
		const auto civ = civ3::the_scenario().civilizations()[race];
		const auto nation = civ3::biq::civilization::player(civ);
		if (nation == -1 || !civ3::game::player_in_game(civ3::player(nation).id()) || !civ3::player(city.owner()).is_at_war_with(nation)) continue;
		++faces;
	}
	deref(happy) -= faces;
	city.unhappiness()[City::unhappy_aggression] =
		static_cast<uint8_t>(city.unhappiness()[City::unhappy_aggression] + faces);
}

// Up to `n` citizens in mood `from` put in `to`, neither resisting nor of
// the moods 3 and 4: first, up to the city's count of aggression's faces,
// citizens of another race where they become unhappy, its owner's where they
// stop being unhappy; then any. The number changed.
int32_t change_moods(City city, int32_t n, int32_t from, int32_t to) {
	if (from == Citizen::specialist || to == Citizen::specialist) return 0;
	if (from == Citizen::resisting || to == Citizen::resisting) return 0;
	const IdList zs = city.citizens();
	int32_t changed = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		if (n == 0 || changed >= city.unhappiness()[City::unhappy_aggression]) break;
		const Citizen z(zs.object(i).as<Citizen>());
		if (!z) continue;
		const bool foreign = z.race() != civ3::player(city.owner()).race();
		if (!(foreign ? to == Citizen::unhappy : from == Citizen::unhappy)) continue;
		if (!has_mood(z) || z.mood() != from) continue;
		z.mood() = to;
		--n;
		++changed;
	}
	for (int32_t i = 0; i <= zs.last() && n != 0; ++i) {
		const Citizen z(zs.object(i).as<Citizen>());
		if (!z || !has_mood(z) || z.mood() != from) continue;
		z.mood() = to;
		--n;
		++changed;
	}
	return changed;
}

// The other cities of its owner whose tile is on its own tile's landmass
// that have the building.
int32_t count_on_continent(City city, int32_t b) {
	const IdList cities = the_city_list();
	int32_t count = 0;
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City other(cities.object(i).as<City>());
		if (!other || other.owner() != city.owner() || other.id() == city.id()) continue;
		const Tile there = city_tile(other);
		const auto mine = static_cast<int16_t>(city_tile(city).get_landmass());
		if (static_cast<int16_t>(there.get_landmass()) != mine) continue;
		if (has_improvement(other, b, true)) ++count;
	}
	return count;
}

} // namespace civ3::cities


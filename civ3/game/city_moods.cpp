// The steps of a city's happiness (civ3/include/civ3/game/city.h) that
// city_recompute_happiness (civ3/game/city_yields.cpp) takes: its citizens'
// first moods, the content faces of a war that others started, the unhappy
// faces of war weariness and of citizens of an enemy's nation, the moods
// changed, and its owner's cities on its landmass with a building.
//
// The original reads the players' fields at their players_ globals,
// indexed by the player, as the tester keeps them.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/override.h"

CIV3_RECOMPILED(race_player);

namespace {

using civ3::Citizen;
using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Tile;
using civ3::biq::Building;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(civ3::Player::Layout);
constexpr int32_t player_count = 32;
// The war weariness toward a player (Player's unknown_cb0) past which its
// unhappiness is doubled, whole and halved.
constexpr int32_t doubled_past = 120, whole_past = 60, halved_past = 30;
// A government whose war weariness is its city's whole size, not half
// (GOVT war_weariness 2, a democracy's).
constexpr int32_t whole_weariness = 2;
// The BLDG flag of a building that reduces war weariness (a police
// station), and the wonder flag of one in all its owner's cities.
constexpr uint32_t reduces_weariness = 1u << 22, wonder_reduces_weariness = 1u << 11;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t at_least_0(int32_t v) { return v < 0 ? 0 : v; }

template <class T> Field<T> of(const Cpu& c, uint32_t global, int32_t player, uint32_t offset = 0) {
	return {c.mem, global + u32(player) * player_size + offset};
}
bool in_game(const Cpu& c, int32_t player) {
	return (civ3::the_game(c).player_bits() & 1u << (u32(of<int32_t>(c, civ3::globals::players_id, player)) & 31)) != 0;
}
bool at_war(const Cpu& c, int32_t player, int32_t other) {
	return of<uint8_t>(c, civ3::globals::players_at_war, player, u32(other)) != 0;
}
int32_t weariness(const Cpu& c, int32_t player, int32_t other) {
	return of<int32_t>(c, civ3::globals::players_unknown_cb0, player, 4 * u32(other));
}
int32_t building_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
Building building(const Cpu& c, int32_t b) {
	return civ3::Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)];
}
// A citizen that neither resists nor is a specialist: one whose mood counts.
bool has_mood(Cpu& c, const Citizen& z) { return !z.status() && !civ3::direct<civ3::citizens::is_specialist>(c, z); }
int32_t tile_index(const civ3::Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile city_tile(Cpu& c, const City& city) {
	const civ3::Map map = civ3::the_map(c);
	return civ3::direct<civ3::map::tile>(c, map, tile_index(map, city.x(), city.y()));
}

} // namespace

namespace civ3::cities {

// Its citizens' unhappiness cleared, and each that neither resists nor is a
// specialist content up to its owner's difficulty's content citizens, the
// others unhappy, whom crowding counts.
void set_base_moods(rc::Cpu& c, City city) {
	for (uint32_t k = 0; k < City::unhappy_causes; ++k) city.unhappiness()[k] = 0;
	const int32_t limit = Ptr<biq::Difficulty>(c.mem, globals::scenario_difficulties)[u32(
		of<int32_t>(c, globals::players_difficulty, city.owner()))].content_citizens();
	const IdList zs = city.citizens();
	int32_t content = 0, unhappy = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z(c, zs.object(i));
		if (!z || !has_mood(c, z)) continue;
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
void add_war_happiness(rc::Cpu& c, City city, gaddr<int32_t>, gaddr<int32_t> happy) {
	int32_t faces = 0;
	for (int32_t j = 1; j < player_count; ++j) {
		if (!in_game(c, j) || !at_war(c, city.owner(), j) || weariness(c, city.owner(), j) >= 0) continue;
		faces = plus(faces, city.population().size() / 4);
	}
	const int32_t size = city.population().size();
	Field<int32_t>(c.mem, happy.addr) += size < faces ? size : faces;
}

// Of a government with war weariness, for each player in the game it is at
// war with: its size (half of it but under a government of whole
// weariness), doubled, whole or halved by the weariness toward that player,
// none at 30 or below. Less a quarter of its size for each building it has
// that reduces it and one for each such wonder of its owner's, at least 0
// and at most its size, taken from `happy` and counted as the war's.
void add_war_weariness(rc::Cpu& c, City city, gaddr<int32_t>, gaddr<int32_t> happy) {
	const int32_t owner = city.owner();
	const int32_t kind = Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(
		of<int32_t>(c, globals::players_government, owner))].war_weariness();
	if (!kind) return;
	int32_t faces = 0;
	for (int32_t j = 1; j < player_count; ++j) {
		if (!in_game(c, j) || !at_war(c, owner, j)) continue;
		const int32_t w = weariness(c, owner, j);
		int32_t v = 0;
		if (w > 0) {
			const int32_t size = city.population().size();
			v = kind == whole_weariness ? size : size / 2;
			if (w > doubled_past) v = plus(v, v);
			else if (w <= whole_past) v = w > halved_past ? v / 2 : 0;
		}
		faces = plus(faces, v);
	}
	int32_t police = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!direct<has_improvement>(c, city, b, true)) continue;
		const int32_t tech = building(c, b).obsolete_by();
		if (tech >= 0 && direct<players::has_tech>(c, player(c, city.owner()), tech)) continue;
		if (building(c, b).flags() & reduces_weariness) ++police;
	}
	const int32_t reduced = static_cast<int32_t>(u32(city.population().size() / 4) * u32(police));
	if (reduced > 0) faces = at_least_0(minus(faces, reduced));
	const int32_t wonders =
		direct<players::count_wonders_with_flag>(c, player(c, city.owner()), wonder_reduces_weariness, City{c, 0});
	if (wonders > 0) faces = at_least_0(minus(faces, wonders));
	const int32_t size = city.population().size();
	if (size < faces) faces = size;
	Field<int32_t>(c.mem, happy.addr) -= faces;
	city.unhappiness()[City::unhappy_war_weariness] =
		static_cast<uint8_t>(city.unhappiness()[City::unhappy_war_weariness] + faces);
}

// One for each citizen that does not resist, of another race than its
// owner's, whose race a player in the game plays that its owner is at war
// with, taken from `happy` and counted as aggression's.
void add_nationality_unhappiness(rc::Cpu& c, City city, gaddr<int32_t>, gaddr<int32_t> happy) {
	const IdList zs = city.citizens();
	int32_t faces = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z(c, zs.object(i));
		if (!z || z.status()) continue;
		const int32_t race = z.race();
		if (race == of<int32_t>(c, globals::players_race, city.owner())) continue;
		const auto civ = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(race)];
		const auto nation = static_cast<int32_t>(call_method(c, civ3_race_player, civ.addr));
		if (nation == -1 || !in_game(c, nation) || !at_war(c, city.owner(), nation)) continue;
		++faces;
	}
	Field<int32_t>(c.mem, happy.addr) -= faces;
	city.unhappiness()[City::unhappy_aggression] =
		static_cast<uint8_t>(city.unhappiness()[City::unhappy_aggression] + faces);
}

// Up to `n` citizens in mood `from` put in `to`, neither resisting nor of
// the moods 3 and 4: first, up to the city's count of aggression's faces,
// citizens of another race where they become unhappy, its owner's where they
// stop being unhappy; then any. The number changed.
int32_t change_moods(rc::Cpu& c, City city, int32_t n, int32_t from, int32_t to) {
	if (from == Citizen::specialist || to == Citizen::specialist) return 0;
	if (from == Citizen::resisting || to == Citizen::resisting) return 0;
	const IdList zs = city.citizens();
	int32_t changed = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		if (n == 0 || changed >= city.unhappiness()[City::unhappy_aggression]) break;
		const Citizen z(c, zs.object(i));
		if (!z) continue;
		const bool foreign = z.race() != of<int32_t>(c, globals::players_race, city.owner());
		if (!(foreign ? to == Citizen::unhappy : from == Citizen::unhappy)) continue;
		if (!has_mood(c, z) || z.mood() != from) continue;
		z.mood() = to;
		--n;
		++changed;
	}
	for (int32_t i = 0; i <= zs.last() && n != 0; ++i) {
		const Citizen z(c, zs.object(i));
		if (!z || !has_mood(c, z) || z.mood() != from) continue;
		z.mood() = to;
		--n;
		++changed;
	}
	return changed;
}

// The other cities of its owner whose tile is on its own tile's landmass
// that have the building.
int32_t count_on_continent(rc::Cpu& c, City city, int32_t b) {
	const IdList cities = the_city_list(c);
	int32_t count = 0;
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City other(c, cities.object(i));
		if (!other || other.owner() != city.owner() || other.id() == city.id()) continue;
		const Tile there = city_tile(c, other);
		const auto mine = static_cast<int16_t>(city_tile(c, city).call_virtual(c, Tile::get_landmass));
		if (static_cast<int16_t>(there.call_virtual(c, Tile::get_landmass)) != mine) continue;
		if (direct<has_improvement>(c, other, b, true)) ++count;
	}
	return count;
}

} // namespace civ3::cities

CIV3_ADAPTER(city_set_base_moods, civ3::cities::set_base_moods);
CIV3_ADAPTER(city_add_war_happiness, civ3::cities::add_war_happiness);
CIV3_ADAPTER(city_add_war_weariness, civ3::cities::add_war_weariness);
CIV3_ADAPTER(city_add_nationality_unhappiness, civ3::cities::add_nationality_unhappiness);
CIV3_ADAPTER(city_change_moods, civ3::cities::change_moods);
CIV3_ADAPTER(city_count_on_continent, civ3::cities::count_on_continent);

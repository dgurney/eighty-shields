// The steps of a city's happiness (civ3/include/civ3/game/city.h) that
// city_recompute_happiness (civ3/game/city_yields.cpp) takes: its citizens'
// first moods, the content faces of a war that others started, the unhappy
// faces of war weariness and of citizens of an enemy's nation, the moods
// changed, and its owner's cities on its landmass with a building.
//
// The original reads the players' fields at their players_ globals,
// indexed by the player, as the tester keeps them.

#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/exe_names.h"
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

int32_t weariness(civ3::GameState& rules_state, int32_t player, int32_t other) {
	return civ3::player(rules_state, player)->unknown_cb0[other];
}
// A citizen that neither resists nor is a specialist: one whose mood counts.
bool has_mood(civ3::GameState& rules_state, Citizen* z) { return !z->status && !z->is_specialist(rules_state); }
Tile* city_tile(civ3::GameState& rules_state, City* city) {
	civ3::Map* map = &rules_state.scenario.map;
	return map->tile_at(rules_state, city->x, city->y);
}

} // namespace

// Its citizens' unhappiness cleared, and each that neither resists nor is a
// specialist content up to its owner's difficulty's content citizens, the
// others unhappy, whom crowding counts.
void civ3::City::set_base_moods(civ3::GameState& rules_state) {
	City* city = this;
	for (uint32_t k = 0; k < City::unhappy_causes; ++k) city->unhappiness[k] = 0;
	const int32_t limit = rules_state.scenario.difficulties[
		civ3::player(rules_state, city->owner)->difficulty].content_citizens;
	IdList* zs = &city->citizens;
	int32_t content = 0, unhappy = 0;
	for (int32_t i = 0; i <= zs->last; ++i) {
		Citizen* z(static_cast<Citizen*>(zs->object(i)));
		if (!z || !has_mood(rules_state, z)) continue;
		if (content < limit) {
			z->mood = Citizen::content;
			++content;
		} else {
			z->mood = Citizen::unhappy;
			++unhappy;
		}
	}
	city->unhappiness[City::unhappy_crowding] = static_cast<uint8_t>(city->unhappiness[City::unhappy_crowding] + unhappy);
}

// A quarter of its size for each player in the game it is at war with whose
// war weariness toward its owner is below 0, at most its size, to `happy`.
void civ3::City::add_war_happiness(civ3::GameState& rules_state, int32_t*, int32_t* happy) {
	City* city = this;
	int32_t faces = 0;
	for (int32_t j = 1; j < player_count; ++j) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, j)->id) || !civ3::player(rules_state, city->owner)->is_at_war_with(j) || weariness(rules_state, city->owner, j) >= 0) continue;
		faces = faces + city->population.size / 4;
	}
	const int32_t size = city->population.size;
	(*happy) += size < faces ? size : faces;
}

// Of a government with war weariness, for each player in the game it is at
// war with: its size (half of it but under a government of whole
// weariness), doubled, whole or halved by the weariness toward that player,
// none at 30 or below. Less a quarter of its size for each building it has
// that reduces it and one for each such wonder of its owner's, at least 0
// and at most its size, taken from `happy` and counted as the war's.
void civ3::City::add_war_weariness(civ3::GameState& rules_state, int32_t*, int32_t* happy) {
	City* city = this;
	const int32_t owner = city->owner;
	const int32_t kind = rules_state.scenario.governments[
		civ3::player(rules_state, owner)->government].war_weariness;
	if (!kind) return;
	int32_t faces = 0;
	for (int32_t j = 1; j < player_count; ++j) {
		if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, j)->id) || !civ3::player(rules_state, owner)->is_at_war_with(j)) continue;
		const int32_t w = weariness(rules_state, owner, j);
		int32_t v = 0;
		if (w > 0) {
			const int32_t size = city->population.size;
			v = kind == whole_weariness ? size : size / 2;
			if (w > doubled_past) v = v + v;
			else if (w <= whole_past) v = w > halved_past ? v / 2 : 0;
		}
		faces = faces + v;
	}
	int32_t police = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true)) continue;
		const int32_t tech = civ3::scenario::building(rules_state, b)->obsolete_by;
		if (tech >= 0 && player(rules_state, city->owner)->has_tech(rules_state, tech)) continue;
		if (civ3::scenario::building(rules_state, b)->flags & Building::reduces_war_weariness) ++police;
	}
	const int32_t reduced = static_cast<int32_t>(static_cast<uint32_t>(city->population.size / 4) * static_cast<uint32_t>(police));
	if (reduced > 0) faces = std::max<int32_t>(faces - reduced, 0);
	const int32_t wonders =
		player(rules_state, city->owner)->count_wonders_with_flag(rules_state, wonder_reduces_weariness, nullptr);
	if (wonders > 0) faces = std::max<int32_t>(faces - wonders, 0);
	const int32_t size = city->population.size;
	if (size < faces) faces = size;
	(*happy) -= faces;
	city->unhappiness[City::unhappy_war_weariness] =
		static_cast<uint8_t>(city->unhappiness[City::unhappy_war_weariness] + faces);
}

// One for each citizen that does not resist, of another race than its
// owner's, whose race a player in the game plays that its owner is at war
// with, taken from `happy` and counted as aggression's.
void civ3::City::add_nationality_unhappiness(civ3::GameState& rules_state, int32_t*, int32_t* happy) {
	City* city = this;
	IdList* zs = &city->citizens;
	int32_t faces = 0;
	for (int32_t i = 0; i <= zs->last; ++i) {
		Citizen* z(static_cast<Citizen*>(zs->object(i)));
		if (!z || z->status) continue;
		const int32_t race = z->race;
		if (race == civ3::player(rules_state, city->owner)->race) continue;
		auto& civ = rules_state.scenario.civilizations[race];
		const auto nation = civ.player(rules_state);
		if (nation == -1 || !civ3::game::player_in_game(rules_state, civ3::player(rules_state, nation)->id) || !civ3::player(rules_state, city->owner)->is_at_war_with(nation)) continue;
		++faces;
	}
	(*happy) -= faces;
	city->unhappiness[City::unhappy_aggression] =
		static_cast<uint8_t>(city->unhappiness[City::unhappy_aggression] + faces);
}

// Up to `n` citizens in mood `from` put in `to`, neither resisting nor of
// the moods 3 and 4: first, up to the city's count of aggression's faces,
// citizens of another race where they become unhappy, its owner's where they
// stop being unhappy; then any. The number changed.
int32_t civ3::City::change_moods(civ3::GameState& rules_state, int32_t n, int32_t from, int32_t to) {
	City* city = this;
	if (from == Citizen::specialist || to == Citizen::specialist) return 0;
	if (from == Citizen::resisting || to == Citizen::resisting) return 0;
	IdList* zs = &city->citizens;
	int32_t changed = 0;
	for (int32_t i = 0; i <= zs->last; ++i) {
		if (n == 0 || changed >= city->unhappiness[City::unhappy_aggression]) break;
		Citizen* z(static_cast<Citizen*>(zs->object(i)));
		if (!z) continue;
		const bool foreign = z->race != civ3::player(rules_state, city->owner)->race;
		if (!(foreign ? to == Citizen::unhappy : from == Citizen::unhappy)) continue;
		if (!has_mood(rules_state, z) || z->mood != from) continue;
		z->mood = to;
		--n;
		++changed;
	}
	for (int32_t i = 0; i <= zs->last && n != 0; ++i) {
		Citizen* z(static_cast<Citizen*>(zs->object(i)));
		if (!z || !has_mood(rules_state, z) || z->mood != from) continue;
		z->mood = to;
		--n;
		++changed;
	}
	return changed;
}

// The other cities of its owner whose tile is on its own tile's landmass
// that have the building.
int32_t civ3::City::count_on_continent(civ3::GameState& rules_state, int32_t b) {
	City* city = this;
	IdList* cities = &rules_state.city_list;
	int32_t count = 0;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* other(static_cast<City*>(cities->object(i)));
		if (!other || other->owner != city->owner || other->id == city->id) continue;
		Tile* there = city_tile(rules_state, other);
		const auto mine = static_cast<int16_t>(city_tile(rules_state, city)->get_landmass());
		if (static_cast<int16_t>(there->get_landmass()) != mine) continue;
		if (other->has_improvement(rules_state, b, true)) ++count;
	}
	return count;
}


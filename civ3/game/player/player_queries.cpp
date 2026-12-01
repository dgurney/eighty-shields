// The players' queries of techs, wonders and sight
// (civ3/include/civ3/game/player.h). The original inlines the test of
// a known tech and the city list's lookup in each.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/engine/audio.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Player;
using civ3::Unit;

// The player's bit in the masks by player, as `shl` takes the count: modulo 32.

// Its bit in the game's mask of the players that know the tech, which nothing
// checks the index of.
bool knows(civ3::GameState& rules_state, uint32_t mask, int32_t tech) {
	return static_cast<uint32_t>(rules_state.game.per_tech_1[tech]) & mask;
}

// A great wonder is obsolete for a player that knows its obsolete_by tech,
// which the tech count is never.
bool obsolete(civ3::GameState& rules_state, Player* p, civ3::biq::Building* b) {
	const int32_t tech = b->obsolete_by;
	return tech != -1 && tech != rules_state.scenario.tech_count && knows(rules_state, civ3::bit(p->id), tech);
}

// The building's government is any, or the player's.
bool allowed(Player* p, civ3::biq::Building* b) {
	const int32_t required = b->required_government;
	return required == -1 || required == p->government;
}

City* great_wonder_city(civ3::GameState& rules_state, int32_t building) {
	return civ3::find_city(&rules_state.city_list, rules_state.game.wonder_city(building));
}

City* small_wonder_city(civ3::GameState& rules_state, Player* p, int32_t building) {
	return civ3::find_city(&rules_state.city_list, p->small_wonder_cities[building]);
}

// Whether a wonder's city counts: the player's (its owner's byte against the
// whole id), and `only` unless that is none.
bool counts(Player* p, City* city, City* only) {
	return city && (!only || city == only) && static_cast<uint32_t>(city->owner) == static_cast<uint32_t>(p->id);
}

// The landmass of (x, y), whose tile the original finds by tile_at's index,
// inlined, from coordinates that are words.
int16_t landmass_at(civ3::GameState& rules_state, int32_t x, int32_t y) {
	civ3::Map* map = &rules_state.scenario.map;
	const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) +
	                        ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	civ3::Tile* t = map->tile(rules_state, static_cast<int32_t>(index));
	return t->get_landmass();
}

// The player's colonies, airbases or radar towers on a landmass: their
// list's objects of its own (the owner's byte against the whole id).
int32_t buildings_on(civ3::GameState& rules_state, Player* p, IdList* buildings, int32_t landmass) {
	int32_t n = 0;
	for (int32_t i = 0; i <= buildings->last; ++i) {
		civ3::MapBuilding* b(static_cast<civ3::MapBuilding*>(buildings->object(i)));
		if (!b || static_cast<uint32_t>(b->owner) != static_cast<uint32_t>(p->id)) continue;
		if (landmass_at(rules_state, b->x, b->y) == landmass) ++n;
	}
	return n;
}

} // namespace

// The unit list's last slot is read once, before the loop.
int32_t civ3::Player::units_in_state_at(civ3::GameState& rules_state, int32_t state, int32_t x, int32_t y) {
	Player* p = this;
	IdList* units = &rules_state.unit_list;
	const int32_t last = units->last;
	int32_t n = 0;
	for (int32_t i = 0; i <= last; ++i) {
		Unit* u(static_cast<Unit*>(units->object(i)));
		if (u && u->owner == p->id && u->x == x && u->y == y && u->state == state) ++n;
	}
	return n;
}

int32_t civ3::Player::units_in_state_on(civ3::GameState& rules_state, int32_t state, int32_t landmass) {
	Player* p = this;
	IdList* units = &rules_state.unit_list;
	int32_t n = 0;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u(static_cast<Unit*>(units->object(i)));
		if (!u || u->owner != p->id) continue;
		if (landmass_at(rules_state, u->x, u->y) == landmass && u->state == state) ++n;
	}
	return n;
}

int32_t civ3::Player::capital_landmass(civ3::GameState& rules_state) {
	Player* p = this;
	City* capital = find_city(&rules_state.city_list, p->capital);
	if (!capital) return -1;
	return landmass_at(rules_state, capital->x, capital->y);
}

// Its own index stands for it, not its id.
int32_t civ3::Player::rivals_on_landmass(civ3::GameState& rules_state, int32_t landmass) {
	Player* p = this;
	const uint32_t in_game = rules_state.game.player_bits;
	int32_t n = 0;
	for (uint32_t q = 1; q < Player::count; ++q) {
		Player* other = player(rules_state, q);
		if (!(in_game & (1u << (static_cast<uint32_t>(other->id) & 31)))) continue;
		if (static_cast<int32_t>(q) == p->id) continue;
		if (other->cities_on_landmass[landmass] > 0) ++n;
	}
	return n;
}

// Of the other players' cities, those city_on_sea says are on the sea (the
// owner's byte against the whole id).
int32_t civ3::Player::foreign_cities_on(civ3::GameState& rules_state, int32_t sea) {
	Player* p = this;
	IdList* cities = &rules_state.city_list;
	int32_t n = 0;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* city = find_city(cities, i);
		if (!city || static_cast<uint32_t>(city->owner) == static_cast<uint32_t>(p->id)) continue;
		if (city->on_sea(rules_state, sea)) ++n;
	}
	return n;
}

// The owner as it sees it, as units::owner_seen_by gives it, which the
// original inlines twice, asking the ability each time.
bool civ3::Player::is_hostile_unit(civ3::GameState& rules_state, Unit* u) {
	Player* p = this;
	const auto seen_owner = [&] {
		const int32_t id = p->id;
		return u->has_ability(rules_state, biq::UnitType::hidden_nationality) && id != -1 && id != 0 && id != u->owner ? 0 : u->owner;
	};
	if (p->at_war[seen_owner()]) return true;
	return (p->contact[seen_owner()] & Player::war_plotted) != 0;
}

int32_t civ3::Player::colonies_on_landmass(civ3::GameState& rules_state, int32_t landmass) {
	Player* p = this;
	return buildings_on(rules_state, p, &rules_state.colony_list, landmass);
}

int32_t civ3::Player::airbases_on_landmass(civ3::GameState& rules_state, int32_t landmass) {
	Player* p = this;
	return buildings_on(rules_state, p, &rules_state.airbase_list, landmass);
}

int32_t civ3::Player::radar_towers_on_landmass(civ3::GameState& rules_state, int32_t landmass) {
	Player* p = this;
	return buildings_on(rules_state, p, &rules_state.radar_tower_list, landmass);
}

namespace civ3::players {

static bool has_tech_for_mask(civ3::GameState& rules_state, int32_t tech, auto mask) {
	if (tech == -1) return true;
	if (tech == rules_state.scenario.tech_count) return false;
	return knows(rules_state, mask(), tech);
}

} // namespace civ3::players

bool civ3::Player::has_tech(civ3::GameState& rules_state, int32_t tech) {
	Player* p = this;
	return players::has_tech_for_mask(rules_state, tech, [&] { return civ3::bit(p->id); });
}

namespace civ3::players {

bool viewer_has_tech(civ3::GameState& rules_state, int32_t viewer, int32_t tech) {
	if (viewer != -1) return player(rules_state, static_cast<uint32_t>(viewer))->has_tech(rules_state, tech);
	// ai_airdrop_value (0x0044b870) asks resource_visible_to for the holder
	// of an empty tile. For player -1, has_tech (0x00561440) gets its bit
	// from 0xa52e98 - 0x20e4 + 0x1c, interface_sounds[26] + 0x20.
	return has_tech_for_mask(rules_state, tech, [&] { return 1u << (rules_state.interface_sounds[26].properties[5] & 31); });
}

} // namespace civ3::players

// The tech count and the arrays are read once, before the loop.
bool civ3::Player::knows_tech_with_flags(civ3::GameState& rules_state, uint32_t flags) {
	Player* p = this;
	Scenario* scenario = &rules_state.scenario;
	const int32_t n = scenario->tech_count;
	biq::Tech* all = scenario->techs;
	for (int32_t i = 0; i < n; ++i) {
		if ((all[static_cast<uint32_t>(i)].flags & flags) == flags && knows(rules_state, civ3::bit(p->id), i)) return true;
	}
	return false;
}

// A building that is a great wonder takes the first branch, whatever its
// small wonder bit, and only there do obsolete wonders not count; the
// original tests the government a second time there, against the same value.
int32_t civ3::Player::count_wonders_with_flag(civ3::GameState& rules_state, uint32_t flags, City* city) {
	Player* p = this;
	int32_t count = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		biq::Building* bldg = &rules_state.scenario.buildings[static_cast<uint32_t>(b)];
		if (!allowed(p, bldg) || !(bldg->wonder_flags & flags)) continue;
		City* at = nullptr;
		if (bldg->characteristics & biq::Building::wonder) {
			if (obsolete(rules_state, p, bldg)) continue;
			at = great_wonder_city(rules_state, b);
		} else if (bldg->characteristics & biq::Building::small_wonder) {
			at = small_wonder_city(rules_state, p, b);
		} else {
			continue;
		}
		if (counts(p, at, city)) ++count;
	}
	return count;
}

// Here a small wonder's bit takes the first branch, and obsolete great
// wonders count too.
int32_t civ3::Player::count_wonders_with_small_flag(civ3::GameState& rules_state, uint32_t flags, City* city) {
	Player* p = this;
	int32_t count = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		biq::Building* bldg = &rules_state.scenario.buildings[static_cast<uint32_t>(b)];
		if (!allowed(p, bldg) || !(bldg->small_wonder_flags & flags)) continue;
		City* at = nullptr;
		if (bldg->characteristics & biq::Building::small_wonder) {
			at = small_wonder_city(rules_state, p, b);
		} else if (bldg->characteristics & biq::Building::wonder) {
			at = great_wonder_city(rules_state, b);
		} else {
			continue;
		}
		if (counts(p, at, city)) ++count;
	}
	return count;
}

bool civ3::Player::has_wonder_doubling_happiness_of(civ3::GameState& rules_state, int32_t building) {
	Player* p = this;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		biq::Building* bldg = &rules_state.scenario.buildings[static_cast<uint32_t>(b)];
		if (!(bldg->characteristics & biq::Building::wonder) || bldg->doubles_happiness_of != building ||
		    !allowed(p, bldg) || obsolete(rules_state, p, bldg))
			continue;
		if (counts(p, great_wonder_city(rules_state, b), nullptr)) return true;
	}
	return false;
}

// Whether one of its cities has the great wonder: the game's city of it,
// owned by it.
bool civ3::Player::has_wonder(civ3::GameState& rules_state, int32_t building) {
	Player* p = this;
	City* city = great_wonder_city(rules_state, building);
	return city && int32_t{city->owner} == p->id;
}

// The original inlines tile_at's index, unchecked, and looks the tile up once
// for each of the four masks, the same tile each time.
bool civ3::Player::sees_tile(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	Map* map = &rules_state.scenario.map;
	const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) +
	                        ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	Tile* t = map->tile(rules_state, static_cast<int32_t>(index));
	const uint32_t seen = t->visible[0] | t->visible[1] | t->visible[2] | t->visible_by_recon;
	return (seen & civ3::bit(p->id)) != 0;
}

// Neither the barbarians count it nor are counted, nor a player itself.
// The original reads the other's relations from the first player's.
void civ3::Player::count_aggression(civ3::GameState& rules_state, int32_t other, int32_t n) {
	Player* p = this;
	if (p->id == 0) return;
	Player* o = player(rules_state, static_cast<uint32_t>(other));
	if (o->id == 0 || other == p->id) return;
	o->relations[p->id][Player::aggression] += n;
	o->relations[p->id][Player::aggression_now] += n;
}

// Its count of each of the first twenty strategies that the type has, less
// n and not below 0.
void civ3::Player::unit_type_lost(civ3::GameState& rules_state, int32_t type, int32_t n) {
	Player* p = this;
	constexpr uint32_t strategies = 20;
	for (uint32_t k = 0; k < strategies; ++k) {
		biq::UnitType* t = &rules_state.scenario.unit_types[static_cast<uint32_t>(type)];
		if (!(t->ai_strategies & 1u << k)) continue;
		const auto v = static_cast<int32_t>(static_cast<uint32_t>(p->units_by_strategy[k]) - static_cast<uint32_t>(n));
		p->units_by_strategy[k] = static_cast<int16_t>(v < 0 ? 0 : v);
	}
}

int32_t civ3::Player::happiness(civ3::GameState& rules_state) {
	Player* p = this;
	int32_t total = 0;
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
		City* city = find_city(&rules_state.city_list, i);
		if (!city || int32_t{city->owner} != p->id) continue;
		total -= city->citizens_in_mood(Citizen::resisting);
		total -= city->citizens_in_mood(Citizen::unhappy);
		total += city->citizens_in_mood(Citizen::happy);
	}
	return total;
}


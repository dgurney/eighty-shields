// What a player can build and what it costs (civ3/include/civ3/game/player.h):
// the cost factor of its difficulty, improvements' and units' costs, and
// the rules of the improvements and unit types it may build, which the
// cities' own (civ3/game/city_queries.cpp) add to.

#include <algorithm>
#include <cstdint>

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::City;
using civ3::Player;
using civ3::PlayerHash;
using civ3::biq::Building;
using civ3::biq::UnitType;
// A person's cost factor, which `full` asks for an AI too; the game's flag
// of accelerated production, which halves it.
constexpr int32_t person_factor = 10;
constexpr uint32_t accelerated = 0x200;
// The game's flags of the space race and of the wonder flag 0x2000's
// buildings [guess: victory conditions].
constexpr uint32_t space_race = 0x2, flag_2000_allowed = 0x4;
// A Building's flag of the improvements a city doesn't build (wealth), the
// characteristic halved for each of the civilization's traits below, and
// the small wonder flags that need the player's flags 1 and 0x100 and half
// the optimal cities; the wonder flag that the space race needs.
constexpr uint32_t not_built = 0x80000;
constexpr uint32_t needs_flag_1 = 0x400, needs_flag_100 = 0x800, needs_cities = 0x20;
constexpr uint32_t wonder_flag_2000 = 0x2000, spaceship_wonder = 0x10;
// The traits whose characteristics halve an improvement's cost, in the
// order the original asks them.
struct Halving {
	uint32_t trait, characteristic;
};
constexpr Halving halvings[] = {{0, 0x2}, {4, 0x100}, {6, 0x400}, {7, 0x800}, {3, 0x20}};
// The scaling of the palace's cost by the cities against the optimal
// number: 6 times the cities over it, from 3 to 10.
constexpr int32_t scale_per_city = 6, scale_least = 3, scale_most = 10;
// The wonder flag that a nuclear weapon's type needs built [guess: the
// Manhattan Project's].
constexpr uint32_t wonder_flag_100 = 0x100;
// A city's order of an improvement.
constexpr int32_t order_improvement = 1;

civ3::biq::Civilization* civilization(civ3::GameState& rules_state, Player* p) {
	return &rules_state.scenario.civilizations[p->race];
}
int32_t optimal_cities(civ3::GameState& rules_state) {
	const int32_t size = rules_state.scenario.map.world.world_size;
	return rules_state.scenario.world_sizes[size].optimal_cities;
}

// Whether it knows a tech of a record's: none, yes; the tech count, never.
bool knows(civ3::GameState& rules_state, Player* p, int32_t tech) {
	if (tech == -1) return true;
	if (tech == rules_state.scenario.tech_count) return false;
	return (static_cast<uint32_t>(rules_state.game.per_tech_1[tech]) & civ3::bit(p->id)) != 0;
}

bool wonder_built(civ3::GameState& rules_state, int32_t b) {
	return rules_state.game.wonder_built(b) != 0;
}

template <class F> void each_city(civ3::GameState& rules_state, Player* p, F f) {
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i)
		if (City* city = civ3::find_city(&rules_state.city_list, i); city && int32_t{city->owner} == p->id)
			if (!f(city)) return;
}

// Whether a city's queue holds an order of the improvement.
bool queued(City* city, int32_t b) {
	for (int32_t i = 0; i < city->queue_count; ++i)
		if (city->queue[i].type == order_improvement && city->queue[i].id == b) return true;
	return false;
}

// Whether the table of the improvements its cities have without building
// them has `key`: from the bucket key_index gives, each in turn round to it.
bool auto_has(Player* p, int32_t key) {
	PlayerHash* h = &p->hash;
	if (!h->buckets) return false;
	const uint32_t start = h->bucket_for(key);
	const auto key_at = [&](uint32_t i) {
		return h->buckets[static_cast<int32_t>(i)].key;
	};
	for (uint32_t i = start;;) {
		if (key_at(i) == key) return true;
		i = static_cast<int32_t>(i + 1) < h->bucket_count ? i + 1 : 0;
		if (i == start) return false;
	}
}

// The cost factor, which the costs inline.
int32_t factor(civ3::GameState& rules_state, Player* p, bool full) {
	civ3::Game* game = &rules_state.game;
	int32_t f = (game->human_players & civ3::bit(p->id)) || full
	                ? person_factor
	                : int32_t{rules_state.scenario.difficulties[game->difficulty].cost_factor};
	if (game->flags & accelerated) f /= 2;
	return f < 1 ? 1 : f;
}

} // namespace

int32_t civ3::Player::food_cost_factor(civ3::GameState& rules_state, bool full) {
	Player* p = this;
	return factor(rules_state, p, full);
}

// Neither the palace, a wonder, a small wonder, an improvement not built nor
// a spaceship part. Its `this` is unread.
bool civ3::Player::improvement_is_plain(civ3::GameState& rules_state, int32_t b) {
	Building* r = civ3::scenario::building(rules_state, b);
	if (r->flags & Building::center_of_empire) return false;
	if (r->characteristics & (Building::wonder | Building::small_wonder)) return false;
	return !(r->flags & not_built) && r->spaceship_part == -1;
}

// Its cost by the factor, halved where one of the civilization's traits
// favours an improvement's characteristic, and the palace's by its cities;
// at least 1.
int32_t civ3::Player::improvement_cost(civ3::GameState& rules_state, int32_t b, bool full) {
	Player* p = this;
	int32_t cost = factor(rules_state, p, full) * civ3::scenario::building(rules_state, b)->cost;
	if (!(civ3::scenario::building(rules_state, b)->characteristics & (Building::wonder | Building::small_wonder))) {
		for (const Halving h : halvings) {
			if (static_cast<uint8_t>(civilization(rules_state, p)->has_trait(static_cast<int32_t>(h.trait))) &&
			    (civ3::scenario::building(rules_state, b)->characteristics & h.characteristic) == h.characteristic) {
				cost /= 2;
				break;
			}
		}
	}
	if (civ3::scenario::building(rules_state, b)->flags & Building::center_of_empire) {
		const int32_t optimal = optimal_cities(rules_state);
		const int32_t n = p->city_count * scale_per_city;
		if (optimal == 0 || (n == INT32_MIN && optimal == -1)) divide_error("Player::improvement_cost");
		const int32_t scale = std::clamp(n / optimal, scale_least, scale_most);
		cost = scale * cost;
	}
	return cost < 1 ? 1 : cost;
}

// Its shields by the factor, in tenths; at least 1.
int32_t civ3::Player::unit_cost(civ3::GameState& rules_state, int32_t type, bool full) {
	Player* p = this;
	const int32_t cost = (factor(rules_state, p, full) * civ3::scenario::unit_type(rules_state, type)->shield_cost) / 10;
	return cost < 1 ? 1 : cost;
}

// Whether its civilization may build the type; the second argument is
// unread.
int32_t civ3::Player::may_build_unit_type(civ3::GameState& rules_state, int32_t type, int32_t) {
	Player* p = this;
	return (civ3::bit(p->race) & civ3::scenario::unit_type(rules_state, type)->available_to) != 0;
}

// The improvement's tech, required buildings and government; with `strict`,
// none of its cities building or queueing a wonder, small wonder or the
// palace, and the spaceship's parts short of the rules'; the space race on
// with its wonder for a part; a wonder not built; the game's flag for one of
// wonder flag 0x2000; a small wonder it has not; its own flags, armies and
// cities for small wonder flags; under mobilization only buildings of
// characteristic 2 or not plain; and none its cities have without building.
bool civ3::Player::can_build_improvement(civ3::GameState& rules_state, int32_t b, bool strict) {
	Player* p = this;
	if (!knows(rules_state, p, civ3::scenario::building(rules_state, b)->required_tech)) return false;
	if (const int32_t req = civ3::scenario::building(rules_state, b)->required_building; req != -1) {
		const int32_t count = civ3::scenario::building(rules_state, b)->required_building_count;
		if (count > 1 && p->building_counts[req] < count) return false;
	}
	if (const int32_t gov = civ3::scenario::building(rules_state, b)->required_government; gov != -1 && p->government != gov) return false;
	Game* game = &rules_state.game;
	if (strict) {
		Building* r = civ3::scenario::building(rules_state, b);
		const bool one_of_a_kind = (r->flags & Building::center_of_empire) ||
		                           (r->characteristics & (Building::wonder | Building::small_wonder)) ||
		                           (!(r->flags & not_built) && r->spaceship_part != -1);
		if (one_of_a_kind && !(r->flags & not_built)) {
			int32_t type{};
			int32_t id{};
			bool building_it = false;
			each_city(rules_state, p, [&](City* city) {
				city->get_order(&type, &id);
				building_it = (type == order_improvement && id == b) ||
				              queued(city, b);
				return !building_it;
			});
			if (building_it) return false;
		}
		if (const int32_t part = civ3::scenario::building(rules_state, b)->spaceship_part; part != -1) {
			int32_t count = p->spaceship_parts[part];
			for (int32_t j = 0; j < rules_state.scenario.building_count; ++j) {
				if (civ3::scenario::building(rules_state, j)->spaceship_part != part) continue;
				each_city(rules_state, p, [&](City* city) {
					if (city->order.type == order_improvement && city->order.id == j) ++count;
					for (int32_t i = 0; i < city->queue_count; ++i)
						if (city->queue[i].type == order_improvement && city->queue[i].id == j) ++count;
					return true;
				});
			}
			if (count == rules_state.scenario.rules.spaceship_parts[part]) return false;
		}
	}
	if (const int32_t part = civ3::scenario::building(rules_state, b)->spaceship_part; part != -1) {
		if (!(game->flags & space_race)) return false;
		if (p->count_wonders_with_small_flag(rules_state, spaceship_wonder, nullptr) == 0) return false;
		if (p->spaceship_parts[part] == rules_state.scenario.rules.spaceship_parts[part]) return false;
	}
	if ((civ3::scenario::building(rules_state, b)->characteristics & Building::wonder) && wonder_built(rules_state, b)) return false;
	Building* r = civ3::scenario::building(rules_state, b);
	const bool flag_2000 = (r->wonder_flags & wonder_flag_2000) != 0;
	if (flag_2000 && !(game->flags & flag_2000_allowed)) return false;
	if ((r->characteristics & Building::small_wonder) && p->small_wonder_cities[b] != -1) return false;
	const uint32_t small = r->small_wonder_flags;
	if ((small & needs_flag_1) && !(p->flags & 0x1)) return false;
	if ((small & needs_flag_100) && !(p->flags & 0x100)) return false;
	if (p->army_count < r->armies_required) return false;
	if ((small & needs_cities) && p->city_count < optimal_cities(rules_state) / 2) return false;
	if (p->mobilized == 1 && !(r->characteristics & 0x2) && !(r->flags & not_built) && !flag_2000 && r->spaceship_part == -1)
		return false;
	return !auto_has(p, b);
}

// The type's base type of none for a person; a king only with
// `allow_kings`; its civilization's and tech; not the rules' unit of a
// battle; an army within the cities per army; and for a unit that needs a
// wonder of flag 0x100, that wonder built, or the small wonder in one of its
// cities. `passed_on` is unread.
bool civ3::Player::can_build_unit(civ3::GameState& rules_state, int32_t type, int32_t, bool allow_kings) {
	Player* p = this;
	if ((rules_state.game.human_players & civ3::bit(p->id)) && civ3::scenario::unit_type(rules_state, type)->base_type != -1) return false;
	if (!allow_kings && civ3::scenario::unit_type(rules_state, type)->has_ability(UnitType::king)) return false;
	if (!(civ3::scenario::unit_type(rules_state, type)->available_to & civ3::bit(p->race))) return false;
	if (!knows(rules_state, p, civ3::scenario::unit_type(rules_state, type)->required_tech)) return false;
	if (type == rules_state.scenario.rules.battle_created_unit) return false;
	if (civ3::scenario::unit_type(rules_state, type)->has_ability(int32_t{UnitType::army}) &&
	    (int32_t{p->army_count} + 1) * rules_state.scenario.rules.cities_per_army > p->city_count)
		return false;
	if (!civ3::scenario::unit_type(rules_state, type)->has_ability(UnitType::nuclear)) return true;
	bool found = false;
	for (int32_t j = 0; j < rules_state.scenario.building_count; ++j) {
		Building* r = civ3::scenario::building(rules_state, j);
		if (!(r->wonder_flags & wonder_flag_100)) continue;
		if (r->characteristics & Building::wonder) {
			if (wonder_built(rules_state, j)) return true;
		} else if (r->characteristics & Building::small_wonder) {
			each_city(rules_state, p, [&](City* city) {
				if (!city->has_improvement(rules_state, j, true)) return true;
				found = true;
				return false;
			});
		}
	}
	return found;
}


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
#include "civ3/override.h"

CIV3_RECOMPILED(city_get_order);
CIV3_RECOMPILED(game_wonder_built);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Player;
using civ3::PlayerHash;
using civ3::biq::Building;
using civ3::biq::UnitType;
using rc::Cpu;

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
// The unit types' abilities: a leader (a king), an army, and one that needs
// a wonder of flag 0x100 built [guess: nuclear weapons].
constexpr int32_t ability_needs_wonder = 0x10, ability_king = 0x1d;
constexpr uint32_t wonder_flag_100 = 0x100;
// A city's order of an improvement.
constexpr int32_t order_improvement = 1;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Building building(const Cpu& c, int32_t b) { return civ3::Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)]; }
UnitType unit_type(const Cpu& c, int32_t t) { return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)]; }
int32_t building_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
civ3::biq::Rules rules(const Cpu& c) { return civ3::the_scenario(c).rules(); }
civ3::biq::Civilization civilization(const Cpu& c, const Player& p) {
	return civ3::Ptr<civ3::biq::Civilization>(c.mem, civ3::globals::scenario_civilizations)[u32(p.race())];
}
int32_t optimal_cities(const Cpu& c) {
	const int32_t size = civ3::the_map(c).world().world_size();
	return civ3::Ptr<civ3::biq::WorldSize>(c.mem, civ3::globals::scenario_world_sizes)[u32(size)].optimal_cities();
}

// Whether it knows a tech of a record's: none, yes; the tech count, never.
bool knows(const Cpu& c, const Player& p, int32_t tech) {
	if (tech == -1) return true;
	if (tech == Field<int32_t>(c.mem, civ3::globals::scenario_tech_count)) return false;
	return (static_cast<uint32_t>(civ3::the_game(c).per_tech_1()[u32(tech)].get()) & bit(p.id())) != 0;
}

bool wonder_built(Cpu& c, int32_t b) {
	return static_cast<uint8_t>(civ3::call_method(c, civ3_game_wonder_built, civ3::globals::game, {u32(b)})) != 0;
}

template <class F> void each_city(const Cpu& c, const Player& p, F f) {
	for (int32_t i = 0; i <= civ3::the_city_list(c).last(); ++i)
		if (const City city = civ3::find_city(civ3::the_city_list(c), i); city && int32_t{city.owner()} == p.id())
			if (!f(city)) return;
}

// Whether a city's queue holds an order of the improvement.
bool queued(const City& city, int32_t b) {
	for (int32_t i = 0; i < city.queue_count(); ++i)
		if (city.queue()[u32(i)].type() == order_improvement && city.queue()[u32(i)].id() == b) return true;
	return false;
}

// Whether the table of the improvements its cities have without building
// them has `key`: from the bucket key_index gives, each in turn round to it.
bool auto_has(Cpu& c, const Player& p, int32_t key) {
	const PlayerHash h = p.hash();
	if (!h.buckets()) return false;
	const uint32_t start = h.call_virtual(c, PlayerHash::key_index, {u32(key)});
	const auto key_at = [&](uint32_t i) {
		return static_cast<int32_t>(rc::rd32(c.mem, h.buckets() + i * PlayerHash::bucket_size));
	};
	for (uint32_t i = start;;) {
		if (key_at(i) == key) return true;
		i = static_cast<int32_t>(i + 1) < h.bucket_count() ? i + 1 : 0;
		if (i == start) return false;
	}
}

// The cost factor, which the costs inline.
int32_t factor(const Cpu& c, const Player& p, bool full) {
	const civ3::Game game = civ3::the_game(c);
	int32_t f = (game.human_players() & bit(p.id())) || full
	                ? person_factor
	                : int32_t{civ3::Ptr<civ3::biq::Difficulty>(c.mem, civ3::globals::scenario_difficulties)[u32(game.difficulty())].cost_factor()};
	if (game.flags() & accelerated) f /= 2;
	return f < 1 ? 1 : f;
}

} // namespace

namespace civ3::players {

int32_t food_cost_factor(rc::Cpu& c, Player p, bool full) { return factor(c, p, full); }

// Neither the palace, a wonder, a small wonder, an improvement not built nor
// a spaceship part. Its `this` is unread.
bool improvement_is_plain(rc::Cpu& c, Player, int32_t b) {
	const Building r = building(c, b);
	if (r.flags() & Building::center_of_empire) return false;
	if (r.characteristics() & (Building::wonder | Building::small_wonder)) return false;
	return !(r.flags() & not_built) && r.spaceship_part() == -1;
}

// Its cost by the factor, halved where one of the civilization's traits
// favours an improvement's characteristic, and the palace's by its cities;
// at least 1.
int32_t improvement_cost(rc::Cpu& c, Player p, int32_t b, bool full) {
	int32_t cost = times(factor(c, p, full), building(c, b).cost());
	if (!(building(c, b).characteristics() & (Building::wonder | Building::small_wonder))) {
		for (const Halving h : halvings) {
			if (static_cast<uint8_t>(call_virtual(c, civilization(c, p).addr, biq::Civilization::has_trait, {h.trait})) &&
			    (building(c, b).characteristics() & h.characteristic) == h.characteristic) {
				cost /= 2;
				break;
			}
		}
	}
	if (building(c, b).flags() & Building::center_of_empire) {
		const int32_t optimal = optimal_cities(c);
		const int32_t n = times(p.city_count(), scale_per_city);
		if (optimal == 0 || (n == INT32_MIN && optimal == -1)) divide_error(c, "player_improvement_cost");
		const int32_t scale = std::clamp(n / optimal, scale_least, scale_most);
		cost = times(scale, cost);
	}
	return cost < 1 ? 1 : cost;
}

// Its shields by the factor, in tenths; at least 1.
int32_t unit_cost(rc::Cpu& c, Player p, int32_t type, bool full) {
	const int32_t cost = times(factor(c, p, full), unit_type(c, type).shield_cost()) / 10;
	return cost < 1 ? 1 : cost;
}

// Whether its civilization may build the type; the second argument is
// unread.
int32_t may_build_unit_type(rc::Cpu& c, Player p, int32_t type, int32_t) {
	return (bit(p.race()) & unit_type(c, type).available_to()) != 0;
}

// The improvement's tech, required buildings and government; with `strict`,
// none of its cities building or queueing a wonder, small wonder or the
// palace, and the spaceship's parts short of the rules'; the space race on
// with its wonder for a part; a wonder not built; the game's flag for one of
// wonder flag 0x2000; a small wonder it has not; its own flags, armies and
// cities for small wonder flags; under mobilization only buildings of
// characteristic 2 or not plain; and none its cities have without building.
bool can_build_improvement(rc::Cpu& c, Player p, int32_t b, bool strict) {
	if (!knows(c, p, building(c, b).required_tech())) return false;
	if (const int32_t req = building(c, b).required_building(); req != -1) {
		const int32_t count = building(c, b).required_building_count();
		if (count > 1 && p.building_counts()[u32(req)] < count) return false;
	}
	if (const int32_t gov = building(c, b).required_government(); gov != -1 && p.government() != gov) return false;
	const Game game = the_game(c);
	if (strict) {
		const Building r = building(c, b);
		const bool one_of_a_kind = (r.flags() & Building::center_of_empire) ||
		                           (r.characteristics() & (Building::wonder | Building::small_wonder)) ||
		                           (!(r.flags() & not_built) && r.spaceship_part() != -1);
		if (one_of_a_kind && !(r.flags() & not_built)) {
			constexpr uint32_t depth = 0x28;
			const uint32_t type_at = c.esp - 4, id_at = c.esp - 8;
			bool building_it = false;
			each_city(c, p, [&](const City& city) {
				method_at(c, depth, civ3_city_get_order, city.addr, {type_at, id_at});
				building_it = (rc::rd32(c.mem, type_at) == order_improvement && static_cast<int32_t>(rc::rd32(c.mem, id_at)) == b) ||
				              queued(city, b);
				return !building_it;
			});
			if (building_it) return false;
		}
		if (const int32_t part = building(c, b).spaceship_part(); part != -1) {
			int32_t count = p.spaceship_parts()[u32(part)];
			for (int32_t j = 0; j < building_count(c); ++j) {
				if (building(c, j).spaceship_part() != part) continue;
				each_city(c, p, [&](const City& city) {
					if (city.order().type() == order_improvement && city.order().id() == j) ++count;
					for (int32_t i = 0; i < city.queue_count(); ++i)
						if (city.queue()[u32(i)].type() == order_improvement && city.queue()[u32(i)].id() == j) ++count;
					return true;
				});
			}
			if (count == rules(c).spaceship_parts()[u32(part)]) return false;
		}
	}
	if (const int32_t part = building(c, b).spaceship_part(); part != -1) {
		if (!(game.flags() & space_race)) return false;
		if (direct<count_wonders_with_small_flag>(c, p, spaceship_wonder, City{c, 0}) == 0) return false;
		if (p.spaceship_parts()[u32(part)] == rules(c).spaceship_parts()[u32(part)]) return false;
	}
	if ((building(c, b).characteristics() & Building::wonder) && wonder_built(c, b)) return false;
	const Building r = building(c, b);
	const bool flag_2000 = (r.wonder_flags() & wonder_flag_2000) != 0;
	if (flag_2000 && !(game.flags() & flag_2000_allowed)) return false;
	if ((r.characteristics() & Building::small_wonder) && p.small_wonder_cities()[u32(b)] != -1) return false;
	const uint32_t small = r.small_wonder_flags();
	if ((small & needs_flag_1) && !(p.flags() & 0x1)) return false;
	if ((small & needs_flag_100) && !(p.flags() & 0x100)) return false;
	if (p.unknown_188() < r.armies_required()) return false;
	if ((small & needs_cities) && p.city_count() < optimal_cities(c) / 2) return false;
	if (p.mobilized() == 1 && !(r.characteristics() & 0x2) && !(r.flags() & not_built) && !flag_2000 && r.spaceship_part() == -1)
		return false;
	return !auto_has(c, p, b);
}

// The type's base type of none for a person; a king only with
// `allow_kings`; its civilization's and tech; not the rules' unit of a
// battle; an army within the cities per army; and for a unit that needs a
// wonder of flag 0x100, that wonder built, or the small wonder in one of its
// cities. `passed_on` is unread.
bool can_build_unit(rc::Cpu& c, Player p, int32_t type, int32_t, bool allow_kings) {
	if ((the_game(c).human_players() & bit(p.id())) && unit_type(c, type).base_type() != -1) return false;
	if (!allow_kings && direct<biq::unit_type::has_ability>(c, unit_type(c, type), ability_king)) return false;
	if (!(unit_type(c, type).available_to() & bit(p.race()))) return false;
	if (!knows(c, p, unit_type(c, type).required_tech())) return false;
	if (type == rules(c).battle_created_unit()) return false;
	if (direct<biq::unit_type::has_ability>(c, unit_type(c, type), int32_t{UnitType::army}) &&
	    times(int32_t{p.unknown_188()} + 1, rules(c).cities_per_army()) > p.city_count())
		return false;
	if (!direct<biq::unit_type::has_ability>(c, unit_type(c, type), ability_needs_wonder)) return true;
	bool found = false;
	for (int32_t j = 0; j < building_count(c); ++j) {
		const Building r = building(c, j);
		if (!(r.wonder_flags() & wonder_flag_100)) continue;
		if (r.characteristics() & Building::wonder) {
			if (wonder_built(c, j)) return true;
		} else if (r.characteristics() & Building::small_wonder) {
			each_city(c, p, [&](const City& city) {
				if (!direct<cities::has_improvement>(c, city, j, true)) return true;
				found = true;
				return false;
			});
		}
	}
	return found;
}

} // namespace civ3::players

CIV3_ADAPTER(player_food_cost_factor, civ3::players::food_cost_factor);
CIV3_ADAPTER(player_improvement_is_plain, civ3::players::improvement_is_plain);
CIV3_ADAPTER(player_improvement_cost, civ3::players::improvement_cost);
CIV3_ADAPTER(player_unit_cost, civ3::players::unit_cost);
CIV3_ADAPTER(player_may_build_unit_type, civ3::players::may_build_unit_type);
CIV3_ADAPTER(player_can_build_improvement, civ3::players::can_build_improvement);
CIV3_ADAPTER(player_can_build_unit, civ3::players::can_build_unit);

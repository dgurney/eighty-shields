#include "civ3/game/interface.h"
#include "civ3/game/clamp.h"
#include "civ3/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/exe_names.h"
#include "civ3/globals.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/ai.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/state.h"

#include <climits>
#include <optional>

namespace {
namespace source_literals {

CIV3_LITERAL(float_0_3_b, float, 0x1.3333340000000p-2f);
CIV3_LITERAL(float_16, float, 0x1.0000000000000p+4f);
CIV3_LITERAL(float_1_b, float, 0x1.0000000000000p+0f);
CIV3_LITERAL(float_4_b, float, 0x1.0000000000000p+2f);

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::CityOrder;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
namespace biq = civ3::biq;

// The AI strategies (PRTO ai_strategies, a bit each) that the choice counts
// units and wants by.
constexpr int32_t strategies = 20;

bool strategy(civ3::GameState& rules_state, int32_t type, int32_t s) { return (civ3::scenario::unit_type(rules_state, type)->ai_strategies & civ3::bit(s)) != 0; }
int32_t wrap_x(const Map* m, int32_t x) {
	if (!(m->wrap_flags & Map::wraps_x)) return x;
	if (x < 0) return x + m->width;
	return x >= m->width ? x - m->width : x;
}
int32_t wrap_y(const Map* m, int32_t y) {
	if (!(m->wrap_flags & Map::wraps_y)) return y;
	if (y < 0) return y + m->height;
	return y >= m->height ? y - m->height : y;
}

// The choice's state: what it counts of the owner's units, cities and the
// land and sea around the city before it values each improvement and unit
// type it can build. The original keeps it in locals; those whose address
// it passes on stay at its places below the entry esp, and its calls go
// below its frame.
struct Choice {

		City* city;
	const int32_t own;
	Player* owner;

	// neighbor_offset's offsets, and the order of a city that city_get_order
	// gives.
	int32_t dx{};
	int32_t dy{};
	int32_t order_type{};
	int32_t order_id{};
	// What slot 0x68 gives.
	int32_t slot_68_count{};
	uint8_t slot_68_a{};
	uint8_t slot_68_b{};

	int16_t land = 0;                  // the landmass of the city's tile
	int32_t sea = 0;                   // city_largest_adjacent_sea, or -1
	biq::Government* government = nullptr; // the owner's GOVT record
	int32_t grow_needs = 0;            // city_requires_improvement_to_grow
	int32_t contacts = 0, wars = 0, income = 0, spare_support = 0, research_turns = 0;
	int32_t worker_tile = 0;           // slot 0x40 for no unit
	int32_t slot_20 = 0;               // slot 0x20(0, 0): a unit type, or -1
	int32_t raiders = 0;               // players::raiders_in_range
	int32_t land_13 = 0, sea_10 = 0, sea_11 = 0; // players::units_of_strategy_on
	int32_t navy_0 = 0, navy_1 = 0;    // players::rivals_navy
	int32_t state_1a = 0;              // the owner's units in state 0x1a on the landmass
	int32_t defenders_short = 0;       // cities::defenders_short for slot_20
	int32_t defenders_wanted = 0;      // slot 0x5c
	int32_t optimal_twice = 0;         // twice players::optimal_city_count
	bool site = false;                 // a site for a city on the landmass
	bool message_city = false;         // the owner's city for messages on the landmass is this
	bool enemy_near = false;
	bool builds_strategy_8 = false;    // a unit type of strategy 8 it can build
	bool slot_68 = false;
	int32_t armies_1 = 1, armies_2 = 1; // 1 + the owner's units of ac 0x10004000, 0x10008000
	int32_t best_production = 0, best_maintenance = 0, best_pollution = 0;
	int32_t foreign_tiles = 0;         // of its 20, in another's territory
	int32_t land_ring = 0;             // of the 25 to 80 around it, its landmass's land without feature 17
	int32_t water_tiles = 0;           // of its 20
	int32_t rivals_on_land = 0, foreign_on_sea = 0, colonies = 0, airbases = 0, radars = 0;
	int32_t strays_1 = 0, strays_2 = 0, strays_7 = 0; // units of strategies 1, 2, 7 out of cities, and orders
	int32_t capacity_spare = 0, capacity_some = 0;
	int32_t nearest = 9999;            // the distance of the owner's nearest other city
	int32_t water_cities = 0;
	int32_t here[strategies] = {}, on_land[strategies] = {}, on_sea[strategies] = {}, all[strategies] = {};
	int32_t wanted[strategies] = {};
	// The best attack, defence and bombard strength of the unit types it can
	// build, of strategies 0 to 2, of 8, 10, 11 and 17, and of 6, 7 and 9.
	int32_t attack_0 = 1, defence_0 = 1, bombard_0 = 1;
	int32_t attack_1 = 1, defence_1 = 1, bombard_1 = 1;
	int32_t attack_2 = 1, defence_2 = 1, bombard_2 = 1;

	Choice(civ3::GameState& rules_state, City* city)
	    : city(city), own(city->owner), owner(civ3::player(rules_state, city->owner)) {}

	Map* map(civ3::GameState& rules_state) { return &rules_state.scenario.map; }
	Tile* tile(civ3::GameState& rules_state, int32_t x, int32_t y) { return map(rules_state)->tile(rules_state, map(rules_state)->tile_index(x, y)); }
	Tile* tile_at(civ3::GameState& rules_state, int32_t x, int32_t y) { return civ3::map::tile_at(rules_state, x, y); }
	// A tile's virtual method, called below the frame as the rest are: slot
	// 0x68's answers (slot_68_a, slot_68_b) stay in the frame from count to
	// the last unit_value.
	int16_t landmass_of(Tile* t) { return t->get_landmass(); }
	int32_t count_flag(civ3::GameState& rules_state, uint32_t flag) {
		return city->count_improvements_with_flag(rules_state, flag);
	}
	int32_t on_landmass(civ3::GameState& rules_state, int32_t l) const { return civ3::player(rules_state, own)->cities_on_landmass[l]; }
	int32_t city_count() const { return owner->city_count; }
	int32_t tiles_of(civ3::GameState& rules_state, int32_t l) { return map(rules_state)->continents[l].tile_count; }

	void count(civ3::GameState&);
	void want(civ3::GameState&);
	std::optional<int32_t> improvement_value(civ3::GameState&, int32_t b);
	int32_t happiness_value(civ3::GameState&, int32_t value, biq::Building* r, int32_t effective);
	int32_t unit_value(civ3::GameState&, int32_t t);
};

// What it counts before it values anything (in 0x0042c8a0).
void Choice::count(civ3::GameState& rules_state) {
	using namespace civ3;
	land = landmass_of(tile_at(rules_state, city->x, city->y));
	sea = city->largest_adjacent_sea(rules_state);
	government = &rules_state.scenario.governments[owner->government];
	grow_needs = city->requires_improvement_to_grow(rules_state);
	contacts = owner->contact_count(rules_state);
	wars = owner->war_count(rules_state, true);
	income = owner->compute_income(rules_state);
	spare_support = owner->spare_unit_support(rules_state, civ3::player(rules_state, own)->government);
	research_turns = owner->turns_to_research(rules_state, civ3::player(rules_state, own)->research, false);
	{
		const int32_t id = civ3::player(rules_state, own)->id;
		const uint32_t exact = (static_cast<uint32_t>(id) & 0xFFFFFF00u) | (civ3::game::player_is_human(rules_state, id) ? 0u : 1u);
		worker_tile = static_cast<int32_t>(city->best_worker_tile(rules_state, nullptr, exact));
	}
	slot_20 = static_cast<int32_t>(city->best_defender(rules_state, 0, 0));
	raiders = owner->raiders_in_range(rules_state);
	land_13 = owner->units_of_strategy_on(rules_state, 13, int32_t{land});
	sea_10 = owner->units_of_strategy_on(rules_state, 10, sea);
	sea_11 = owner->units_of_strategy_on(rules_state, 11, sea);
	navy_0 = owner->rivals_navy(rules_state, false);
	navy_1 = owner->rivals_navy(rules_state, true);
	state_1a = owner->units_in_state_on(rules_state, 0x1a, int32_t{land});
	defenders_short = city->defenders_short(rules_state, slot_20);
	defenders_wanted = city->defenders_wanted(rules_state);
	optimal_twice = owner->optimal_city_count(rules_state) * 2;
	site = owner->landmass_has_site(rules_state, int32_t{land});
	owner->capital_landmass(rules_state);
	message_city = owner->city_for_message(rules_state, int32_t{land}, nullptr) == city;
	enemy_near = static_cast<uint8_t>(owner->find_enemy_near(rules_state, static_cast<uint32_t>(int32_t{city->x}), static_cast<uint32_t>(int32_t{city->y}), true, true, false, false, false, 0x31, static_cast<int32_t*>(nullptr))) != 0;
	for (int32_t t = 0; t < rules_state.scenario.unit_type_count; ++t)
		if (city->can_build_unit(rules_state, t, true, 0, false) && strategy(rules_state, t, 8)) {
			builds_strategy_8 = true;
			break;
		}
	slot_68_count = 0;
	slot_68_a = 0;
	slot_68_b = 0;
	slot_68 = city->flag_needs(rules_state, &slot_68_count, &slot_68_a, &slot_68_b) != 0;

	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (!u || u->owner != own) continue;
		const uint32_t actions = civ3::scenario::unit_type(rules_state, u->type)->actions[1];
		if (actions & 0x10004000) ++armies_1;
		if (actions & 0x10008000) ++armies_2;
	}
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		biq::Building* r = civ3::scenario::building(rules_state, b);
		if (!(r->flags & 0x2000) || !city->has_improvement(rules_state, b, true) ||
		    city->improvement_obsolete(rules_state, b))
			continue;
		int32_t production = r->production;
		if (city->improvement_obsolete(rules_state, b)) production = 0;
		if (production > best_production ||
		    (production == best_production &&
		     (r->maintenance < best_maintenance || (r->maintenance == best_maintenance && r->pollution < best_pollution)))) {
			best_production = r->production;
			best_maintenance = r->maintenance;
			best_pollution = r->pollution;
		}
	}
	const auto around = [&](int32_t n, auto&& f) {
		map::neighbor_offset(n, &dx, &dy);
		const int32_t x = map(rules_state)->wrap_x(int32_t{city->x} + dx);
		const int32_t y = map(rules_state)->wrap_y(int32_t{city->y} + dy);
		if (map(rules_state)->in_bounds(x, y)) f(x, y);
	};
	for (int32_t n = 1; n < 21; ++n)
		around(n, [&](int32_t x, int32_t y) {
			const uint32_t t = tile(rules_state, x, y)->get_territory();
			if (t != 0 && t != static_cast<uint32_t>(own)) ++foreign_tiles;
		});
	for (int32_t n = 25; n < 81; ++n)
		around(n, [&](int32_t x, int32_t y) {
			if (landmass_of(tile_at(rules_state, x, y)) != land) return;
			if (tile_at(rules_state, x, y)->is_water()) return;
			if (!(tile(rules_state, x, y)->get_features() & (1u << 17))) ++land_ring;
		});
	for (int32_t n = 1; n < 21; ++n)
		around(n, [&](int32_t x, int32_t y) {
			if (tile(rules_state, x, y)->is_water()) ++water_tiles;
		});
	rivals_on_land = owner->rivals_on_landmass(rules_state, int32_t{land});
	foreign_on_sea = owner->foreign_cities_on(rules_state, sea);
	colonies = owner->colonies_on_landmass(rules_state, int32_t{land});
	airbases = owner->airbases_on_landmass(rules_state, int32_t{land});
	radars = owner->radar_towers_on_landmass(rules_state, int32_t{land});

	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (!u || u->owner != own) continue;
		const int32_t where = landmass_of(tile_at(rules_state, u->x, u->y));
		const uint32_t s = civ3::scenario::unit_type(rules_state, u->type)->ai_strategies;
		for (int32_t k = 0; k < strategies; ++k) {
			if (!(s & civ3::bit(k))) continue;
			if (where == land) {
				if (u->x == city->x && u->y == city->y) ++here[k];
				++on_land[k];
			} else if (where == sea) {
				++on_sea[k];
			}
			++all[k];
		}
		const auto out_of_city = [&] { return !tile(rules_state, u->x, u->y)->has_city(); };
		if (where == land) {
			if ((s & civ3::bit(1)) && out_of_city()) ++strays_1;
			if (strategy(rules_state, u->type, 2) && out_of_city()) ++strays_2;
		}
		if (strategy(rules_state, u->type, 7) && out_of_city()) ++strays_7;
		if (where != land || !strategy(rules_state, u->type, 4)) continue;
		// Its capacity, one more with ability 0x12 where its owner has a
		// wonder of small flag 4, as the original computes it each time.
		const auto capacity = [&] {
			const int32_t base = civ3::scenario::unit_type(rules_state, u->type)->capacity;
			if (u->has_ability(rules_state, 0x12) &&
			    civ3::player(rules_state, u->owner)->count_wonders_with_small_flag(rules_state, 4, nullptr) > 0)
				return base + 1;
			return int32_t{civ3::scenario::unit_type(rules_state, u->type)->capacity};
		};
		capacity_spare = capacity_spare + (capacity() - 1 < 0 ? 0 : capacity() - 1);
		capacity_some = capacity_some + (capacity() > 1 ? 1 : capacity());
	}

	IdList* cities = &rules_state.city_list;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* o = find_city(cities, i);
		if (!o || o->owner != city->owner) continue;
		if (o != city &&
		    map(rules_state)->distance(int32_t{city->x}, int32_t{city->y}, int32_t{o->x}, int32_t{o->y}) <= nearest)
			nearest = map(rules_state)->distance(int32_t{city->x}, int32_t{city->y}, int32_t{o->x}, int32_t{o->y});
		const int32_t where = landmass_of(tile_at(rules_state, o->x, o->y));
		o->get_order(&order_type, &order_id);
		const auto unit_order = [&] { return order_type == 2; };
		const auto id = [&] { return order_id; };
		const auto on_sea_of = [&] { return static_cast<uint8_t>(o->on_sea(rules_state, sea)) != 0; };
		if (unit_order())
			for (int32_t k = 0; k < strategies; ++k) {
				if (!strategy(rules_state, id(), k)) continue;
				if (where == land) {
					if (o == city) ++here[k];
					++on_land[k];
				}
				if (on_sea_of()) ++on_sea[k];
				++all[k];
			}
		const auto ordered = [&](int32_t k) { return unit_order() && strategy(rules_state, id(), k) ? 1 : 0; };
		// What the city lacks of a strategy's units: the order counts, its
		// slot's want does not, and those at the city do.
		const auto lacking = [&](int32_t k, auto wanted) {
			const int32_t v = ordered(k) - (static_cast<int32_t>((o->*wanted)(rules_state)));
			return v + map::count_units_at(rules_state, int32_t{o->x}, int32_t{o->y}, 2u, k, -1, -1);
		};
		if (where == land) {
			strays_1 = strays_1 + (lacking(1, &City::defenders_wanted) < 0 ? 0 : lacking(1, &City::defenders_wanted));
			strays_2 = strays_2 + (lacking(2, &City::is_metropolis) < 0 ? 0 : lacking(2, &City::is_metropolis));
		}
		strays_7 = strays_7 + (lacking(7, &City::is_city_or_larger) < 0 ? 0 : lacking(7, &City::is_city_or_larger));
		if (!on_sea_of()) continue;
		const auto at = [&](int32_t k) { return map::count_units_at(rules_state, int32_t{o->x}, int32_t{o->y}, 2u, k, -1, -1); };
		on_sea[8] = on_sea[8] + at(8);
		on_sea[10] = on_sea[10] + at(10);
		on_sea[11] = on_sea[11] + at(11);
		on_sea[17] = on_sea[17] + at(17);
		if (where != land) continue;
		if (o->can_trade_via_water(rules_state) ||
		    (order_type == 1 && (civ3::scenario::building(rules_state, id())->flags & 0x100000)))
			++water_cities;
	}

	for (int32_t t = 0; t < rules_state.scenario.unit_type_count; ++t) {
		if (!city->can_build_unit(rules_state, t, true, 1, false)) continue;
		biq::UnitType* r = civ3::scenario::unit_type(rules_state, t);
		const uint32_t s = r->ai_strategies;
		const auto most = [&](int32_t& attack, int32_t& defence, int32_t& bombard) {
			attack = r->attack > attack ? r->attack : attack;
			defence = r->defence > defence ? r->defence : defence;
			bombard = r->bombard_strength > bombard ? r->bombard_strength : bombard;
		};
		if (s & (civ3::bit(0) | civ3::bit(1) | civ3::bit(2))) most(attack_0, defence_0, bombard_0);
		else if (s & (civ3::bit(8) | civ3::bit(10) | civ3::bit(11) | civ3::bit(17))) most(attack_1, defence_1, bombard_1);
		else if (s & (civ3::bit(6) | civ3::bit(7) | civ3::bit(9))) most(attack_2, defence_2, bombard_2);
	}
}

// How many units of each strategy it wants (0x0042f95b to 0x00430e95):
// against those at the city, on its landmass, on its sea or anywhere, by
// what it counted. Where the original takes the larger of two values it
// computes the one it keeps again, calls included.
void Choice::want(civ3::GameState& rules_state) {
	using namespace civ3;
	const auto flags = [&] { return owner->unknown_1600[int32_t{land}]; };
	const int32_t here_10 = here[10] > 0 ? 1 : 0;
	const int32_t enemy = enemy_near ? 1 : 0;
	{
		const uint32_t f = flags();
		const int32_t by_2 = (f & 2) ? on_landmass(rules_state, land) : 0;
		const int32_t by_1 = (f & 1) ? on_landmass(rules_state, land) : 0;
		const int32_t none = slot_20 == -1 ? on_landmass(rules_state, land) + on_land[13] + 1 : 0;
		const int32_t cities = on_landmass(rules_state, land);
		int32_t v = count_flag(rules_state, 2) > 0 ? 1 : 0;
		v = v + cities / ((rivals_on_land <= 0 ? 1 : 0) + 1);
		v = v + (message_city ? 1 : 0);
		v = v - on_land[0];
		wanted[0] = v + none + by_1 + by_2 + capacity_spare + enemy + here_10;
	}
	const int32_t short_2 = defenders_short < 2 ? defenders_short : 2;
	const int32_t airbases_twice = airbases * 2;
	const auto defence_want = [&] {
		const uint32_t f = flags();
		const int32_t half_2 = (f & 2) ? on_landmass(rules_state, land) / 2 : 0;
		const int32_t half_1 = (f & 1) ? on_landmass(rules_state, land) / 2 : 0;
		const int32_t frontier = state_1a == 0 && owner->unknown_1604[int32_t{land}] == 0 &&
		                                 map(rules_state)->continents[int32_t{land}].tile_count >= 0x4b &&
		                                 civ3::player(rules_state, own)->city_count > 1
		                             ? 1
		                             : 0;
		const uint32_t g = rules_state.game.flags;
		int32_t v = count_flag(rules_state, 2) > 0 ? 1 : 0;
		// The original tests (flags & 0x4000) | 0x20000, which is never 0.
		v = v + on_land[18];
		if (g & 0x1800) v = v + on_land[19];
		v = v - strays_1 + on_land[4];
		v = v + frontier + half_1 + half_2 + on_land[13];
		v = v + capacity_some + strays_2 + radars + colonies;
		return v + airbases_twice + land_13 + enemy + here_10;
	};
	{
		const int32_t b = defence_want();
		const int32_t a = short_2 - here[1] + defenders_wanted;
		wanted[1] = a > b ? short_2 - here[1] + defenders_wanted : defence_want();
	}
	const int32_t sea_10_count = on_sea[10];
	if (here[1] > 1) {
		const auto third_2 = [&] { return (owner->unknown_1600[int32_t{land}] & 2) ? on_landmass(rules_state, land) / 3 : 0; };
		const auto third_rivals = [&] { return rivals_on_land > 0 ? on_landmass(rules_state, land) / 3 : 0; };
		{
			const int32_t rivals = third_rivals(), mine = third_2();
			const int32_t a = (static_cast<int32_t>(city->is_metropolis(rules_state))) - here[2];
			if (a > mine - strays_2 + rivals) {
				wanted[2] = (static_cast<int32_t>(city->is_metropolis(rules_state))) - here[2];
			} else {
				const int32_t r = third_rivals();
				wanted[2] = third_2() - strays_2 + r;
			}
		}
		const int32_t owner_id = civ3::player(rules_state, own)->id;
		if (!civ3::game::player_is_human(rules_state, owner_id) && state_1a == 0) {
			Player* p = civ3::player(rules_state, city->owner);
			if (p->unknown_1604[int32_t{land}] == 0 && tiles_of(rules_state, land) >= 0x4b)
				wanted[3] = (civ3::player(rules_state, city->owner)->cities_on_landmass[int32_t{land}] > 2 ? 1 : 0) - on_land[3];
		}
		const auto mine = [&] { return civ3::player(rules_state, city->owner)->cities_on_landmass[int32_t{land}]; };
		if (rivals_on_land > 0 && mine() < on_land[0] && mine() < on_land[1]) wanted[4] = 2;
		if (city->size_level(rules_state) == 2) {
			const int32_t capital = city->id == civ3::player(rules_state, int32_t{city->owner})->capital ? 1 : 0;
			const int32_t level = city->size_level(rules_state);
			wanted[5] = capital + (level > 1 ? 1 : 0) + (foreign_on_sea > 0 ? 1 : 0) - here[5];
		}
		{
			const int32_t half = civ3::player(rules_state, city->owner)->city_count / 2;
			wanted[6] = half + (count_flag(rules_state, 0x40000) > 0 ? 1 : 0) - all[6];
		}
		{
			const int32_t b = (count_flag(rules_state, 0x40000) > 0 ? 1 : 0) - strays_7 + raiders;
			if ((static_cast<int32_t>(city->is_city_or_larger(rules_state))) - here[7] > b)
				wanted[7] = (static_cast<int32_t>(city->is_city_or_larger(rules_state))) - here[7];
			else
				wanted[7] = (count_flag(rules_state, 0x40000) > 0 ? 1 : 0) - strays_7 + raiders;
		}
		if (sea != -1 && foreign_on_sea > 0 && count_flag(rules_state, 0x20000) > 0) {
			const int32_t k = (tiles_of(rules_state, sea) < 0x4b ? 8 : 1) * (wars != 0 ? 1 : 2);
			int32_t v = civ3::player(rules_state, city->owner)->city_count / k;
			if (builds_strategy_8) v = v + on_sea[11] + on_sea[10] + sea_11 + sea_10;
			wanted[8] = v - on_sea[8] + 1;
		}
		{
			const int32_t sixteenth = civ3::player(rules_state, city->owner)->city_count / 16;
			wanted[9] = sixteenth + (count_flag(rules_state, 0x40000) > 0 ? 1 : 0) - all[9];
		}
	}
	{
		const int32_t needed = wars != 0 || sea_10_count != 0 || land_ring >= 14 ? 1 : 0;
		if (here[1] > needed && sea != -1 && tiles_of(rules_state, sea) >= 0x4b) {
			if (sea == map(rules_state)->largest_sea) {
				const int32_t harbours = count_flag(rules_state, 0x20000) > 0 ? civ3::player(rules_state, city->owner)->city_count / 4 + 1 : 1;
				const int32_t more = civ3::player(rules_state, city->owner)->city_count < optimal_twice &&
				                             (civ3::player(rules_state, city->owner)->flags & 4)
				                         ? 2
				                         : 0;
				const int32_t base = sea_10_count == 0 ? civ3::player(rules_state, city->owner)->city_count : 0;
				wanted[10] = base - sea_10_count + more + harbours;
			} else {
				wanted[10] = (count_flag(rules_state, 0x20000) > 0 ? 1 : 0) - sea_10_count;
			}
		}
	}
	if (slot_68 && !slot_68_a && slot_68_b) {
		wanted[10] = wanted[10] + 4;
		if (wanted[10] <= 4) wanted[10] = 4;
	}
	if (here[1] > 1 && sea != -1 && tiles_of(rules_state, sea) >= 0x4b && foreign_on_sea > 0 && count_flag(rules_state, 0x20000) > 0 &&
	    all[7] + all[6] > all[11] * 4) {
		const int32_t n = civ3::player(rules_state, city->owner)->city_count;
		const int32_t v = n / (sea != map(rules_state)->largest_sea ? 16 : 8);
		wanted[11] = v + (sea == map(rules_state)->largest_sea ? 1 : 0) - on_sea[11];
	}
	if ((wars != 0 ? 0 : here[0]) + here[1] > 0 && worker_tile != 0 && here[12] == 0 &&
	    (civ3::player(rules_state, city->owner)->city_count > 1 || all[12] == 0)) {
		const int32_t ships = civ3::player(rules_state, city->owner)->units_in_production[12];
		if (ships <= civ3::player(rules_state, city->owner)->city_count / 8 && !enemy_near) {
			map::neighbor_offset(worker_tile, &dx, &dy);
			const int32_t far = !static_cast<uint8_t>(city->reaches_capital(rules_state)) &&
			                            civ3::player(rules_state, city->owner)->cities_on_landmass[int32_t{land}] > 1
			                        ? 1
			                        : 0;
			Map* m = map(rules_state);
			const int32_t y = wrap_y(m, int32_t{city->y} + dy);
			const int32_t x = wrap_x(m, int32_t{city->x} + dx);
			const int32_t in_area = tile_at(rules_state, x, y)->city_area != -1 ? 1 : 0;
			const int32_t many = (civ3::player(rules_state, city->owner)->cities_on_landmass[int32_t{land}] * 5) / 4;
			wanted[12] = in_area + many + (on_land[12] == 0 ? 2 : 0) - on_land[12] + far;
		}
	}
	if (here[1] + (wars == 0 && site ? here[0] : 0) > 0 &&
	    civ3::player(rules_state, city->owner)->city_count + all[13] < optimal_twice && (civ3::player(rules_state, city->owner)->flags & 4)) {
		const auto mine = [&] { return civ3::player(rules_state, city->owner)->cities_on_landmass[int32_t{land}]; };
		const int32_t settlers = on_land[13];
		do {
			if (settlers >= mine() + 1) break;
			if (on_land[1] + on_land[0] < mine() + settlers - (wars == 0 ? 1 : 0)) break;
			int32_t most = wars != 0 ? 1 : 3;
			if (most <= civ3::player(rules_state, city->owner)->city_count / 2) most = civ3::player(rules_state, city->owner)->city_count / 2;
			if (civ3::player(rules_state, city->owner)->units_in_production[13] >= most) break;
			if (here[13] > (wars == 0 && site ? 1 : 0)) break;
			if (wars != 0 && land_13 > 1) break;
			if (enemy_near && (here[1] < defenders_wanted || on_land[0] < mine())) break;
			if (map(rules_state)->continents[int32_t{land}].tile_count <= 10) break;
			const int32_t base = site ? (wars != 0 ? 3 : 6) : 1;
			wanted[13] = (land_ring >= 28 ? 1 : 0) + (land_ring >= 7 ? 1 : 0) - settlers + base + here_10;
		} while (false);
	}
	if (here[1] > 1) {
		wanted[14] = 1;
		const int32_t sea_15 = on_sea[15];
		if (sea != -1 && tiles_of(rules_state, sea) >= 0x4b && foreign_on_sea > 0 && here[15] == 0) {
			int32_t v;
			if (sea == map(rules_state)->largest_sea) {
				const int32_t n = civ3::player(rules_state, city->owner)->city_count;
				const int32_t at_least = navy_0 > n / 8 + 1 ? navy_0 : n / 8 + 1;
				v = n < at_least ? n : at_least;
			} else {
				v = navy_0 > 1 ? 1 : 0;
			}
			wanted[15] = v - sea_15;
		}
		if (all[16] * 2 >= civ3::player(rules_state, city->owner)->city_count * here[16]) {
			const int32_t n = civ3::player(rules_state, city->owner)->city_count;
			const int32_t at_least = navy_1 > n / 8 + 1 ? navy_1 : n / 8 + 1;
			wanted[16] = (n < at_least ? n : at_least) - all[16];
		}
		if (count_flag(rules_state, 0x20000) > 0) wanted[17] = on_sea[15] - on_sea[17];
		wanted[18] = wanted[19] = 1;
	}
	if (!builds_strategy_8) {
		const auto low = [](int32_t v) { return v > 0 ? 0 : v; };
		const int32_t add = wanted[8] / 4 + low(wanted[17]) + low(wanted[11]) + low(wanted[10]);
		wanted[10] = wanted[10] + add;
		wanted[11] = wanted[11] + add;
		wanted[17] = wanted[17] + add;
	}
	const int32_t most = wanted[0] > wanted[1] ? wanted[0] : wanted[1];
	if (most > 1) {
		// Of all but strategies 10, 12 and 13.
		for (int32_t k = 2; k < strategies; ++k)
			if (k != 10 && k != 12 && k != 13 && wanted[k] >= most) wanted[k] = most;
	} else if (most < 1) {
		if ((rules_state.game.random.draw(2) & 0xFFFF) == 0) wanted[0] = 1;
		else wanted[1] = 1;
	}
}

// The flavour bits of a trait: an improvement whose
// characteristics have them is worth more to a civilization of the trait.
uint32_t trait_flavours(int32_t trait) {
	constexpr uint32_t flavours[8] = {2, 0x40, 0x80, 0x20, 0x100, 0x200, 0x400, 0x800};
	return static_cast<uint32_t>(trait) < 8 ? flavours[trait] : 0;
}

// What the improvement's happiness and unhappiness are worth, with a draw of
// 2 to 18 added where they are worth anything (0x00431dc4 to 0x00432229).
int32_t Choice::happiness_value(civ3::GameState& rules_state, int32_t value, biq::Building* r, int32_t effective) {
	using namespace civ3;
	const auto doubled = [&] { return owner->has_wonder_doubling_happiness_of(rules_state, effective) ? 2 : 1; };
	const auto reach = [&](biq::Building* b) {
		return (b->characteristics & 0x10) == 0x10 ? owner->cities_on_landmass[int32_t{land}] : owner->city_count;
	};
	const int32_t entertainer = city->best_specialist(rules_state, 0);
	if (city->specialists_of(rules_state, entertainer) > 0)
		value = value + doubled() * r->happy * 8;
	{
		const int32_t d = doubled();
		value = value + d * reach(r) * r->happy_all_cities * 8;
	}
	const int32_t doubles = r->doubles_happiness_of;
	if (doubles != -1) {
		biq::Building* o = civ3::scenario::building(rules_state, doubles);
		value = value + owner->building_counts[doubles] * o->happy * 8;
		value = value + owner->building_counts[doubles] * owner->city_count * o->happy_all_cities * 8;
	}
	value = value - doubled() * r->unhappy * 8;
	{
		const int32_t d = doubled();
		value = value - d * reach(r) * r->unhappy_all_cities * 8;
	}
	if (doubles != -1) {
		biq::Building* o = civ3::scenario::building(rules_state, doubles);
		value = value - owner->building_counts[doubles] * o->unhappy * 8;
		value = value - owner->building_counts[doubles] * owner->city_count * o->unhappy_all_cities * 8;
	}
	if (value <= 0) return 0;
	const int32_t first = rules_state.game.random.draw(9) & 0xFFFF;
	const int32_t second = rules_state.game.random.draw(9) & 0xFFFF;
	return second + value + first + 1;
}

// The worth of an improvement it can build (0x00430ebf to 0x00432a87): by
// the effects of its flags, wonder and small wonder flags and fields (those
// of the improvement it gains in every city or on the continent, where it
// does), what it lacks to build it, the governor's wishes and the unit it
// makes; INT32_MIN for one the governor forbids, none for one it skips
// before valuing it.
std::optional<int32_t> Choice::improvement_value(civ3::GameState& rules_state, int32_t b) {
	using namespace civ3;
	biq::Building* r = civ3::scenario::building(rules_state, b);
	const auto governed = [&](uint32_t m) { return (city->governor & m) == m; };
	const uint32_t ch = r->characteristics;
	const bool wonder = (ch & 4) == 4, small_wonder = (ch & 8) == 8;
	if (governed(0x20) && wonder) return std::nullopt;
	if (governed(0x40) && small_wonder) return std::nullopt;
	if (wonder) {
		const int32_t needs = r->required_government;
		if (needs != -1 && needs != owner->government) return std::nullopt;
		if (r->obsolete_by != -1 && owner->has_tech(rules_state, r->obsolete_by)) return std::nullopt;
	}
	if (wonder && owner->can_research(rules_state, r->obsolete_by)) return std::nullopt;
	const int32_t effective = r->gain_in_every_city != -1 ? r->gain_in_every_city
	                          : r->gain_on_continent != -1 ? r->gain_on_continent
	                                                        : b;
	biq::Building* e = civ3::scenario::building(rules_state, effective);
	const uint32_t f = e->flags;
	if (f & 1) return std::nullopt;
	const int32_t size = city->population.size;
	const int32_t commerce = city->tile_yields[2] - city->yields[City::corruption];
	const auto researching = [&] {
		return owner->research != rules_state.scenario.tech_count &&
		       owner->science_rate < owner->tax_rate &&
		       rules_state.scenario.rules.min_research_turns < owner->turns_to_research(rules_state, owner->research, false);
	};
	int32_t v = 0;
	if (f & 2) {
		v = rivals_on_land > 0 ? size + 8 : 1;
		const int32_t war = wars > 0 ? size + 8 : 1;
		v = v + (size + 8) * defenders_short + war;
		switch (city->size_level(rules_state)) {
		case 0: v = v + size * 2; break;
		case 1: v = v + size * 3; break;
		case 2: v = v + size * 4; break;
		}
	}
	if ((f & 4) && owner->science_rate > 0 && owner->research != rules_state.scenario.tech_count) {
		if (research_turns > rules_state.scenario.rules.min_research_turns) v = v + commerce * 2;
		else v = v + commerce / 2;
	}
	if (f & 8) v = v + (owner->luxury_rate * commerce + 5) / 10;
	if ((f & 0x10) && owner->tax_rate > 0) v = v + (researching() ? commerce * 4 : commerce);
	if (f & 0x20) {
		const int32_t p = city->pollution_from_population(rules_state);
		if (p > 1) v = v + p;
	}
	if (f & 0x40) {
		const int32_t p = city->pollution_from_buildings(rules_state);
		if (p > 1) v = v + p;
	}
	if (f & 0x80) v = v + size / 4;
	if (f & 0x100) v = v + (city->yields[City::corruption] + city->yields[City::shield_waste]) * 2;
	if ((f & 0x200) && grow_needs == -1 && city->yields[City::food_surplus] > 0)
		v = v + (city->yields[City::food_surplus] == 1 ? 0x10 : 4);
	if (f & 0x400) {
		const int32_t with = city->luxury_faces(rules_state, true);
		v = v + (with - city->luxury_faces(rules_state, false)) * 4;
	}
	if ((f & 0x800) && grow_needs != -1) v = v + 0x80;
	if ((f & 0x1000) && grow_needs != -1) v = v + 0x80;
	if (f & 0x10000) v = v - (size / 2);
	if ((f & 0x20000) && foreign_on_sea > 0) v = v + 2;
	if (f & 0x40000) v = v + 2;
	if (f & 0x80000) {
		if (income < 0 && researching() &&
		    owner->improvements_ordered[effective] + 1 < owner->city_count / 4)
			v = v + 0x20;
		else
			v = v + 1;
	}
	const auto connected = [&] {
		return static_cast<uint8_t>(city->reaches_capital(rules_state)) &&
		       city->id != civ3::player(rules_state, int32_t{city->owner})->capital;
	};
	if (f & 0x100000) v = v + (connected() && water_cities != 0 ? 8 : 0x20);
	if (f & 0x200000) v = v + (connected() ? 8 : 0x20);
	if ((f & 0x400000) && government->war_weariness != 0) v = v + size / 4 * 4;
	if (f & 0x800000) v = v + water_tiles;
	if ((f & 0x1000000) && grow_needs == -1) v = v + water_tiles * 2;
	if (f & 0x2000000) v = v + water_tiles;

	const uint32_t w = e->wonder_flags;
	const int32_t navies = all[11] + all[17] + all[8] + all[10];
	if (w & 1) {
		v = v + navies + 0x10;
		const int32_t mine = owner->cities_on_landmass[int32_t{land}];
		if (owner->city_count == mine && tiles_of(rules_state, land) < mine * 21) v = v + 0x20;
	}
	if ((w & 2) && contacts >= 2) v = v + (researching() ? contacts * 32 : contacts * 16);
	if (w & 4) v = v + 1;
	if (w & (8 | 0x4000)) v = v + navies;
	if (w & 0x10) v = v + (owner->science_rate * commerce + 5) / 10;
	if (w & 0x20) v = v + size;
	if (w & 0x40) v = v + owner->military_unit_count / 2;
	if (w & 0x80) v = v + owner->improvements_maintenance(rules_state, owner->government) / 2;
	if (w & 0x100) v = v + 1;
	if (w & 0x200) v = v + 4;
	if (w & 0x400) v = v + 2;
	if ((w & 0x800) && government->war_weariness != 0) v = v + owner->city_count + 8;
	if ((w & 0x1000) && static_cast<uint8_t>(city->is_walled_town(rules_state))) v = v + 1;
	const bool safe = wars == 0 && here[1] > 1;
	if (w & 0x2000) v = v + (safe ? 0x100 : 0x80);

	const uint32_t sw = e->small_wonder_flags;
	if (sw & 1) v = v + owner->military_unit_count / 8;
	if ((sw & 2) && tiles_of(rules_state, land) >= 0x4b)
		v = v + civ3::checked_div(owner->city_count, rules_state.scenario.rules.cities_per_army, "City::choose_production") * 8;
	if (sw & 4) {
		if (owner->count_wonders_with_small_flag(rules_state, 2, nullptr) > 0) v = v + 4;
		v = v + owner->units_by_strategy[4] * 4;
	}
	if (sw & 8) {
		const int32_t gold = (owner->gold_key + owner->gold_rest) / 20;
		v = v + 0x32 + (gold > 0x32 ? 0x32 : gold);
	}
	if (sw & 0x10) v = v + (safe ? 0x80 : 0x40);
	if ((sw & 0x20) && nearest < 8) {
		City* capital(static_cast<City*>(id_list::object(&rules_state.city_list, owner->capital)));
		if (capital) {
			Map* m = map(rules_state);
			const int32_t d = m->distance(int32_t{city->x}, int32_t{city->y}, int32_t{capital->x}, int32_t{capital->y});
			const int32_t over = d - ((m->height + m->width) / 4) / 10;
			if (over > 0) v = v + over * 8 + 0x20;
			else if (owner->city_count < optimal_twice) v = v + over * 4;
			else v = v + 0x20;
		}
	}
	if (sw & 0x40) v = v + (owner->city_count / 4 + navy_1 + navy_0 + 1) * 16;
	if (sw & 0x80) v = v + 2;
	if (sw & 0x100) v = v + owner->military_unit_count / 2;

	if (e->spaceship_part != -1) v = v + (safe ? 0x80 : 0x40);
	const bool capital_city = city->id == civ3::player(rules_state, int32_t{city->owner})->capital;
	if (e->bombard_defence > 0 && here[1] > 1) v = v + (capital_city ? 4 : 2);
	if (e->defence_bonus > 0 && e->bombard_defence <= 0 && here[1] > 1) v = v + (capital_city ? 0x20 : 0x10);
	if (e->naval_bombard_defence > 0) v = v + 1;
	if (e->naval_power > 0 && e->naval_bombard_defence <= 0) v = v + 4;
	if (e->air_power > 0) v = v + (raiders > 0x10 ? 0x10 : raiders) + 8;
	{
		const int32_t rivalry = rivals_on_land != 0 && wars != 0 ? 1 : 2;
		int32_t k = (owner->unknown_1600[int32_t{land}] & 3) ? 1 : 2;
		k = k * ((city->status & 8) == 8 ? 2 : 1);
		k = k * e->culture * (here[1] > 1 ? 2 : 1) * rivalry;
		v = v + k * 4;
	}
	if (e->culture > 0) v = v + foreign_tiles;
	v = v + (city->tile_yields[1] - city->yields[City::shield_waste]) * e->production * 2;
	v = happiness_value(rules_state, v, e, effective);
	if (civ3::game::player_is_human(rules_state, owner->id))
		v = v + civ3::checked_div(owner->improvement_weights[effective], owner->city_count * 2, "City::choose_production");

	if (r->gain_in_every_city != -1) {
		const int32_t half = owner->city_count / 2;
		v = (half < 1 ? 1 : half) * v;
	} else if (r->gain_on_continent != -1) {
		const int32_t half = owner->cities_on_landmass[int32_t{land}] / 2;
		v = (half < 1 ? 1 : half) * v;
	}
	const bool improvement = !wonder && !small_wonder;
	if (improvement && r->culture > 0 && city->culture_income == 0 && here[slot_20 != -1 ? 1 : 0] > 0)
		v = v + (rivals_on_land != 0 && wars != 0 ? 8 : 0x40);
	bool costed = true;
	if (!improvement && city->id == civ3::player(rules_state, int32_t{city->owner})->capital &&
	    owner->city_count >= 3 && here[1] >= 2 && !(owner->unknown_1600[int32_t{land}] & 3)) {
		costed = false;
		if (wars == 0 && here[1] > 1) v = v * 2;
	}
	if (costed) {
		const auto left = [&] {
			const int32_t l = owner->improvement_cost(rules_state, b, false) - city->shields;
			return l < 0 ? 0 : owner->improvement_cost(rules_state, b, false) - city->shields;
		};
		const auto net = [&] { return city->yields[City::shields_net] < 1 ? 1 : city->yields[City::shields_net]; };
		const int32_t turns = left() / (net() * 2);
		if (v - turns < 0) v = 0;
		else v = v + left() / -(net() * 2);
	}
	if (!(owner->unknown_1600[int32_t{land}] & 3)) {
		if (r->gain_in_every_city == effective || r->gain_on_continent == effective) {
			if (f & 2) v = v + v;
			if (f & 0x200) v = v + v;
			v = ((e->production + 2) * v) / 2;
		}
		if (wonder) {
			if (r->obsolete_by == -1) v = (v * 3) / 2;
			if (owner->golden_age_end == -1 && owner->city_count > 2 && here[1] > 1) {
				for (int32_t t = 0; t < 8; ++t) {
					biq::Civilization* civ = &rules_state.scenario.civilizations[owner->race];
					if (!static_cast<uint8_t>(civ->has_trait(t))) continue;
					const uint32_t m = trait_flavours(t);
					if ((r->characteristics & m) == m) v = (v * 3) / 2;
				}
			}
		}
	}
	if ((r->flags & 0x2000) && r->pollution == 0) v = (v * 3) / 2;
	if (defenders_short > 0 && (r->flags & 2) && here[1] >= defenders_wanted) v = v + v;
	if (!(city->build_never & 2)) {
		if (here[1] == 0) v = 0;
		else if (here[1] == 1) v /= 2;
	}
	if (!improvement) {
		if (defenders_short == defenders_wanted) v = 0;
		if (city->population.size == 1 && city->yields[City::food_surplus] < 2) v = 0;
		if (city->yields[City::shields_net] < 2) v = 0;
	}
	if (owner->city_count == 1 && all[13] == 0 && !(r->flags & 0x80000) &&
	    (!(r->flags & 0x200) || city->culture_level == 1 || city->yields[City::food_surplus] > 1))
		v = 0;
	if ((r->flags & 0x2000) &&
	    !city->improvement_beats(rules_state, b, best_production, best_maintenance, best_pollution))
		v = 0;
	civ3::Game* game = &rules_state.game;
	if (city->build_often != 0 && (game->building_kinds_often[b] & city->build_often) != 0)
		v = owner->city_count > 2 ? v + v : (v * 5) / 4;
	if (city->build_never != 0) {
		const uint32_t m = static_cast<uint32_t>(game->building_kinds[b]);
		if ((city->build_never & m) == m) v = INT32_MIN;
	}
	if (r->flags & 0x40000000) {
		const int32_t unit = r->unit_produced;
		if (unit != -1) {
			const int32_t every = r->unit_frequency > 1 ? r->unit_frequency : 1;
			const int32_t worth = city->unit_value(rules_state, unit);
			bool has = true;
			for (int32_t k = 0; k < 2 && has; ++k) {
				const int32_t res = r->required_resources[k];
				if (res != -1 && !city->has_resource(rules_state, res)) has = false;
			}
			v = v + civ3::checked_div(has ? worth * 8 : worth, every, "City::choose_production");
		}
	}
	return v;
}

// The weights of a unit type's army actions (PRTO actions[1]) by strategy:
// its bombard strength with 0x10020000, its attack with 0x10010000 (over
// 2) and 0x10040000 (over 3), and the larger of its attack and movement
// with 0x10004000 and 0x10008000.
constexpr int32_t bombard_weights[strategies] = {4, 2, 8, 0, 4, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1};
constexpr int32_t attack_weights[strategies] = {3, 4, 1, 2, 4, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1};
constexpr int32_t attack_divisor = 2;
constexpr int32_t strike_weights[strategies] = {3, 3, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 1, 1, 1, 1, 1};
constexpr int32_t strike_divisor = 3;
constexpr int32_t army_weights[strategies] = {8, 8, 8, 8, 8, 1, 1, 1, 1, 1, 1, 1, 4, 8, 2, 1, 1, 1, 1, 1};
constexpr int32_t leader_weights[strategies] = {4, 3, 2, 4, 4, 1, 1, 1, 1, 1, 1, 1, 4, 4, 2, 1, 1, 1, 1, 1};

// The worth of a unit type it can build (0x00432ac0 to 0x00435730): for
// each strategy of the type of which it wants units, the type's strengths
// against the best it can build of its kind, its moves, abilities and
// actions, times the want; then two draws of 0 to 8, what it lacks to
// build it, the defender it lacks, the settlers and armies it has, the
// population it costs, the money, the governor's wishes and slot 0x68's
// ask; INT32_MIN for one the governor forbids.
int32_t Choice::unit_value(civ3::GameState& rules_state, int32_t t) {
	using namespace civ3;
	biq::UnitType* r = civ3::scenario::unit_type(rules_state, t);
	const auto has = [&](int32_t a) { return r->has_ability(a); };
	const auto action = [&](uint32_t a) { return r->has_action(a); };
	const auto yes = [](bool b) { return b ? 1 : 0; };
	const auto strat = [&](int32_t k) { return (r->ai_strategies & civ3::bit(k)) != 0; };
	const auto acts = [&](uint32_t m) { return (r->actions[1] & m) != 0; };
	// Its moves over the road's rate, which an ability 4 type's are not.
	const auto moves = [&] {
		const int32_t per = has(4) ? 1 : rules_state.scenario.rules.road_movement_rate;
		return civ3::checked_div(r->UnitType::max_move_points(rules_state, own), per, "City::choose_production");
	};
	const auto road_moves = [&] {
		const int32_t points = r->UnitType::max_move_points(rules_state, own);
		return civ3::checked_div(points, rules_state.scenario.rules.road_movement_rate, "City::choose_production");
	};
	const auto per = [&](int32_t num, int32_t of, int32_t best) {
		return civ3::checked_div(num * of, best, "City::choose_production");
	};
	const auto biggest = [&] { return r->attack > r->movement ? r->attack : r->movement; };
	const auto army = [&](int32_t k, int32_t w) {
		int32_t v = 0;
		if (acts(0x10020000)) v = v + r->bombard_strength * w * bombard_weights[k];
		if (acts(0x10010000)) v = v + (r->attack * attack_weights[k]) / attack_divisor * w;
		if (acts(0x10040000)) v = v + (r->attack * strike_weights[k]) / strike_divisor * w;
		if (acts(0x10004000)) v = v + biggest() * w * army_weights[k];
		if (acts(0x10008000)) v = v + biggest() * w * leader_weights[k];
		return v;
	};
	const auto artillery = [&] { return has(0x1b) || has(0x1c) ? 1 : 0; };
	const auto special = [&] { return here[10] > 0 && has(6) ? 1 : 0; };
	int32_t v = 0;
	const auto add = [&](int32_t term, int32_t w) { v = v + term * w; };

	if ((strat(0) || acts(0x10004000)) && wanted[0] > 0) {
		const int32_t w = wanted[0];
		add(per(r->defence, 3, defence_0) + per(r->attack, 7, attack_0), w);
		add(moves(), w);
		add(r->operational_range / 3 + 1, w);
		add(yes(r->zone_of_control != 0), w);
		add(yes(has(5)), w);
		const int32_t sp = special();
		add((has(7) ? 9 : 0) + sp + 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 3 : 0, w);
		const int32_t road = count_flag(rules_state, 0x40000) > 0 && (action(0x10000004) || action(0x10000020)) ? 1 : 0;
		add(r->hit_point_bonus + road + 1, w);
		v = v + army(0, w);
	}
	if ((strat(1) || acts(0x10004000)) && wanted[1] > 0) {
		const int32_t w = wanted[1];
		add(per(r->defence, 7, defence_0) + per(r->attack, 3, attack_0), w);
		add(moves() + 2, w);
		add(yes(r->zone_of_control != 0), w);
		add(yes(has(5)), w);
		const int32_t sp = special();
		add((has(7) ? 9 : 0) + sp + 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 3 : 0, w);
		const int32_t road = count_flag(rules_state, 0x40000) > 0 && action(0x10000004) ? 1 : 0;
		add(r->hit_point_bonus + road + 1, w);
		v = v + army(1, w);
	}
	if (strat(2) && wanted[2] > 0) {
		const int32_t w = wanted[2];
		add(per(r->bombard_strength, 7, bombard_0) + per(r->defence, 3, defence_0), w);
		add(moves(), w);
		add(r->bombard_range, w);
		add(r->rate_of_fire, w);
		add(yes(r->zone_of_control != 0), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
		const int32_t a = artillery();
		add(r->hit_point_bonus + a, w);
		v = v + army(2, w);
	}
	if (strat(3) && wanted[3] > 0) {
		const int32_t w = wanted[3];
		add(per(r->defence, 7, defence_0) + per(r->attack, 3, attack_0), w);
		add(moves() + 2, w);
		add(yes(r->zone_of_control != 0), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 13 : 4, w);
		add(has(0x16) ? 5 : 2, w);
		add(r->hit_point_bonus, w);
		v = v + army(3, w);
	}
	if (strat(4) && wanted[4] > 0) {
		const int32_t w = wanted[4];
		add(10, w);
		add(moves() + 3, w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
		v = v + army(4, w);
	}
	if (strat(5) && wanted[5] > 0) {
		const int32_t w = wanted[5];
		add(per(r->bombard_strength, 8, bombard_0) + per(r->defence, 2, defence_0), w);
		add(moves(), w);
		add(r->bombard_range, w);
		add(r->rate_of_fire + 1, w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
		add(r->hit_point_bonus, w);
	}
	if (strat(6) && wanted[6] > 0) {
		const int32_t w = wanted[6];
		add(per(r->bombard_strength, 7, bombard_2) + per(r->defence, 3, defence_2), w);
		add(road_moves(), w);
		add(r->operational_range, w);
		add(r->rate_of_fire + 1, w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(yes(has(0x11)), w);
		add(yes(has(0x15)), w);
		add(has(0x16) ? 4 : 1, w);
		add(yes(action(0x30000010)), w);
		const int32_t a = artillery();
		add(r->hit_point_bonus + a, w);
	}
	if (strat(7) && wanted[7] > 0) {
		const int32_t w = wanted[7];
		add(per(r->defence, 2, defence_2) + per(r->attack, 7, attack_2) + per(r->bombard_strength, 1, bombard_2), w);
		add(road_moves(), w);
		add(r->operational_range, w);
		add(r->rate_of_fire + 1, w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(yes(has(0x11)), w);
		add(yes(has(0x15)), w);
		add(has(0x16) ? 5 : 2, w);
		const int32_t a = artillery();
		add(r->hit_point_bonus + a, w);
	}
	if (strat(8) && wanted[8] > 0) {
		const int32_t w = wanted[8];
		add(per(r->bombard_strength, 3, bombard_1) + per(r->defence, 3, defence_1) + per(r->attack, 4, attack_1), w);
		add(road_moves(), w);
		add(r->bombard_range, w);
		add(r->rate_of_fire, w);
		add(yes(r->zone_of_control != 0), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 9 : 0, w);
		add(has(0xb) ? 0 : 1, w);
		add(has(0xc) ? 0 : 1, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
		const int32_t a = artillery();
		add(r->hit_point_bonus + a, w);
		if (acts(0x10040000)) add((r->attack * strike_weights[0]) / strike_divisor, w);
	}
	if (strat(9) && wanted[9] > 0) {
		const int32_t w = wanted[9];
		add(per(r->defence, 10, defence_2), w);
		add(road_moves(), w);
		add(r->operational_range + 2, w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 12 : 3, w);
		add(yes(has(0x15)), w);
		add(has(0x16) ? 5 : 2, w);
		add(r->hit_point_bonus, w);
	}
	// Strategies 10, 11 and 17 value a type alike, the first two with its
	// strike too.
	const auto ship = [&](int32_t k, bool strike) {
		const int32_t w = wanted[k];
		add(per(r->defence, 7, defence_1) + per(r->attack, 2, attack_1) + per(r->bombard_strength, 1, bombard_1), w);
		add(road_moves(), w);
		add(r->bombard_range, w);
		add(r->rate_of_fire, w);
		add(yes(r->zone_of_control != 0), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 9 : 0, w);
		add(has(0xb) ? 0 : 1, w);
		add(has(0xc) ? 2 : 3, w);
		add(has(0x16) ? 5 : 2, w);
		const int32_t a = artillery();
		add(r->hit_point_bonus + a, w);
		if (acts(0x10040000) && strike) add((r->attack * strike_weights[0]) / strike_divisor, w);
	};
	if (strat(10) && wanted[10] > 0) ship(10, true);
	if (strat(11) && wanted[11] > 0) ship(11, true);
	// Strategies 12 to 14, 18 and 19 value a type alike, 12 and 13 with its
	// army actions too.
	const auto support = [&](int32_t k, bool armies) {
		const int32_t w = wanted[k];
		add(10, w);
		add(moves() + 3, w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 13 : 4, w);
		add(has(0x16) ? 5 : 2, w);
		if (!armies) return;
		if (acts(0x10004000)) add(biggest() * army_weights[k], w);
		if (acts(0x10008000)) add(biggest() * leader_weights[k], w);
	};
	if (strat(12) && wanted[12] > 0) support(12, true);
	if (strat(13) && wanted[13] > 0) support(13, true);
	if (strat(14) && wanted[14] > 0) support(14, false);
	if (strat(15) && wanted[15] > 0) {
		const int32_t w = wanted[15];
		add(10, w);
		add(moves(), w);
		add(r->bombard_range + 2, w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
	}
	if (strat(16) && wanted[16] > 0) {
		const int32_t w = wanted[16];
		add(10, w);
		add(moves() + 0x16e, w);
		add(has(7) ? 11 : 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
	}
	if (strat(17) && wanted[17] > 0) ship(17, false);
	if (strat(18) && wanted[18] > 0) support(18, false);
	if (strat(19) && wanted[19] > 0) support(19, false);

	if (v > 0) {
		const int32_t first = rules_state.game.random.draw(9) & 0xFFFF;
		const int32_t second = rules_state.game.random.draw(9) & 0xFFFF;
		v = second + v + first + 1;
	} else {
		v = 0;
	}
	if (civ3::game::player_is_human(rules_state, owner->id) && !static_cast<uint8_t>(civ3::net::is_multiplayer()))
		v = v + civ3::checked_div(owner->unit_weights[t], owner->city_count * 2, "City::choose_production");
	{
		const auto left = [&] {
			const int32_t l = owner->unit_cost(rules_state, t, false) - city->shields;
			return l < 0 ? 0 : owner->unit_cost(rules_state, t, false) - city->shields;
		};
		const auto net = [&] { return city->yields[City::shields_net] < 1 ? 1 : city->yields[City::shields_net]; };
		const int32_t turns = left() / (net() * 2);
		if (v - turns < 0) v = 0;
		else v = v + left() / -(net() * 2);
	}
	const bool rich = contacts > 0 && owner->city_count > 2;
	if (t == slot_20) {
		if (here[1] == 0) {
			v = rich ? v * 4 : v + v;
		} else if (here[1] == 1) {
			if (rich) v = city->id == civ3::player(rules_state, int32_t{city->owner})->capital ? v * 3 : v + v;
			else v = (v * 3) / 2;
		} else if (defenders_short == defenders_wanted) {
			v = rich ? (v * 3) / 2 : (v * 5) / 4;
		}
	}
	if (strat(13) && !(rules_state.game.flags & 0x400) && site) {
		const int32_t settlers = owner->city_count + all[13];
		if (settlers <= (owner->city_count > 1 ? 1 : 0) + 2 || here[1] > 0) v = v + v;
	}
	if (acts(0x10004000)) {
		const double ratio =
			static_cast<double>(armies_2) / (static_cast<double>(armies_1) * static_cast<double>(::source_literals::float_16.get()));
		const double scale =
			ratio + static_cast<double>(::source_literals::float_1_b.get()) * static_cast<double>(::civ3::source_literals::float_half.get());
		v = civ3::ftol(scale * static_cast<double>(v));
	}
	if (owner->golden_age_end == -1 && owner->city_count > 2 && (here[1] > 1 || strat(1)) && has(0xf) &&
	    owner->unit_type_counts[t] < (owner->city_count + 1) / 2)
		v = (v * 5) / 4;
	if (city->population.size <= r->population_cost) {
		const int32_t needed = count_flag(rules_state, 0x200) > 0 || city->culture_level == 1 ? 1 : 2;
		if (city->yields[City::food_surplus] < needed) v = 0;
		else if (city->population.size < r->population_cost) v = (v * 3) / 4;
		else v = (v * 7) / 8;
	}
	if (!strat(0) && !strat(1) && !strat(13) && income < 0 && spare_support == 0) {
		const bool researching = owner->research != rules_state.scenario.tech_count &&
		                         owner->science_rate < owner->tax_rate &&
		                         rules_state.scenario.rules.min_research_turns <
		                             owner->turns_to_research(rules_state, owner->research, false);
		if (researching) v = 0;
	}
	civ3::Game* game = &rules_state.game;
	if (city->build_often != 0 && (game->unit_type_kinds_often[t] & city->build_often) != 0)
		v = owner->city_count > 2 ? v + v : (v * 5) / 4;
	if (city->build_never != 0) {
		const uint32_t m = static_cast<uint32_t>(game->unit_type_kinds[t]);
		if ((city->build_never & m) == m) v = INT32_MIN;
	}
	if (slot_68) {
		const uint8_t asked = r->unit_class != 0 ? slot_68_b : slot_68_a;
		if (asked && city->counts_unit(rules_state, nullptr, t) != 0)
			v = civ3::ftol(static_cast<double>(v) * static_cast<double>(::source_literals::float_4_b.get()));
	}
	return v;
}

} // namespace

// What an AI city should build next (C3X's City_ai_choose_production), into
// `out`: the improvement or unit type of the highest worth, the last of
// equal ones, by Choice. `out`'s type is 0 where it can build nothing.
void civ3::City::choose_production(civ3::GameState& rules_state, CityOrder* out) {
	City* city = this;
	Choice choice(rules_state, city);
	choice.count(rules_state);
	choice.want(rules_state);
	CityOrder* order = static_cast<CityOrder*>(out);
	order->type = City::nothing;
	int32_t best = INT32_MIN;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->can_build_improvement(rules_state, b, 1)) continue;
		const std::optional<int32_t> v = choice.improvement_value(rules_state, b);
		if (!v || *v < best) continue;
		best = *v;
		order->type = City::improvement;
		order->id = b;
	}
	for (int32_t t = 0; t < rules_state.scenario.unit_type_count; ++t) {
		if (!city->can_build_unit(rules_state, t, true, 1, false)) continue;
		const int32_t v = choice.unit_value(rules_state, t);
		if (v < best) continue;
		best = v;
		order->type = City::unit;
		order->id = t;
	}
}

// The enemies' air units with a bombard strength that the player sees and
// that its nearest city is within their range of (0x00449db0).
int32_t civ3::Player::raiders_in_range(civ3::GameState& rules_state) {
	Player* p = this;
	IdList* units = &rules_state.unit_list;
	int32_t n = 0;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (!u || !p->is_enemy_unit(rules_state, u)) continue;
		biq::UnitType* r = civ3::scenario::unit_type(rules_state, u->type);
		if (r->unit_class != 2 || r->bombard_strength <= 0) continue;
		if (!u->is_visible_to(rules_state, p->id, 1u)) continue;
		civ3::map::nearest_city(rules_state, u->x, u->y, p->id, -1, -1, -1, nullptr);
		if (rules_state.nearest_city_steps <= civ3::scenario::unit_type(rules_state, u->type)->operational_range) ++n;
	}
	return n;
}

// The player's units of an AI strategy on the landmass, but for those that
// escort others; in a network game, a person's count those that escort
// too, and not those on a tile with more units of filter 0 than of 6.
int32_t civ3::Player::units_of_strategy_on(civ3::GameState& rules_state, int32_t strategy, int32_t landmass) {
	Player* p = this;
	IdList* units = &rules_state.unit_list;
	const auto person = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) && civ3::game::player_is_human(rules_state, p->id); };
	int32_t n = 0;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (!u || u->owner != p->id || !(civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & civ3::bit(strategy))) continue;
		if (person()) {
			const int32_t six = units::count_at(rules_state, u, 6u, -1, -1, -1);
			const int32_t any = units::count_at(rules_state, u, 0u, -1, -1, -1);
			if (any != six && any - six >= 0) continue;
		}
		if (!person() && static_cast<uint8_t>(u->has_escorters())) continue;
		Map* map = &rules_state.scenario.map;
		if (map->tile_at(rules_state, u->x, u->y)->get_landmass() == landmass) ++n;
	}
	return n;
}

// The most ships of ability 0x10 that a rival played by a person has and
// orders, of those with ability 0x14 or of those without, by `armed`'s low
// byte.
int32_t civ3::Player::rivals_navy(civ3::GameState& rules_state, uint32_t armed) {
	Player* p = this;
	civ3::Game* game = &rules_state.game;
	int32_t most = 0;
	for (int32_t q = 1; q < 32; ++q) {
		Player* r = civ3::player(rules_state, q);
		const uint32_t b = civ3::bit(r->id);
		if (!(game->player_bits & b) || q == p->id || !(game->human_players & b)) continue;
		int32_t n = 0;
		for (int32_t t = 0; t < rules_state.scenario.unit_type_count; ++t) {
			if (!civ3::scenario::unit_type(rules_state, t)->has_ability(0x10)) continue;
			if (static_cast<uint8_t>(armed) != (civ3::scenario::unit_type(rules_state, t)->has_ability(0x14) ? 1 : 0)) continue;
			n = r->unit_type_counts[t] + n + r->units_ordered[t];
		}
		if (most < n) most = n;
	}
	return most;
}

// The cheapest unit for its owner that the city can build (as the AI's
// choice asks, those it may upgrade too), of the defenders (strategy bit 1)
// and, cheaper still, of the attackers (bit 0), into `out`, which takes no
// order without one.
void civ3::City::cheapest_defender_order(civ3::GameState& rules_state, CityOrder* out) {
	City* city = this;
	out->type = City::nothing;
	int32_t cheapest = 99999;
	for (int32_t s : {1, 0}) {
		for (int32_t t = 0; t < rules_state.scenario.unit_type_count; ++t) {
			if (!city->can_build_unit(rules_state, t, true, 1, 0u) || !strategy(rules_state, t, s)) continue;
			const int32_t cost = civ3::player(rules_state, city->owner)->unit_cost(rules_state, t, false);
			if (cost >= cheapest) continue;
			cheapest = cost;
			out->type = City::unit;
			out->id = t;
		}
	}
}

// The luxuries it has (at most 11), and with an improvement that makes them
// make more faces happy (one whose obsolete_by tech its owner lacks), or by
// `marketplace`, the faces they make there.
int32_t civ3::City::luxury_faces(civ3::GameState& rules_state, bool marketplace) {
	City* city = this;
	int32_t luxuries = 0;
	for (int32_t i = 0; i < rules_state.scenario.resource_count; ++i) {
		if (!city->has_resource(rules_state, i)) continue;
		biq::Resource* good = &rules_state.scenario.resources[i];
		if (good->is_luxury() && luxuries < 11) ++luxuries;
	}
	int32_t markets = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true)) continue;
		const int32_t tech = civ3::scenario::building(rules_state, b)->obsolete_by;
		if (tech >= 0 && civ3::player(rules_state, city->owner)->has_tech(rules_state, tech)) continue;
		if (civ3::scenario::building(rules_state, b)->flags & biq::Building::increases_luxury_trade) ++markets;
	}
	if (markets <= 0 && !marketplace) return luxuries;
	return ::civ3::source_literals::marketplace_luxury_faces.get()[luxuries];
}

// The defenders the city lacks (slot 0x5c's want less those on its tile of
// the type's kind, strategy 1 for one of it, else 0, as strong as the
// type's defence), or 0; -1 for any type. The walk of its tile's units
// keeps its `next` in the argument's slot, as the original's does.
int32_t civ3::City::defenders_short(civ3::GameState& rules_state, int32_t type) {
	City* city = this;
	int32_t type_slot_storage = type;
	const int32_t kind = type != -1 && strategy(rules_state, type, 1) ? 1 : 0;
	Map* map = &rules_state.scenario.map;
	int32_t n = 0;
	if (city->x >= 0 && city->x < map->width && city->y >= 0 && city->y < map->height) {
		IdList* units = &rules_state.unit_list;
		const units::Stack walk{&type_slot_storage};
		for (int32_t id = walk.first(rules_state, map->tile_at(rules_state, city->x, city->y)); id != -1; id = walk.after(rules_state)) {
			Unit* u = find_unit(units, id);
			if (!u || !(civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & civ3::bit(kind))) continue;
			if (type == -1 || civ3::scenario::unit_type(rules_state, type)->defence <= u->defence_strength(rules_state)) ++n;
		}
	}
	if ((static_cast<int32_t>(city->defenders_wanted(rules_state))) - n < 0) return 0;
	return (static_cast<int32_t>(city->defenders_wanted(rules_state))) - n;
}

// What a unit type is worth to the city (0x0042c030): its strengths and
// abilities, and its cost against the owner's treasury (on the x87).
int32_t civ3::City::unit_value(civ3::GameState& rules_state, int32_t type) {
	City* city = this;
	biq::UnitType* r = civ3::scenario::unit_type(rules_state, type);
	const int32_t attack = r->attack, defence = r->defence;
	int32_t moves = r->movement;
	if (r->has_ability(4)) moves = moves * 3;
	const int32_t range = r->operational_range, zone = r->zone_of_control;
	const bool a5 = r->has_ability(5), a7 = r->has_ability(7),
	           a11 = r->has_ability(0x11), a16 = r->has_ability(0x16);
	const uint32_t acts = r->actions[1], s = r->ai_strategies;
	int32_t v = range / 3 + (a5 ? 1 : 0) + (zone != 0 ? 1 : 0) + (moves + attack + defence) * 5;
	v = v + (a7 ? 9 : 0) + (a11 ? 1 : 0) + (a16 ? 3 : 0);
	v = v + ((acts & 0x10004000) ? 2 : 0);
	v = v + (int32_t((s >> 13) & 1) + int32_t((s >> 12) & 1)) * 4;
	v = v + ((acts & 0x10040000) ? 4 : 0) + ((acts & 0x10010000) ? 4 : 0) + ((acts & 0x10020000) ? 2 : 0) + ((acts & 0x10008000) ? 2 : 0);
	v = v + r->hit_point_bonus;
	const int32_t cost = r->shield_cost / 10;
	int32_t gold = civ3::player(rules_state, int32_t{city->owner})->gold_rest + civ3::player(rules_state, int32_t{city->owner})->gold_key;
	if (gold < 1) gold = 1;
	const double ratio = static_cast<double>(cost) / static_cast<double>(gold);
	if (ratio >= static_cast<double>(::civ3::source_literals::float_1.get())) return cost * 10 + v;
	return ratio < static_cast<double>(::source_literals::float_0_3_b.get()) ? cost + v : cost * 5 + v;
}

// The AI's choice of the city's production, its slot 0x58: its queue
// cleared, the unit it builds kept where the screen's player has chosen to
// repeat it (in a network game, from the owner's received preference) and
// the governor lets it, the cheapest defender where
// `ask` and no unit of filter 6 defends it (or one does a young city of a
// small peaceful empire) and the governor does not forbid it, else
// choose_production's. The orders stay in the original's frame: the
// order that city_get_order gives at 8 and 4 below the entry esp, and the
// one chosen at 0x10; the calls are below its frame.
void civ3::City::ai_set_production(civ3::GameState& rules_state, uint32_t ask) {
	City* city = this;

	int32_t was_id_storage{};
	int32_t was_type_storage{};
	int32_t* const was_type = &was_type_storage, *was_id = &was_id_storage;
	CityOrder chosen_storage{};
	CityOrder* chosen = &chosen_storage;
	city->get_order(was_type, was_id);
	const int32_t unit = (*was_type) == 2 ? (*was_id) : -1;
	city->set_production(rules_state, 0, -1, 0u);
	city->queue_count = civ3::clamp_int(0, 0, 9);
	for (uint32_t i = 0; i < 9; ++i) {
		city->queue[i].type = 0;
		city->queue[i].id = -1;
	}
	const int32_t defenders = map::count_units_at(rules_state, int32_t{city->x}, int32_t{city->y}, 6u, -1, 0, -1);
	CityOrder* order = static_cast<CityOrder*>(chosen);
	const auto keep = [&] {
		if (unit == -1 || !city->can_build_unit(rules_state, unit, true, 0, false)) return false;
		order->type = City::unit;
		order->id = unit;
		return true;
	};
	const auto cheapest = [&] {
		if (!static_cast<uint8_t>(ask) || (city->build_never & 3)) return false;
		if (defenders != 0) {
			if (defenders != 1 || civ3::player(rules_state, int32_t{city->owner})->city_count >= 3 ||
			    city->population.size != 1 || city->food != 0 || city->yields[City::shields_net] <= 1 ||
			    civ3::player(rules_state, city->owner)->war_count(rules_state, true) != 0)
				return false;
		}
		city->cheapest_defender_order(rules_state, static_cast<CityOrder*>(chosen));
		return true;
	};
	const bool networked = static_cast<uint8_t>(civ3::net::is_multiplayer()) &&
	                       civ3::game::player_is_human(rules_state, civ3::player(rules_state, int32_t{city->owner})->id);
	bool done;
	if (!networked)
		done = (city->owner == civ3::game::the_interface().screen_player() && (city->governor & 0x10) != 0x10 &&
		        (rules_state.game.preferences & Game::repeat_unit_production) && keep()) ||
		       cheapest();
	else
		done = (civ3::player(rules_state, city->owner)->repeat_unit_production != 0 && (city->governor & 0x10) != 0x10 && keep()) || cheapest();
	if (!done) city->choose_production(rules_state, chosen);
	city->set_production(rules_state, order->type, order->id, 0u);
}

// The defenders it wants, its slot 0x5c: 2 to 4 by its size's level, one
// more for each wonder it has that its owner's government and techs let
// work, half as many again in a capital of three cities or more, the
// foreign tiles of its area where it has culture_level above 1, and by the
// game's rules (flags 0x400, 0x800, 0x1000, 0x2000, 0x24000) with units of
// filters 0x12 and 0x13 there. The rules' part calls higher, as the
// original's frame loses two registers before it.
int32_t civ3::City::defenders_wanted(civ3::GameState& rules_state) {
	City* city = this;

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	const int32_t size = city->population.size;
	const int32_t level = size > rules_state.scenario.rules.city_level_max_size[1] ? 2
	                      : size > rules_state.scenario.rules.city_level_max_size[0] ? 1
	                                                                                           : 0;
	int32_t n = level + 2;
	const int32_t own = city->owner;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		biq::Building* r = civ3::scenario::building(rules_state, b);
		if ((r->characteristics & 4) != 4 || !city->has_improvement(rules_state, b, false)) continue;
		Player* p = civ3::player(rules_state, own);
		if (r->required_government != -1 && r->required_government != p->government) continue;
		if (r->obsolete_by != -1 && p->has_tech(rules_state, r->obsolete_by)) continue;
		++n;
	}
	if (city->id == civ3::player(rules_state, own)->capital && civ3::player(rules_state, own)->city_count >= 3)
		n = (n * 3) / 2;
	if (city->culture_level > 1) {
		int32_t foreign = 0;
		Map* map = &rules_state.scenario.map;
		for (int32_t k = 1; k < 21; ++k) {
			map::neighbor_offset(k, dx, dy);
			const int32_t x = map->wrap_x(int32_t{city->x} + (*dx));
			const int32_t y = map->wrap_y(int32_t{city->y} + (*dy));
			if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
			const uint8_t t = static_cast<uint8_t>(map->tile_at(rules_state, x, y)->get_territory());
			if (t != city->owner && t != 0) ++foreign;
		}
		if (n <= foreign) n = foreign;
	}
	const uint32_t rules = rules_state.game.flags;
	if (rules & 0x400) n = n * 2;
	const auto at = [&](uint32_t filter) {
		return map::count_units_at(rules_state, int32_t{city->x}, int32_t{city->y}, filter, -1, -1, -1);
	};
	if (rules & 0x800) {
		if (at(0x12) > 0) n = n * 2;
	} else if (rules & 0x1000) {
		n = ((at(0x12) + 2) * n) / 2;
	}
	if (rules & 0x2000) {
		Map* map = &rules_state.scenario.map;
		if (static_cast<uint8_t>(map->tile_at(rules_state, city->x, city->y)->has_victory_location()))
			n = n * 2;
	}
	if ((rules & 0x24000) && at(0x13) > 0) return n * 2;
	return n;
}

// Its slot 0x50: the costliest improvement or unit type it can build (of
// improvements, none of flag 1, small wonder flag 0x20 or, in the capital,
// flag 0x100), the last of equal ones. With none, the order's type is 0 and
// its id what the original's frame holds 8 below the entry esp. The unit
// types' part calls higher, as the original's frame loses a register before
// it.
void civ3::City::build_costliest(civ3::GameState& rules_state) {
	City* city = this;

	int32_t id_storage{};
	int32_t best = 0, type = 0, id = id_storage;
	Player* p = civ3::player(rules_state, city->owner);
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->can_build_improvement(rules_state, b, 1)) continue;
		biq::Building* r = civ3::scenario::building(rules_state, b);
		if ((r->flags & 1) || (r->small_wonder_flags & 0x20)) continue;
		if (city->id == civ3::player(rules_state, int32_t{city->owner})->capital && (r->flags & 0x100)) continue;
		const int32_t cost = p->improvement_cost(rules_state, b, false);
		if (best > cost) continue;
		best = cost, type = City::improvement, id = b;
	}
	for (int32_t t = 0; t < rules_state.scenario.unit_type_count; ++t) {
		if (!city->can_build_unit(rules_state, t, true, 0, false)) continue;
		const int32_t cost = p->unit_cost(rules_state, t, false);
		if (best > cost) continue;
		best = cost, type = City::unit, id = t;
	}
	city->set_production(rules_state, type, id, 0u);
}

// The cheapest unit type of the best of a kind it can build (-1 for none):
// its slot 0x1c, of strategy 0 by attack; its slot 0x20, draftable ones for
// `draftable` (of any strategy for a person's), else of strategy 1 or, with
// `offence`, strategy 0 too, by defence, a defender winning a tie of cost
// with `offence`; its slot 0x24, of strategy 8 by attack and defence.
int32_t civ3::City::best_attacker(civ3::GameState& rules_state) {
	City* city = this;
	const int32_t count = rules_state.scenario.unit_type_count;
	int32_t most = 0;
	for (int32_t t = 0; t < count; ++t)
		if (city->can_build_unit(rules_state, t, true, 0, false) && strategy(rules_state, t, 0) && civ3::scenario::unit_type(rules_state, t)->attack > most)
			most = civ3::scenario::unit_type(rules_state, t)->attack;
	int32_t cheapest = INT32_MAX, best = -1;
	for (int32_t t = 0; t < count; ++t) {
		if (!city->can_build_unit(rules_state, t, true, 0, false) || !strategy(rules_state, t, 0) || civ3::scenario::unit_type(rules_state, t)->attack != most) continue;
		const int32_t cost = civ3::player(rules_state, city->owner)->unit_cost(rules_state, t, false);
		if (cost < cheapest) cheapest = cost, best = t;
	}
	return best;
}

int32_t civ3::City::best_defender(civ3::GameState& rules_state, uint32_t draftable, uint32_t offence) {
	City* city = this;
	const bool drafted = static_cast<uint8_t>(draftable) != 0, any = static_cast<uint8_t>(offence) != 0;
	const auto fits = [&](int32_t t) {
		if (drafted && !civ3::scenario::unit_type(rules_state, t)->has_ability(biq::UnitType::draftable)) return false;
		if (!city->can_build_unit(rules_state, t, true, 0, false)) return false;
		if (drafted && civ3::game::player_is_human(rules_state, civ3::player(rules_state, int32_t{city->owner})->id)) return true;
		return strategy(rules_state, t, 1) || (any && strategy(rules_state, t, 0));
	};
	const int32_t count = rules_state.scenario.unit_type_count;
	int32_t most = 0;
	for (int32_t t = 0; t < count; ++t)
		if (fits(t) && civ3::scenario::unit_type(rules_state, t)->defence > most) most = civ3::scenario::unit_type(rules_state, t)->defence;
	int32_t cheapest = INT32_MAX, best = -1;
	for (int32_t t = 0; t < count; ++t) {
		if (!fits(t) || civ3::scenario::unit_type(rules_state, t)->defence != most) continue;
		const int32_t cost = civ3::player(rules_state, city->owner)->unit_cost(rules_state, t, false);
		if (cost < cheapest || (any && cost == cheapest && strategy(rules_state, t, 1))) cheapest = cost, best = t;
	}
	return best;
}

int32_t civ3::City::best_warship(civ3::GameState& rules_state) {
	City* city = this;
	const int32_t count = rules_state.scenario.unit_type_count;
	const auto power = [&](int32_t t) { return civ3::scenario::unit_type(rules_state, t)->defence + civ3::scenario::unit_type(rules_state, t)->attack; };
	int32_t most = 0;
	for (int32_t t = 0; t < count; ++t)
		if (city->can_build_unit(rules_state, t, true, 0, false) && strategy(rules_state, t, 8) && most < power(t)) most = power(t);
	int32_t cheapest = INT32_MAX, best = -1;
	for (int32_t t = 0; t < count; ++t) {
		if (!city->can_build_unit(rules_state, t, true, 0, false) || !strategy(rules_state, t, 8) || power(t) != most) continue;
		const int32_t cost = civ3::player(rules_state, city->owner)->unit_cost(rules_state, t, false);
		if (cost < cheapest) cheapest = cost, best = t;
	}
	return best;
}


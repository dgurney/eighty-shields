// The AI's choice of a city's production (#216).

#include "civ3/guest/bytes.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/clamp.h"
#include "civ3/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/guest/override.h"
#include "civ3/guest/frame.h"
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
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::gaddr;
namespace biq = civ3::biq;

// The AI strategies (PRTO ai_strategies, a bit each) that the choice counts
// units and wants by.
constexpr int32_t strategies = 20;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a / b;
}
Player player_at(int32_t q) { return civ3::player(u32(q)); }
bool human_id(int32_t id) { return (civ3::the_game().human_players() & bit(id)) != 0; }
int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(times(map.width() >> 1, y)) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
biq::UnitType type_of(int32_t t) { return civ3::the_scenario().unit_types()[u32(t)]; }
biq::Building building(int32_t b) { return civ3::the_scenario().buildings()[u32(b)]; }
bool strategy(int32_t type, int32_t s) { return (type_of(type).ai_strategies() & bit(s)) != 0; }
int32_t wrap_x(const Map m, int32_t x) {
	if (!(m.wrap_flags() & Map::wraps_x)) return x;
	if (x < 0) return plus(x, m.width());
	return x >= m.width() ? x - m.width() : x;
}
int32_t wrap_y(const Map m, int32_t y) {
	if (!(m.wrap_flags() & Map::wraps_y)) return y;
	if (y < 0) return plus(y, m.height());
	return y >= m.height() ? y - m.height() : y;
}

// The choice's state: what it counts of the owner's units, cities and the
// land and sea around the city before it values each improvement and unit
// type it can build. The original keeps it in locals; those whose address
// it passes on stay at its places below the entry esp, and its calls go
// below its frame.
struct Choice {

		const City city;
	const int32_t own;
	const Player owner;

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
	biq::Government government = biq::Government::none(); // the owner's GOVT record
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

	Choice(City city)
	    : city(city), own(city.owner()), owner(player_at(city.owner())) {}

	const Map map() const { return civ3::the_map(); }
	Tile tile(int32_t x, int32_t y) const { return civ3::map::tile(map(), index_of(map(), x, y)); }
	Tile tile_at(int32_t x, int32_t y) const { return civ3::map::tile_at(x, y); }
	// A tile's virtual method, called below the frame as the rest are: slot
	// 0x68's answers (slot_68_a, slot_68_b) stay in the frame from count to
	// the last unit_value.
	int16_t landmass_of(const Tile& t) const { return t.get_landmass(); }
	int32_t count_flag(uint32_t flag) const {
		return civ3::cities::count_improvements_with_flag(city, flag);
	}
	int32_t on_landmass(int32_t l) const { return civ3::player(u32(own)).cities_on_landmass()[u32(l)]; }
	int32_t city_count() const { return owner.city_count(); }
	int32_t tiles_of(int32_t l) const { return map().continents()[u32(l)].tile_count(); }

	void count();
	void want();
	std::optional<int32_t> improvement_value(int32_t b);
	int32_t happiness_value(int32_t value, biq::Building r, int32_t effective);
	int32_t unit_value(int32_t t);
};

// What it counts before it values anything (in 0x0042c8a0).
void Choice::count() {
	using namespace civ3;
	land = landmass_of(tile_at(city.x(), city.y()));
	sea = civ3::cities::largest_adjacent_sea(city);
	government = civ3::the_scenario().governments()[u32(owner.government())];
	grow_needs = cities::requires_improvement_to_grow(city);
	contacts = players::contact_count(owner);
	wars = players::war_count(owner, true);
	income = players::compute_income(owner);
	spare_support = players::spare_unit_support(owner, civ3::player(u32(own)).government());
	research_turns = players::research_turns(owner, civ3::player(u32(own)).research(), false);
	{
		const int32_t id = civ3::player(u32(own)).id();
		const uint32_t exact = (u32(id) & 0xFFFFFF00u) | (human_id(id) ? 0u : 1u);
		worker_tile = static_cast<int32_t>(city.best_worker_tile(Unit::none(), exact));
	}
	slot_20 = static_cast<int32_t>(city.best_defender(0, 0));
	raiders = players::raiders_in_range(owner);
	land_13 = players::units_of_strategy_on(owner, 13, int32_t{land});
	sea_10 = players::units_of_strategy_on(owner, 10, sea);
	sea_11 = players::units_of_strategy_on(owner, 11, sea);
	navy_0 = players::rivals_navy(owner, false);
	navy_1 = players::rivals_navy(owner, true);
	state_1a = players::units_in_state_on(owner, 0x1a, int32_t{land});
	defenders_short = cities::defenders_short(city, slot_20);
	defenders_wanted = city.defenders_wanted();
	optimal_twice = times(players::optimal_city_count(owner), 2);
	site = players::landmass_has_site(owner, int32_t{land});
	players::capital_landmass(owner);
	message_city = civ3::players::city_for_message(owner, int32_t{land}, nullptr) == city;
	enemy_near = static_cast<uint8_t>(civ3::players::find_enemy_near(owner, u32(int32_t{city.x()}), u32(int32_t{city.y()}), true, true, false, false, false, 0x31, gaddr<int32_t>(nullptr))) != 0;
	for (int32_t t = 0; t < civ3::the_scenario().unit_type_count(); ++t)
		if (cities::can_build_unit(city, t, true, 0, false) && strategy(t, 8)) {
			builds_strategy_8 = true;
			break;
		}
	slot_68_count = 0;
	slot_68_a = 0;
	slot_68_b = 0;
	slot_68 = city.flag_needs(civ3::local_view<int32_t>(slot_68_count).ptr(), civ3::local_view<uint8_t>(slot_68_a).ptr(), civ3::local_view<uint8_t>(slot_68_b).ptr()) != 0;

	const IdList units = the_unit_list();
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (!u || u.owner() != own) continue;
		const uint32_t actions = type_of(u.type()).actions()[1];
		if (actions & 0x10004000) ++armies_1;
		if (actions & 0x10008000) ++armies_2;
	}
	for (int32_t b = 0; b < civ3::the_scenario().building_count(); ++b) {
		const biq::Building r = building(b);
		if (!(r.flags() & 0x2000) || !cities::has_improvement(city, b, true) ||
		    cities::improvement_obsolete(city, b))
			continue;
		int32_t production = r.production();
		if (cities::improvement_obsolete(city, b)) production = 0;
		if (production > best_production ||
		    (production == best_production &&
		     (r.maintenance() < best_maintenance || (r.maintenance() == best_maintenance && r.pollution() < best_pollution)))) {
			best_production = r.production();
			best_maintenance = r.maintenance();
			best_pollution = r.pollution();
		}
	}
	const auto around = [&](int32_t n, auto&& f) {
		map::neighbor_offset(n, civ3::local_view<int32_t>(dx).ptr(), civ3::local_view<int32_t>(dy).ptr());
		const int32_t x = map::wrap_x(map(), plus(int32_t{city.x()}, dx));
		const int32_t y = map::wrap_y(map(), plus(int32_t{city.y()}, dy));
		if (map::in_bounds(map(), x, y)) f(x, y);
	};
	for (int32_t n = 1; n < 21; ++n)
		around(n, [&](int32_t x, int32_t y) {
			const uint32_t t = tile(x, y).get_territory();
			if (t != 0 && t != u32(own)) ++foreign_tiles;
		});
	for (int32_t n = 25; n < 81; ++n)
		around(n, [&](int32_t x, int32_t y) {
			if (landmass_of(tile_at(x, y)) != land) return;
			if (tile_at(x, y).is_water()) return;
			if (!(tile(x, y).get_features() & (1u << 17))) ++land_ring;
		});
	for (int32_t n = 1; n < 21; ++n)
		around(n, [&](int32_t x, int32_t y) {
			if (tile(x, y).is_water()) ++water_tiles;
		});
	rivals_on_land = players::rivals_on_landmass(owner, int32_t{land});
	foreign_on_sea = players::foreign_cities_on(owner, sea);
	colonies = players::colonies_on_landmass(owner, int32_t{land});
	airbases = players::airbases_on_landmass(owner, int32_t{land});
	radars = players::radar_towers_on_landmass(owner, int32_t{land});

	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (!u || u.owner() != own) continue;
		const int32_t where = landmass_of(tile_at(u.x(), u.y()));
		const uint32_t s = type_of(u.type()).ai_strategies();
		for (int32_t k = 0; k < strategies; ++k) {
			if (!(s & bit(k))) continue;
			if (where == land) {
				if (u.x() == city.x() && u.y() == city.y()) ++here[k];
				++on_land[k];
			} else if (where == sea) {
				++on_sea[k];
			}
			++all[k];
		}
		const auto out_of_city = [&] { return !tile::has_city(tile(u.x(), u.y())); };
		if (where == land) {
			if ((s & bit(1)) && out_of_city()) ++strays_1;
			if (strategy(u.type(), 2) && out_of_city()) ++strays_2;
		}
		if (strategy(u.type(), 7) && out_of_city()) ++strays_7;
		if (where != land || !strategy(u.type(), 4)) continue;
		// Its capacity, one more with ability 0x12 where its owner has a
		// wonder of small flag 4, as the original computes it each time.
		const auto capacity = [&] {
			const int32_t base = type_of(u.type()).capacity();
			if (units::has_ability(u, 0x12) &&
			    players::count_wonders_with_small_flag(player_at(u.owner()), 4, City{0}) > 0)
				return plus(base, 1);
			return int32_t{type_of(u.type()).capacity()};
		};
		capacity_spare = plus(capacity_spare, minus(capacity(), 1) < 0 ? 0 : minus(capacity(), 1));
		capacity_some = plus(capacity_some, capacity() > 1 ? 1 : capacity());
	}

	const IdList cities = the_city_list();
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City o = find_city(cities, i);
		if (!o || o.owner() != city.owner()) continue;
		if (o != city &&
		    map::distance(map(), int32_t{city.x()}, int32_t{city.y()}, int32_t{o.x()}, int32_t{o.y()}) <= nearest)
			nearest = map::distance(map(), int32_t{city.x()}, int32_t{city.y()}, int32_t{o.x()}, int32_t{o.y()});
		const int32_t where = landmass_of(tile_at(o.x(), o.y()));
		civ3::cities::get_order(o, civ3::local_view<int32_t>(order_type).ptr(), civ3::local_view<int32_t>(order_id).ptr());
		const auto unit_order = [&] { return order_type == 2; };
		const auto id = [&] { return order_id; };
		const auto on_sea_of = [&] { return static_cast<uint8_t>(civ3::cities::on_sea(o, sea)) != 0; };
		if (unit_order())
			for (int32_t k = 0; k < strategies; ++k) {
				if (!strategy(id(), k)) continue;
				if (where == land) {
					if (o == city) ++here[k];
					++on_land[k];
				}
				if (on_sea_of()) ++on_sea[k];
				++all[k];
			}
		const auto ordered = [&](int32_t k) { return unit_order() && strategy(id(), k) ? 1 : 0; };
		// What the city lacks of a strategy's units: the order counts, its
		// slot's want does not, and those at the city do.
		const auto lacking = [&](int32_t k, auto wanted) {
			const int32_t v = minus(ordered(k), static_cast<int32_t>((o.*wanted)()));
			return plus(v, map::count_units_at(int32_t{o.x()}, int32_t{o.y()}, 2u, k, -1, -1));
		};
		if (where == land) {
			strays_1 = plus(strays_1, lacking(1, &City::defenders_wanted<>) < 0 ? 0 : lacking(1, &City::defenders_wanted<>));
			strays_2 = plus(strays_2, lacking(2, &City::is_metropolis<>) < 0 ? 0 : lacking(2, &City::is_metropolis<>));
		}
		strays_7 = plus(strays_7, lacking(7, &City::is_city_or_larger<>) < 0 ? 0 : lacking(7, &City::is_city_or_larger<>));
		if (!on_sea_of()) continue;
		const auto at = [&](int32_t k) { return map::count_units_at(int32_t{o.x()}, int32_t{o.y()}, 2u, k, -1, -1); };
		on_sea[8] = plus(on_sea[8], at(8));
		on_sea[10] = plus(on_sea[10], at(10));
		on_sea[11] = plus(on_sea[11], at(11));
		on_sea[17] = plus(on_sea[17], at(17));
		if (where != land) continue;
		if (cities::can_trade_via_water(o) ||
		    (order_type == 1 && (building(id()).flags() & 0x100000)))
			++water_cities;
	}

	for (int32_t t = 0; t < civ3::the_scenario().unit_type_count(); ++t) {
		if (!cities::can_build_unit(city, t, true, 1, false)) continue;
		const biq::UnitType r = type_of(t);
		const uint32_t s = r.ai_strategies();
		const auto most = [&](int32_t& attack, int32_t& defence, int32_t& bombard) {
			attack = r.attack() > attack ? r.attack() : attack;
			defence = r.defence() > defence ? r.defence() : defence;
			bombard = r.bombard_strength() > bombard ? r.bombard_strength() : bombard;
		};
		if (s & (bit(0) | bit(1) | bit(2))) most(attack_0, defence_0, bombard_0);
		else if (s & (bit(8) | bit(10) | bit(11) | bit(17))) most(attack_1, defence_1, bombard_1);
		else if (s & (bit(6) | bit(7) | bit(9))) most(attack_2, defence_2, bombard_2);
	}
}

// How many units of each strategy it wants (0x0042f95b to 0x00430e95):
// against those at the city, on its landmass, on its sea or anywhere, by
// what it counted. Where the original takes the larger of two values it
// computes the one it keeps again, calls included.
void Choice::want() {
	using namespace civ3;
	const auto flags = [&] { return owner.unknown_1600()[u32(int32_t{land})].get(); };
	const int32_t here_10 = here[10] > 0 ? 1 : 0;
	const int32_t enemy = enemy_near ? 1 : 0;
	{
		const uint32_t f = flags();
		const int32_t by_2 = (f & 2) ? on_landmass(land) : 0;
		const int32_t by_1 = (f & 1) ? on_landmass(land) : 0;
		const int32_t none = slot_20 == -1 ? plus(plus(on_landmass(land), on_land[13]), 1) : 0;
		const int32_t cities = on_landmass(land);
		int32_t v = count_flag(2) > 0 ? 1 : 0;
		v = plus(v, cities / ((rivals_on_land <= 0 ? 1 : 0) + 1));
		v = plus(v, message_city ? 1 : 0);
		v = minus(v, on_land[0]);
		wanted[0] = plus(plus(plus(plus(plus(plus(v, none), by_1), by_2), capacity_spare), enemy), here_10);
	}
	const int32_t short_2 = defenders_short < 2 ? defenders_short : 2;
	const int32_t airbases_twice = times(airbases, 2);
	const auto defence_want = [&] {
		const uint32_t f = flags();
		const int32_t half_2 = (f & 2) ? on_landmass(land) / 2 : 0;
		const int32_t half_1 = (f & 1) ? on_landmass(land) / 2 : 0;
		const int32_t frontier = state_1a == 0 && owner.unknown_1604()[u32(int32_t{land})] == 0 &&
		                                 map().continents()[u32(int32_t{land})].tile_count() >= 0x4b &&
		                                 civ3::player(u32(own)).city_count() > 1
		                             ? 1
		                             : 0;
		const uint32_t g = the_game().flags();
		int32_t v = count_flag(2) > 0 ? 1 : 0;
		// The original tests (flags & 0x4000) | 0x20000, which is never 0.
		v = plus(v, on_land[18]);
		if (g & 0x1800) v = plus(v, on_land[19]);
		v = plus(minus(v, strays_1), on_land[4]);
		v = plus(plus(plus(plus(v, frontier), half_1), half_2), on_land[13]);
		v = plus(plus(plus(plus(v, capacity_some), strays_2), radars), colonies);
		return plus(plus(plus(plus(v, airbases_twice), land_13), enemy), here_10);
	};
	{
		const int32_t b = defence_want();
		const int32_t a = plus(minus(short_2, here[1]), defenders_wanted);
		wanted[1] = a > b ? plus(minus(short_2, here[1]), defenders_wanted) : defence_want();
	}
	const int32_t sea_10_count = on_sea[10];
	if (here[1] > 1) {
		const auto third_2 = [&] { return (owner.unknown_1600()[u32(int32_t{land})] & 2) ? on_landmass(land) / 3 : 0; };
		const auto third_rivals = [&] { return rivals_on_land > 0 ? on_landmass(land) / 3 : 0; };
		{
			const int32_t rivals = third_rivals(), mine = third_2();
			const int32_t a = minus(static_cast<int32_t>(city.is_metropolis()), here[2]);
			if (a > plus(minus(mine, strays_2), rivals)) {
				wanted[2] = minus(static_cast<int32_t>(city.is_metropolis()), here[2]);
			} else {
				const int32_t r = third_rivals();
				wanted[2] = plus(minus(third_2(), strays_2), r);
			}
		}
		const int32_t owner_id = civ3::player(u32(own)).id();
		if (!human_id(owner_id) && state_1a == 0) {
			const Player p = player_at(city.owner());
			if (p.unknown_1604()[u32(int32_t{land})] == 0 && tiles_of(land) >= 0x4b)
				wanted[3] = minus(player_at(city.owner()).cities_on_landmass()[u32(int32_t{land})] > 2 ? 1 : 0, on_land[3]);
		}
		const auto mine = [&] { return player_at(city.owner()).cities_on_landmass()[u32(int32_t{land})].get(); };
		if (rivals_on_land > 0 && mine() < on_land[0] && mine() < on_land[1]) wanted[4] = 2;
		if (cities::size_level(city) == 2) {
			const int32_t capital = city.id() == civ3::player(u32(int32_t{city.owner()})).capital() ? 1 : 0;
			const int32_t level = cities::size_level(city);
			wanted[5] = minus(capital + (level > 1 ? 1 : 0) + (foreign_on_sea > 0 ? 1 : 0), here[5]);
		}
		{
			const int32_t half = player_at(city.owner()).city_count() / 2;
			wanted[6] = minus(plus(half, count_flag(0x40000) > 0 ? 1 : 0), all[6]);
		}
		{
			const int32_t b = plus(minus(count_flag(0x40000) > 0 ? 1 : 0, strays_7), raiders);
			if (minus(static_cast<int32_t>(city.is_city_or_larger()), here[7]) > b)
				wanted[7] = minus(static_cast<int32_t>(city.is_city_or_larger()), here[7]);
			else
				wanted[7] = plus(minus(count_flag(0x40000) > 0 ? 1 : 0, strays_7), raiders);
		}
		if (sea != -1 && foreign_on_sea > 0 && count_flag(0x20000) > 0) {
			const int32_t k = times(tiles_of(sea) < 0x4b ? 8 : 1, wars != 0 ? 1 : 2);
			int32_t v = player_at(city.owner()).city_count() / k;
			if (builds_strategy_8) v = plus(plus(plus(plus(v, on_sea[11]), on_sea[10]), sea_11), sea_10);
			wanted[8] = plus(minus(v, on_sea[8]), 1);
		}
		{
			const int32_t sixteenth = player_at(city.owner()).city_count() / 16;
			wanted[9] = minus(plus(sixteenth, count_flag(0x40000) > 0 ? 1 : 0), all[9]);
		}
	}
	{
		const int32_t needed = wars != 0 || sea_10_count != 0 || land_ring >= 14 ? 1 : 0;
		if (here[1] > needed && sea != -1 && tiles_of(sea) >= 0x4b) {
			if (sea == map().largest_sea()) {
				const int32_t harbours = count_flag(0x20000) > 0 ? plus(player_at(city.owner()).city_count() / 4, 1) : 1;
				const int32_t more = player_at(city.owner()).city_count() < optimal_twice &&
				                             (player_at(city.owner()).flags() & 4)
				                         ? 2
				                         : 0;
				const int32_t base = sea_10_count == 0 ? player_at(city.owner()).city_count() : 0;
				wanted[10] = plus(plus(minus(base, sea_10_count), more), harbours);
			} else {
				wanted[10] = minus(count_flag(0x20000) > 0 ? 1 : 0, sea_10_count);
			}
		}
	}
	if (slot_68 && !slot_68_a && slot_68_b) {
		wanted[10] = plus(wanted[10], 4);
		if (wanted[10] <= 4) wanted[10] = 4;
	}
	if (here[1] > 1 && sea != -1 && tiles_of(sea) >= 0x4b && foreign_on_sea > 0 && count_flag(0x20000) > 0 &&
	    plus(all[7], all[6]) > times(all[11], 4)) {
		const int32_t n = player_at(city.owner()).city_count();
		const int32_t v = n / (sea != map().largest_sea() ? 16 : 8);
		wanted[11] = minus(plus(v, sea == map().largest_sea() ? 1 : 0), on_sea[11]);
	}
	if (plus(wars != 0 ? 0 : here[0], here[1]) > 0 && worker_tile != 0 && here[12] == 0 &&
	    (player_at(city.owner()).city_count() > 1 || all[12] == 0)) {
		const int32_t ships = player_at(city.owner()).units_in_production()[12];
		if (ships <= player_at(city.owner()).city_count() / 8 && !enemy_near) {
			map::neighbor_offset(worker_tile, civ3::local_view<int32_t>(dx).ptr(), civ3::local_view<int32_t>(dy).ptr());
			const int32_t far = !static_cast<uint8_t>(civ3::cities::reaches_capital(city)) &&
			                            player_at(city.owner()).cities_on_landmass()[u32(int32_t{land})] > 1
			                        ? 1
			                        : 0;
			const Map m = map();
			const int32_t y = wrap_y(m, plus(int32_t{city.y()}, dy));
			const int32_t x = wrap_x(m, plus(int32_t{city.x()}, dx));
			const int32_t in_area = tile_at(x, y).city_area() != -1 ? 1 : 0;
			const int32_t many = times(player_at(city.owner()).cities_on_landmass()[u32(int32_t{land})], 5) / 4;
			wanted[12] = plus(minus(plus(plus(in_area, many), on_land[12] == 0 ? 2 : 0), on_land[12]), far);
		}
	}
	if (plus(here[1], wars == 0 && site ? here[0] : 0) > 0 &&
	    plus(player_at(city.owner()).city_count(), all[13]) < optimal_twice && (player_at(city.owner()).flags() & 4)) {
		const auto mine = [&] { return player_at(city.owner()).cities_on_landmass()[u32(int32_t{land})].get(); };
		const int32_t settlers = on_land[13];
		do {
			if (settlers >= plus(mine(), 1)) break;
			if (plus(on_land[1], on_land[0]) < plus(mine(), minus(settlers, wars == 0 ? 1 : 0))) break;
			int32_t most = wars != 0 ? 1 : 3;
			if (most <= player_at(city.owner()).city_count() / 2) most = player_at(city.owner()).city_count() / 2;
			if (player_at(city.owner()).units_in_production()[13] >= most) break;
			if (here[13] > (wars == 0 && site ? 1 : 0)) break;
			if (wars != 0 && land_13 > 1) break;
			if (enemy_near && (here[1] < defenders_wanted || on_land[0] < mine())) break;
			if (map().continents()[u32(int32_t{land})].tile_count() <= 10) break;
			const int32_t base = site ? (wars != 0 ? 3 : 6) : 1;
			wanted[13] = plus(plus(minus((land_ring >= 28 ? 1 : 0) + (land_ring >= 7 ? 1 : 0), settlers), base), here_10);
		} while (false);
	}
	if (here[1] > 1) {
		wanted[14] = 1;
		const int32_t sea_15 = on_sea[15];
		if (sea != -1 && tiles_of(sea) >= 0x4b && foreign_on_sea > 0 && here[15] == 0) {
			int32_t v;
			if (sea == map().largest_sea()) {
				const int32_t n = player_at(city.owner()).city_count();
				const int32_t at_least = navy_0 > n / 8 + 1 ? navy_0 : n / 8 + 1;
				v = n < at_least ? n : at_least;
			} else {
				v = navy_0 > 1 ? 1 : 0;
			}
			wanted[15] = minus(v, sea_15);
		}
		if (times(all[16], 2) >= times(player_at(city.owner()).city_count(), here[16])) {
			const int32_t n = player_at(city.owner()).city_count();
			const int32_t at_least = navy_1 > n / 8 + 1 ? navy_1 : n / 8 + 1;
			wanted[16] = minus(n < at_least ? n : at_least, all[16]);
		}
		if (count_flag(0x20000) > 0) wanted[17] = minus(on_sea[15], on_sea[17]);
		wanted[18] = wanted[19] = 1;
	}
	if (!builds_strategy_8) {
		const auto low = [](int32_t v) { return v > 0 ? 0 : v; };
		const int32_t add = plus(wanted[8] / 4, plus(plus(low(wanted[17]), low(wanted[11])), low(wanted[10])));
		wanted[10] = plus(wanted[10], add);
		wanted[11] = plus(wanted[11], add);
		wanted[17] = plus(wanted[17], add);
	}
	const int32_t most = wanted[0] > wanted[1] ? wanted[0] : wanted[1];
	if (most > 1) {
		// Of all but strategies 10, 12 and 13.
		for (int32_t k = 2; k < strategies; ++k)
			if (k != 10 && k != 12 && k != 13 && wanted[k] >= most) wanted[k] = most;
	} else if (most < 1) {
		if ((random::draw(the_game().random(), 2) & 0xFFFF) == 0) wanted[0] = 1;
		else wanted[1] = 1;
	}
}

// The flavour bits of a trait: an improvement whose
// characteristics have them is worth more to a civilization of the trait.
uint32_t trait_flavours(int32_t trait) {
	constexpr uint32_t flavours[8] = {2, 0x40, 0x80, 0x20, 0x100, 0x200, 0x400, 0x800};
	return u32(trait) < 8 ? flavours[trait] : 0;
}

// What the improvement's happiness and unhappiness are worth, with a draw of
// 2 to 18 added where they are worth anything (0x00431dc4 to 0x00432229).
int32_t Choice::happiness_value(int32_t value, biq::Building r, int32_t effective) {
	using namespace civ3;
	const auto doubled = [&] { return players::has_wonder_doubling_happiness_of(owner, effective) ? 2 : 1; };
	const auto reach = [&](biq::Building b) {
		return (b.characteristics() & 0x10) == 0x10 ? owner.cities_on_landmass()[u32(int32_t{land})] : owner.city_count();
	};
	const int32_t entertainer = civ3::cities::best_specialist(city, 0);
	if (civ3::cities::specialists_of(city, entertainer) > 0)
		value = plus(value, times(times(doubled(), r.happy()), 8));
	{
		const int32_t d = doubled();
		value = plus(value, times(times(times(d, reach(r)), r.happy_all_cities()), 8));
	}
	const int32_t doubles = r.doubles_happiness_of();
	if (doubles != -1) {
		const biq::Building o = building(doubles);
		value = plus(value, times(times(owner.building_counts()[u32(doubles)], o.happy()), 8));
		value = plus(value, times(times(times(owner.building_counts()[u32(doubles)], owner.city_count()), o.happy_all_cities()), 8));
	}
	value = plus(value, times(-times(doubled(), r.unhappy()), 8));
	{
		const int32_t d = doubled();
		value = plus(value, times(-times(times(d, reach(r)), r.unhappy_all_cities()), 8));
	}
	if (doubles != -1) {
		const biq::Building o = building(doubles);
		value = plus(value, times(-times(owner.building_counts()[u32(doubles)], o.unhappy()), 8));
		value = plus(value, times(-times(times(owner.building_counts()[u32(doubles)], owner.city_count()), o.unhappy_all_cities()), 8));
	}
	if (value <= 0) return 0;
	const int32_t first = random::draw(the_game().random(), 9) & 0xFFFF;
	const int32_t second = random::draw(the_game().random(), 9) & 0xFFFF;
	return plus(plus(plus(second, value), first), 1);
}

// The worth of an improvement it can build (0x00430ebf to 0x00432a87): by
// the effects of its flags, wonder and small wonder flags and fields (those
// of the improvement it gains in every city or on the continent, where it
// does), what it lacks to build it, the governor's wishes and the unit it
// makes; INT32_MIN for one the governor forbids, none for one it skips
// before valuing it.
std::optional<int32_t> Choice::improvement_value(int32_t b) {
	using namespace civ3;
	const biq::Building r = building(b);
	const auto governed = [&](uint32_t m) { return (city.governor() & m) == m; };
	const uint32_t ch = r.characteristics();
	const bool wonder = (ch & 4) == 4, small_wonder = (ch & 8) == 8;
	if (governed(0x20) && wonder) return std::nullopt;
	if (governed(0x40) && small_wonder) return std::nullopt;
	if (wonder) {
		const int32_t needs = r.required_government();
		if (needs != -1 && needs != owner.government()) return std::nullopt;
		if (r.obsolete_by() != -1 && players::has_tech(owner, r.obsolete_by())) return std::nullopt;
	}
	if (wonder && players::can_research(owner, r.obsolete_by())) return std::nullopt;
	const int32_t effective = r.gain_in_every_city() != -1 ? r.gain_in_every_city()
	                          : r.gain_on_continent() != -1 ? r.gain_on_continent()
	                                                        : b;
	const biq::Building e = building(effective);
	const uint32_t f = e.flags();
	if (f & 1) return std::nullopt;
	const int32_t size = city.population().size();
	const int32_t commerce = minus(city.tile_yields()[2], city.yields()[City::corruption]);
	const auto researching = [&] {
		return owner.research() != civ3::the_scenario().tech_count() &&
		       owner.science_rate() < owner.tax_rate() &&
		       the_scenario().rules().min_research_turns() < players::research_turns(owner, owner.research(), false);
	};
	int32_t v = 0;
	if (f & 2) {
		v = rivals_on_land > 0 ? plus(size, 8) : 1;
		const int32_t war = wars > 0 ? plus(size, 8) : 1;
		v = plus(v, plus(times(plus(size, 8), defenders_short), war));
		switch (cities::size_level(city)) {
		case 0: v = plus(v, times(size, 2)); break;
		case 1: v = plus(v, times(size, 3)); break;
		case 2: v = plus(v, times(size, 4)); break;
		}
	}
	if ((f & 4) && owner.science_rate() > 0 && owner.research() != the_scenario().tech_count()) {
		if (research_turns > the_scenario().rules().min_research_turns()) v = plus(v, times(commerce, 2));
		else v = plus(v, commerce / 2);
	}
	if (f & 8) v = plus(v, plus(times(owner.luxury_rate(), commerce), 5) / 10);
	if ((f & 0x10) && owner.tax_rate() > 0) v = plus(v, researching() ? times(commerce, 4) : commerce);
	if (f & 0x20) {
		const int32_t p = cities::pollution_from_population(city);
		if (p > 1) v = plus(v, p);
	}
	if (f & 0x40) {
		const int32_t p = cities::pollution_from_buildings(city);
		if (p > 1) v = plus(v, p);
	}
	if (f & 0x80) v = plus(v, size / 4);
	if (f & 0x100) v = plus(v, times(plus(city.yields()[City::corruption], city.yields()[City::shield_waste]), 2));
	if ((f & 0x200) && grow_needs == -1 && city.yields()[City::food_surplus] > 0)
		v = plus(v, city.yields()[City::food_surplus] == 1 ? 0x10 : 4);
	if (f & 0x400) {
		const int32_t with = cities::luxury_faces(city, true);
		v = plus(v, times(minus(with, cities::luxury_faces(city, false)), 4));
	}
	if ((f & 0x800) && grow_needs != -1) v = plus(v, 0x80);
	if ((f & 0x1000) && grow_needs != -1) v = plus(v, 0x80);
	if (f & 0x10000) v = plus(v, -(size / 2));
	if ((f & 0x20000) && foreign_on_sea > 0) v = plus(v, 2);
	if (f & 0x40000) v = plus(v, 2);
	if (f & 0x80000) {
		if (income < 0 && researching() &&
		    plus(owner.improvements_ordered()[u32(effective)], 1) < owner.city_count() / 4)
			v = plus(v, 0x20);
		else
			v = plus(v, 1);
	}
	const auto connected = [&] {
		return static_cast<uint8_t>(civ3::cities::reaches_capital(city)) &&
		       city.id() != civ3::player(u32(int32_t{city.owner()})).capital();
	};
	if (f & 0x100000) v = plus(v, connected() && water_cities != 0 ? 8 : 0x20);
	if (f & 0x200000) v = plus(v, connected() ? 8 : 0x20);
	if ((f & 0x400000) && government.war_weariness() != 0) v = plus(v, times(size / 4, 4));
	if (f & 0x800000) v = plus(v, water_tiles);
	if ((f & 0x1000000) && grow_needs == -1) v = plus(v, times(water_tiles, 2));
	if (f & 0x2000000) v = plus(v, water_tiles);

	const uint32_t w = e.wonder_flags();
	const int32_t navies = plus(plus(plus(all[11], all[17]), all[8]), all[10]);
	if (w & 1) {
		v = plus(v, plus(navies, 0x10));
		const int32_t mine = owner.cities_on_landmass()[u32(int32_t{land})];
		if (owner.city_count() == mine && tiles_of(land) < times(mine, 21)) v = plus(v, 0x20);
	}
	if ((w & 2) && contacts >= 2) v = plus(v, researching() ? times(contacts, 32) : times(contacts, 16));
	if (w & 4) v = plus(v, 1);
	if (w & (8 | 0x4000)) v = plus(v, navies);
	if (w & 0x10) v = plus(v, plus(times(owner.science_rate(), commerce), 5) / 10);
	if (w & 0x20) v = plus(v, size);
	if (w & 0x40) v = plus(v, owner.military_unit_count() / 2);
	if (w & 0x80) v = plus(v, players::improvements_maintenance(owner, owner.government()) / 2);
	if (w & 0x100) v = plus(v, 1);
	if (w & 0x200) v = plus(v, 4);
	if (w & 0x400) v = plus(v, 2);
	if ((w & 0x800) && government.war_weariness() != 0) v = plus(plus(v, owner.city_count()), 8);
	if ((w & 0x1000) && static_cast<uint8_t>(civ3::cities::is_walled_town(city))) v = plus(v, 1);
	const bool safe = wars == 0 && here[1] > 1;
	if (w & 0x2000) v = plus(v, safe ? 0x100 : 0x80);

	const uint32_t sw = e.small_wonder_flags();
	if (sw & 1) v = plus(v, owner.military_unit_count() / 8);
	if ((sw & 2) && tiles_of(land) >= 0x4b)
		v = plus(v, times(quotient(owner.city_count(), the_scenario().rules().cities_per_army(), "city_ai_choose_production"), 8));
	if (sw & 4) {
		if (players::count_wonders_with_small_flag(owner, 2, City{0}) > 0) v = plus(v, 4);
		v = plus(v, times(owner.units_by_strategy()[4], 4));
	}
	if (sw & 8) {
		const int32_t gold = plus(owner.gold_key(), owner.gold_rest()) / 20;
		v = plus(plus(v, 0x32), gold > 0x32 ? 0x32 : gold);
	}
	if (sw & 0x10) v = plus(v, safe ? 0x80 : 0x40);
	if ((sw & 0x20) && nearest < 8) {
		const City capital(id_list::object(the_city_list(), owner.capital()).as<City>());
		if (capital) {
			const Map m = map();
			const int32_t d = map::distance(m, int32_t{city.x()}, int32_t{city.y()}, int32_t{capital.x()}, int32_t{capital.y()});
			const int32_t over = minus(d, (plus(m.height(), m.width()) / 4) / 10);
			if (over > 0) v = plus(v, plus(times(over, 8), 0x20));
			else if (owner.city_count() < optimal_twice) v = plus(v, times(over, 4));
			else v = plus(v, 0x20);
		}
	}
	if (sw & 0x40) v = plus(v, times(plus(plus(plus(owner.city_count() / 4, navy_1), navy_0), 1), 16));
	if (sw & 0x80) v = plus(v, 2);
	if (sw & 0x100) v = plus(v, owner.military_unit_count() / 2);

	if (e.spaceship_part() != -1) v = plus(v, safe ? 0x80 : 0x40);
	const bool capital_city = city.id() == civ3::player(u32(int32_t{city.owner()})).capital();
	if (e.bombard_defence() > 0 && here[1] > 1) v = plus(v, capital_city ? 4 : 2);
	if (e.defence_bonus() > 0 && e.bombard_defence() <= 0 && here[1] > 1) v = plus(v, capital_city ? 0x20 : 0x10);
	if (e.naval_bombard_defence() > 0) v = plus(v, 1);
	if (e.naval_power() > 0 && e.naval_bombard_defence() <= 0) v = plus(v, 4);
	if (e.air_power() > 0) v = plus(plus(v, raiders > 0x10 ? 0x10 : raiders), 8);
	{
		const int32_t rivalry = rivals_on_land != 0 && wars != 0 ? 1 : 2;
		int32_t k = (owner.unknown_1600()[u32(int32_t{land})] & 3) ? 1 : 2;
		k = times(k, (city.status() & 8) == 8 ? 2 : 1);
		k = times(times(times(k, e.culture()), here[1] > 1 ? 2 : 1), rivalry);
		v = plus(v, times(k, 4));
	}
	if (e.culture() > 0) v = plus(v, foreign_tiles);
	v = plus(v, times(times(minus(city.tile_yields()[1], city.yields()[City::shield_waste]), e.production()), 2));
	v = happiness_value(v, e, effective);
	if (human_id(owner.id()))
		v = plus(v, quotient(owner.improvement_weights()[u32(effective)], times(owner.city_count(), 2), "city_ai_choose_production"));

	if (r.gain_in_every_city() != -1) {
		const int32_t half = owner.city_count() / 2;
		v = times(half < 1 ? 1 : half, v);
	} else if (r.gain_on_continent() != -1) {
		const int32_t half = owner.cities_on_landmass()[u32(int32_t{land})] / 2;
		v = times(half < 1 ? 1 : half, v);
	}
	const bool improvement = !wonder && !small_wonder;
	if (improvement && r.culture() > 0 && city.culture_income() == 0 && here[slot_20 != -1 ? 1 : 0] > 0)
		v = plus(v, rivals_on_land != 0 && wars != 0 ? 8 : 0x40);
	bool costed = true;
	if (!improvement && city.id() == civ3::player(u32(int32_t{city.owner()})).capital() &&
	    owner.city_count() >= 3 && here[1] >= 2 && !(owner.unknown_1600()[u32(int32_t{land})] & 3)) {
		costed = false;
		if (wars == 0 && here[1] > 1) v = times(v, 2);
	}
	if (costed) {
		const auto left = [&] {
			const int32_t l = minus(civ3::players::improvement_cost(owner, b, false),
			                        city.shields());
			return l < 0 ? 0 : minus(civ3::players::improvement_cost(owner, b, false),
			                         city.shields());
		};
		const auto net = [&] { return city.yields()[City::shields_net] < 1 ? 1 : city.yields()[City::shields_net]; };
		const int32_t turns = left() / times(net(), 2);
		if (minus(v, turns) < 0) v = 0;
		else v = plus(v, left() / -times(net(), 2));
	}
	if (!(owner.unknown_1600()[u32(int32_t{land})] & 3)) {
		if (r.gain_in_every_city() == effective || r.gain_on_continent() == effective) {
			if (f & 2) v = plus(v, v);
			if (f & 0x200) v = plus(v, v);
			v = times(plus(e.production(), 2), v) / 2;
		}
		if (wonder) {
			if (r.obsolete_by() == -1) v = times(v, 3) / 2;
			if (owner.golden_age_end() == -1 && owner.city_count() > 2 && here[1] > 1) {
				for (int32_t t = 0; t < 8; ++t) {
					const biq::Civilization civ = civ3::the_scenario().civilizations()[u32(owner.race())];
					if (!static_cast<uint8_t>(civ.has_trait(t))) continue;
					const uint32_t m = trait_flavours(t);
					if ((r.characteristics() & m) == m) v = times(v, 3) / 2;
				}
			}
		}
	}
	if ((r.flags() & 0x2000) && r.pollution() == 0) v = times(v, 3) / 2;
	if (defenders_short > 0 && (r.flags() & 2) && here[1] >= defenders_wanted) v = plus(v, v);
	if (!(city.build_never() & 2)) {
		if (here[1] == 0) v = 0;
		else if (here[1] == 1) v /= 2;
	}
	if (!improvement) {
		if (defenders_short == defenders_wanted) v = 0;
		if (city.population().size() == 1 && city.yields()[City::food_surplus] < 2) v = 0;
		if (city.yields()[City::shields_net] < 2) v = 0;
	}
	if (owner.city_count() == 1 && all[13] == 0 && !(r.flags() & 0x80000) &&
	    (!(r.flags() & 0x200) || city.culture_level() == 1 || city.yields()[City::food_surplus] > 1))
		v = 0;
	if ((r.flags() & 0x2000) &&
	    !cities::improvement_beats(city, b, best_production, best_maintenance, best_pollution))
		v = 0;
	const civ3::Game game = the_game();
	if (city.build_often() != 0 && (game.building_kinds_often()[u32(b)] & city.build_often()) != 0)
		v = owner.city_count() > 2 ? plus(v, v) : times(v, 5) / 4;
	if (city.build_never() != 0) {
		const uint32_t m = u32(game.building_kinds()[u32(b)]);
		if ((city.build_never() & m) == m) v = INT32_MIN;
	}
	if (r.flags() & 0x40000000) {
		const int32_t unit = r.unit_produced();
		if (unit != -1) {
			const int32_t every = r.unit_frequency() > 1 ? r.unit_frequency() : 1;
			const int32_t worth = cities::unit_value(city, unit);
			bool has = true;
			for (int32_t k = 0; k < 2 && has; ++k) {
				const int32_t res = r.required_resources()[u32(k)];
				if (res != -1 && !cities::has_resource(city, res)) has = false;
			}
			v = plus(v, quotient(has ? times(worth, 8) : worth, every, "city_ai_choose_production"));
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
int32_t Choice::unit_value(int32_t t) {
	using namespace civ3;
	const biq::UnitType r = type_of(t);
	const auto has = [&](int32_t a) { return biq::unit_type::has_ability(r, a); };
	const auto action = [&](uint32_t a) { return biq::unit_type::has_action(r, a); };
	const auto yes = [](bool b) { return b ? 1 : 0; };
	const auto strat = [&](int32_t k) { return (r.ai_strategies() & bit(k)) != 0; };
	const auto acts = [&](uint32_t m) { return (r.actions()[1] & m) != 0; };
	// Its moves over the road's rate, which an ability 4 type's are not.
	const auto moves = [&] {
		const int32_t per = has(4) ? 1 : the_scenario().rules().road_movement_rate();
		return quotient(biq::unit_type::max_move_points(r, own), per, "city_ai_choose_production");
	};
	const auto road_moves = [&] {
		const int32_t points = biq::unit_type::max_move_points(r, own);
		return quotient(points, the_scenario().rules().road_movement_rate(), "city_ai_choose_production");
	};
	const auto per = [&](int32_t num, int32_t of, int32_t best) {
		return quotient(times(num, of), best, "city_ai_choose_production");
	};
	const auto biggest = [&] { return r.attack() > r.movement() ? r.attack() : r.movement(); };
	const auto army = [&](int32_t k, int32_t w) {
		int32_t v = 0;
		if (acts(0x10020000)) v = plus(v, times(times(r.bombard_strength(), w), bombard_weights[k]));
		if (acts(0x10010000)) v = plus(v, times(times(r.attack(), attack_weights[k]) / attack_divisor, w));
		if (acts(0x10040000)) v = plus(v, times(times(r.attack(), strike_weights[k]) / strike_divisor, w));
		if (acts(0x10004000)) v = plus(v, times(times(biggest(), w), army_weights[k]));
		if (acts(0x10008000)) v = plus(v, times(times(biggest(), w), leader_weights[k]));
		return v;
	};
	const auto artillery = [&] { return has(0x1b) || has(0x1c) ? 1 : 0; };
	const auto special = [&] { return here[10] > 0 && has(6) ? 1 : 0; };
	int32_t v = 0;
	const auto add = [&](int32_t term, int32_t w) { v = plus(v, times(term, w)); };

	if ((strat(0) || acts(0x10004000)) && wanted[0] > 0) {
		const int32_t w = wanted[0];
		add(plus(per(r.defence(), 3, defence_0), per(r.attack(), 7, attack_0)), w);
		add(moves(), w);
		add(plus(r.operational_range() / 3, 1), w);
		add(yes(r.zone_of_control() != 0), w);
		add(yes(has(5)), w);
		const int32_t sp = special();
		add(plus(plus(has(7) ? 9 : 0, sp), 2), w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 3 : 0, w);
		const int32_t road = count_flag(0x40000) > 0 && (action(0x10000004) || action(0x10000020)) ? 1 : 0;
		add(plus(plus(r.hit_point_bonus(), road), 1), w);
		v = plus(v, army(0, w));
	}
	if ((strat(1) || acts(0x10004000)) && wanted[1] > 0) {
		const int32_t w = wanted[1];
		add(plus(per(r.defence(), 7, defence_0), per(r.attack(), 3, attack_0)), w);
		add(plus(moves(), 2), w);
		add(yes(r.zone_of_control() != 0), w);
		add(yes(has(5)), w);
		const int32_t sp = special();
		add(plus(plus(has(7) ? 9 : 0, sp), 2), w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 3 : 0, w);
		const int32_t road = count_flag(0x40000) > 0 && action(0x10000004) ? 1 : 0;
		add(plus(plus(r.hit_point_bonus(), road), 1), w);
		v = plus(v, army(1, w));
	}
	if (strat(2) && wanted[2] > 0) {
		const int32_t w = wanted[2];
		add(plus(per(r.bombard_strength(), 7, bombard_0), per(r.defence(), 3, defence_0)), w);
		add(moves(), w);
		add(r.bombard_range(), w);
		add(r.rate_of_fire(), w);
		add(yes(r.zone_of_control() != 0), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
		const int32_t a = artillery();
		add(plus(r.hit_point_bonus(), a), w);
		v = plus(v, army(2, w));
	}
	if (strat(3) && wanted[3] > 0) {
		const int32_t w = wanted[3];
		add(plus(per(r.defence(), 7, defence_0), per(r.attack(), 3, attack_0)), w);
		add(plus(moves(), 2), w);
		add(yes(r.zone_of_control() != 0), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 13 : 4, w);
		add(has(0x16) ? 5 : 2, w);
		add(r.hit_point_bonus(), w);
		v = plus(v, army(3, w));
	}
	if (strat(4) && wanted[4] > 0) {
		const int32_t w = wanted[4];
		add(10, w);
		add(plus(moves(), 3), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
		v = plus(v, army(4, w));
	}
	if (strat(5) && wanted[5] > 0) {
		const int32_t w = wanted[5];
		add(plus(per(r.bombard_strength(), 8, bombard_0), per(r.defence(), 2, defence_0)), w);
		add(moves(), w);
		add(r.bombard_range(), w);
		add(plus(r.rate_of_fire(), 1), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
		add(r.hit_point_bonus(), w);
	}
	if (strat(6) && wanted[6] > 0) {
		const int32_t w = wanted[6];
		add(plus(per(r.bombard_strength(), 7, bombard_2), per(r.defence(), 3, defence_2)), w);
		add(road_moves(), w);
		add(r.operational_range(), w);
		add(plus(r.rate_of_fire(), 1), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(yes(has(0x11)), w);
		add(yes(has(0x15)), w);
		add(has(0x16) ? 4 : 1, w);
		add(yes(action(0x30000010)), w);
		const int32_t a = artillery();
		add(plus(r.hit_point_bonus(), a), w);
	}
	if (strat(7) && wanted[7] > 0) {
		const int32_t w = wanted[7];
		add(plus(plus(per(r.defence(), 2, defence_2), per(r.attack(), 7, attack_2)), per(r.bombard_strength(), 1, bombard_2)), w);
		add(road_moves(), w);
		add(r.operational_range(), w);
		add(plus(r.rate_of_fire(), 1), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(yes(has(0x11)), w);
		add(yes(has(0x15)), w);
		add(has(0x16) ? 5 : 2, w);
		const int32_t a = artillery();
		add(plus(r.hit_point_bonus(), a), w);
	}
	if (strat(8) && wanted[8] > 0) {
		const int32_t w = wanted[8];
		add(plus(plus(per(r.bombard_strength(), 3, bombard_1), per(r.defence(), 3, defence_1)), per(r.attack(), 4, attack_1)), w);
		add(road_moves(), w);
		add(r.bombard_range(), w);
		add(r.rate_of_fire(), w);
		add(yes(r.zone_of_control() != 0), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 9 : 0, w);
		add(has(0xb) ? 0 : 1, w);
		add(has(0xc) ? 0 : 1, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
		const int32_t a = artillery();
		add(plus(r.hit_point_bonus(), a), w);
		if (acts(0x10040000)) add(times(r.attack(), strike_weights[0]) / strike_divisor, w);
	}
	if (strat(9) && wanted[9] > 0) {
		const int32_t w = wanted[9];
		add(per(r.defence(), 10, defence_2), w);
		add(road_moves(), w);
		add(plus(r.operational_range(), 2), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 12 : 3, w);
		add(yes(has(0x15)), w);
		add(has(0x16) ? 5 : 2, w);
		add(r.hit_point_bonus(), w);
	}
	// Strategies 10, 11 and 17 value a type alike, the first two with its
	// strike too.
	const auto ship = [&](int32_t k, bool strike) {
		const int32_t w = wanted[k];
		add(plus(plus(per(r.defence(), 7, defence_1), per(r.attack(), 2, attack_1)), per(r.bombard_strength(), 1, bombard_1)), w);
		add(road_moves(), w);
		add(r.bombard_range(), w);
		add(r.rate_of_fire(), w);
		add(yes(r.zone_of_control() != 0), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 9 : 0, w);
		add(has(0xb) ? 0 : 1, w);
		add(has(0xc) ? 2 : 3, w);
		add(has(0x16) ? 5 : 2, w);
		const int32_t a = artillery();
		add(plus(r.hit_point_bonus(), a), w);
		if (acts(0x10040000) && strike) add(times(r.attack(), strike_weights[0]) / strike_divisor, w);
	};
	if (strat(10) && wanted[10] > 0) ship(10, true);
	if (strat(11) && wanted[11] > 0) ship(11, true);
	// Strategies 12 to 14, 18 and 19 value a type alike, 12 and 13 with its
	// army actions too.
	const auto support = [&](int32_t k, bool armies) {
		const int32_t w = wanted[k];
		add(10, w);
		add(plus(moves(), 3), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 13 : 4, w);
		add(has(0x16) ? 5 : 2, w);
		if (!armies) return;
		if (acts(0x10004000)) add(times(biggest(), army_weights[k]), w);
		if (acts(0x10008000)) add(times(biggest(), leader_weights[k]), w);
	};
	if (strat(12) && wanted[12] > 0) support(12, true);
	if (strat(13) && wanted[13] > 0) support(13, true);
	if (strat(14) && wanted[14] > 0) support(14, false);
	if (strat(15) && wanted[15] > 0) {
		const int32_t w = wanted[15];
		add(10, w);
		add(moves(), w);
		add(plus(r.bombard_range(), 2), w);
		add(has(5) ? 2 : 1, w);
		add(has(7) ? 11 : 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
	}
	if (strat(16) && wanted[16] > 0) {
		const int32_t w = wanted[16];
		add(10, w);
		add(plus(moves(), 0x16e), w);
		add(has(7) ? 11 : 2, w);
		add(has(0x11) ? 2 : 1, w);
		add(has(0x16) ? 5 : 2, w);
	}
	if (strat(17) && wanted[17] > 0) ship(17, false);
	if (strat(18) && wanted[18] > 0) support(18, false);
	if (strat(19) && wanted[19] > 0) support(19, false);

	if (v > 0) {
		const int32_t first = random::draw(the_game().random(), 9) & 0xFFFF;
		const int32_t second = random::draw(the_game().random(), 9) & 0xFFFF;
		v = plus(plus(plus(second, v), first), 1);
	} else {
		v = 0;
	}
	if (human_id(owner.id()) && !static_cast<uint8_t>(civ3::net::is_multiplayer()))
		v = plus(v, quotient(owner.unit_weights()[u32(t)], times(owner.city_count(), 2), "city_ai_choose_production"));
	{
		const auto left = [&] {
			const int32_t l = minus(civ3::players::unit_cost(owner, t, false),
			                        city.shields());
			return l < 0 ? 0 : minus(civ3::players::unit_cost(owner, t, false),
			                         city.shields());
		};
		const auto net = [&] { return city.yields()[City::shields_net] < 1 ? 1 : city.yields()[City::shields_net]; };
		const int32_t turns = left() / times(net(), 2);
		if (minus(v, turns) < 0) v = 0;
		else v = plus(v, left() / -times(net(), 2));
	}
	const bool rich = contacts > 0 && owner.city_count() > 2;
	if (t == slot_20) {
		if (here[1] == 0) {
			v = rich ? times(v, 4) : plus(v, v);
		} else if (here[1] == 1) {
			if (rich) v = city.id() == civ3::player(u32(int32_t{city.owner()})).capital() ? times(v, 3) : plus(v, v);
			else v = times(v, 3) / 2;
		} else if (defenders_short == defenders_wanted) {
			v = rich ? times(v, 3) / 2 : times(v, 5) / 4;
		}
	}
	if (strat(13) && !(the_game().flags() & 0x400) && site) {
		const int32_t settlers = plus(owner.city_count(), all[13]);
		if (settlers <= plus(owner.city_count() > 1 ? 1 : 0, 2) || here[1] > 0) v = plus(v, v);
	}
	if (acts(0x10004000)) {
		const double ratio =
			static_cast<double>(armies_2) / (static_cast<double>(armies_1) * static_cast<double>(::source_literals::float_16.get()));
		const double scale =
			ratio + static_cast<double>(::source_literals::float_1_b.get()) * static_cast<double>(::civ3::source_literals::float_half.get());
		v = civ3::ftol(scale * static_cast<double>(v));
	}
	if (owner.golden_age_end() == -1 && owner.city_count() > 2 && (here[1] > 1 || strat(1)) && has(0xf) &&
	    owner.unit_type_counts()[u32(t)] < plus(owner.city_count(), 1) / 2)
		v = times(v, 5) / 4;
	if (city.population().size() <= r.population_cost()) {
		const int32_t needed = count_flag(0x200) > 0 || city.culture_level() == 1 ? 1 : 2;
		if (city.yields()[City::food_surplus] < needed) v = 0;
		else if (city.population().size() < r.population_cost()) v = times(v, 3) / 4;
		else v = times(v, 7) / 8;
	}
	if (!strat(0) && !strat(1) && !strat(13) && income < 0 && spare_support == 0) {
		const bool researching = owner.research() != civ3::the_scenario().tech_count() &&
		                         owner.science_rate() < owner.tax_rate() &&
		                         the_scenario().rules().min_research_turns() <
		                             players::research_turns(owner, owner.research(), false);
		if (researching) v = 0;
	}
	const civ3::Game game = the_game();
	if (city.build_often() != 0 && (game.unit_type_kinds_often()[u32(t)] & city.build_often()) != 0)
		v = owner.city_count() > 2 ? plus(v, v) : times(v, 5) / 4;
	if (city.build_never() != 0) {
		const uint32_t m = u32(game.unit_type_kinds()[u32(t)]);
		if ((city.build_never() & m) == m) v = INT32_MIN;
	}
	if (slot_68) {
		const uint8_t asked = r.unit_class() != 0 ? slot_68_b : slot_68_a;
		if (asked && city.counts_unit(Unit::none(), t) != 0)
			v = civ3::ftol(static_cast<double>(v) * static_cast<double>(::source_literals::float_4_b.get()));
	}
	return v;
}

} // namespace

namespace civ3::cities {

// What an AI city should build next (C3X's City_ai_choose_production), into
// `out`: the improvement or unit type of the highest worth, the last of
// equal ones, by Choice. `out`'s type is 0 where it can build nothing.
void choose_production(City city, gaddr<CityOrder> out) {
	Choice choice(city);
	choice.count();
	choice.want();
	const CityOrder order = CityOrder(out);
	order.type() = City::nothing;
	int32_t best = INT32_MIN;
	for (int32_t b = 0; b < the_scenario().building_count(); ++b) {
		if (!can_build_improvement(city, b, 1)) continue;
		const std::optional<int32_t> v = choice.improvement_value(b);
		if (!v || *v < best) continue;
		best = *v;
		order.type() = City::improvement;
		order.id() = b;
	}
	for (int32_t t = 0; t < the_scenario().unit_type_count(); ++t) {
		if (!can_build_unit(city, t, true, 1, false)) continue;
		const int32_t v = choice.unit_value(t);
		if (v < best) continue;
		best = v;
		order.type() = City::unit;
		order.id() = t;
	}
}

} // namespace civ3::cities

namespace civ3::players {

// The enemies' air units with a bombard strength that the player sees and
// that its nearest city is within their range of (0x00449db0).
int32_t raiders_in_range(Player p) {
	const IdList units = the_unit_list();
	int32_t n = 0;
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (!u || !civ3::players::is_enemy_unit(p, u)) continue;
		const biq::UnitType r = type_of(u.type());
		if (r.unit_class() != 2 || r.bombard_strength() <= 0) continue;
		if (!units::is_visible_to(u, p.id(), 1u)) continue;
		civ3::map::nearest_city(u.x(), u.y(), p.id(), -1, -1, -1, civ3::City(0));
		if (civ3::map::nearest_city_steps() <= type_of(u.type()).operational_range()) ++n;
	}
	return n;
}

// The player's units of an AI strategy on the landmass, but for those that
// escort others; in a network game, a person's count those that escort
// too, and not those on a tile with more units of filter 0 than of 6.
int32_t units_of_strategy_on(Player p, int32_t strategy, int32_t landmass) {
	const IdList units = the_unit_list();
	const auto person = [&] { return static_cast<uint8_t>(civ3::net::is_multiplayer()) && human_id(p.id()); };
	int32_t n = 0;
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (!u || u.owner() != p.id() || !(type_of(u.type()).ai_strategies() & bit(strategy))) continue;
		if (person()) {
			const int32_t six = units::count_at(u, 6u, -1, -1, -1);
			const int32_t any = units::count_at(u, 0u, -1, -1, -1);
			if (any != six && any - six >= 0) continue;
		}
		if (!person() && static_cast<uint8_t>(civ3::units::has_escorters(u))) continue;
		const Map map = the_map();
		if (map::tile(map, index_of(map, u.x(), u.y())).get_landmass() == landmass) ++n;
	}
	return n;
}

// The most ships of ability 0x10 that a rival played by a person has and
// orders, of those with ability 0x14 or of those without, by `armed`'s low
// byte.
int32_t rivals_navy(Player p, uint32_t armed) {
	const civ3::Game game = the_game();
	int32_t most = 0;
	for (int32_t q = 1; q < 32; ++q) {
		const Player r = player_at(q);
		const uint32_t b = bit(r.id());
		if (!(game.player_bits() & b) || q == p.id() || !(game.human_players() & b)) continue;
		int32_t n = 0;
		for (int32_t t = 0; t < civ3::the_scenario().unit_type_count(); ++t) {
			if (!biq::unit_type::has_ability(type_of(t), 0x10)) continue;
			if (static_cast<uint8_t>(armed) != (biq::unit_type::has_ability(type_of(t), 0x14) ? 1 : 0)) continue;
			n = plus(plus(r.unit_type_counts()[u32(t)], n), r.units_ordered()[u32(t)]);
		}
		if (most < n) most = n;
	}
	return most;
}

} // namespace civ3::players

namespace civ3::cities {

// The cheapest unit for its owner that the city can build (as the AI's
// choice asks, those it may upgrade too), of the defenders (strategy bit 1)
// and, cheaper still, of the attackers (bit 0), into `out`, which takes no
// order without one.
void cheapest_defender_order(City city, CityOrder out) {
	out.type() = City::nothing;
	int32_t cheapest = 99999;
	for (int32_t s : {1, 0}) {
		for (int32_t t = 0; t < civ3::the_scenario().unit_type_count(); ++t) {
			if (!can_build_unit(city, t, true, 1, 0u) || !strategy(t, s)) continue;
			const int32_t cost = civ3::players::unit_cost(player_at(city.owner()), t, false);
			if (cost >= cheapest) continue;
			cheapest = cost;
			out.type() = City::unit;
			out.id() = t;
		}
	}
}

// The luxuries it has (at most 11), and with an improvement that makes them
// make more faces happy (one whose obsolete_by tech its owner lacks), or by
// `marketplace`, the faces they make there.
int32_t luxury_faces(City city, bool marketplace) {
	int32_t luxuries = 0;
	for (int32_t i = 0; i < civ3::the_scenario().resource_count(); ++i) {
		if (!has_resource(city, i)) continue;
		const biq::Resource good = civ3::the_scenario().resources()[u32(i)];
		if (civ3::biq::resource::is_luxury(good) && luxuries < 11) ++luxuries;
	}
	int32_t markets = 0;
	for (int32_t b = 0; b < civ3::the_scenario().building_count(); ++b) {
		if (!has_improvement(city, b, true)) continue;
		const int32_t tech = building(b).obsolete_by();
		if (tech >= 0 && players::has_tech(player_at(city.owner()), tech)) continue;
		if (building(b).flags() & biq::Building::increases_luxury_trade) ++markets;
	}
	if (markets <= 0 && !marketplace) return luxuries;
	return ::civ3::source_literals::marketplace_luxury_faces.get()[u32(luxuries)];
}

// The defenders the city lacks (slot 0x5c's want less those on its tile of
// the type's kind, strategy 1 for one of it, else 0, as strong as the
// type's defence), or 0; -1 for any type. The walk of its tile's units
// keeps its `next` in the argument's slot, as the original's does.
int32_t defenders_short(City city, int32_t type) {
	int32_t type_slot_storage = type;
	const int32_t kind = type != -1 && strategy(type, 1) ? 1 : 0;
	const Map map = the_map();
	int32_t n = 0;
	if (city.x() >= 0 && city.x() < map.width() && city.y() >= 0 && city.y() < map.height()) {
		const IdList units = the_unit_list();
		const units::Stack walk{civ3::local_view<int32_t>(type_slot_storage).ptr()};
		for (int32_t id = walk.first(map::tile(map, index_of(map, city.x(), city.y()))); id != -1; id = walk.after()) {
			const Unit u = find_unit(units, id);
			if (!u || !(type_of(u.type()).ai_strategies() & bit(kind))) continue;
			if (type == -1 || type_of(type).defence() <= units::defence_strength(u)) ++n;
		}
	}
	if (minus(static_cast<int32_t>(city.defenders_wanted()), n) < 0) return 0;
	return minus(static_cast<int32_t>(city.defenders_wanted()), n);
}

// What a unit type is worth to the city (0x0042c030): its strengths and
// abilities, and its cost against the owner's treasury (on the x87).
int32_t unit_value(City city, int32_t type) {
	const biq::UnitType r = type_of(type);
	const int32_t attack = r.attack(), defence = r.defence();
	int32_t moves = r.movement();
	if (biq::unit_type::has_ability(r, 4)) moves = times(moves, 3);
	const int32_t range = r.operational_range(), zone = r.zone_of_control();
	const bool a5 = biq::unit_type::has_ability(r, 5), a7 = biq::unit_type::has_ability(r, 7),
	           a11 = biq::unit_type::has_ability(r, 0x11), a16 = biq::unit_type::has_ability(r, 0x16);
	const uint32_t acts = r.actions()[1], s = r.ai_strategies();
	int32_t v = plus(plus(plus(range / 3, a5 ? 1 : 0), zone != 0 ? 1 : 0), times(plus(plus(moves, attack), defence), 5));
	v = plus(plus(plus(v, a7 ? 9 : 0), a11 ? 1 : 0), a16 ? 3 : 0);
	v = plus(v, (acts & 0x10004000) ? 2 : 0);
	v = plus(v, times(plus(int32_t((s >> 13) & 1), int32_t((s >> 12) & 1)), 4));
	v = plus(plus(plus(plus(v, (acts & 0x10040000) ? 4 : 0), (acts & 0x10010000) ? 4 : 0), (acts & 0x10020000) ? 2 : 0),
	         (acts & 0x10008000) ? 2 : 0);
	v = plus(v, r.hit_point_bonus());
	const int32_t cost = r.shield_cost() / 10;
	int32_t gold = plus(civ3::player(u32(int32_t{city.owner()})).gold_rest(),
	                    civ3::player(u32(int32_t{city.owner()})).gold_key());
	if (gold < 1) gold = 1;
	const double ratio = static_cast<double>(cost) / static_cast<double>(gold);
	if (ratio >= static_cast<double>(::civ3::source_literals::float_1.get())) return plus(times(cost, 10), v);
	return ratio < static_cast<double>(::source_literals::float_0_3_b.get()) ? plus(cost, v) : plus(times(cost, 5), v);
}

} // namespace civ3::cities

namespace civ3::cities {

// The AI's choice of the city's production, its slot 0x58: its queue
// cleared, the unit it builds kept where the screen's player has chosen to
// repeat it (in a network game, from the owner's received preference) and
// the governor lets it, the cheapest defender where
// `ask` and no unit of filter 6 defends it (or one does a young city of a
// small peaceful empire) and the governor does not forbid it, else
// choose_production's. The orders stay in the original's frame: the
// order that city_get_order gives at 8 and 4 below the entry esp, and the
// one chosen at 0x10; the calls are below its frame.
void ai_set_production(City city, uint32_t ask) {

	civ3::storage_t<int32_t> was_id_storage{};
	civ3::storage_t<int32_t> was_type_storage{};
	const gaddr<int32_t> was_type = civ3::local_view<int32_t>(was_type_storage).ptr(), was_id = civ3::local_view<int32_t>(was_id_storage).ptr();
	civ3::storage_t<CityOrder> chosen_storage{};
	const gaddr<CityOrder> chosen = civ3::local_view<CityOrder>(chosen_storage).ptr();
	civ3::cities::get_order(city, was_type, was_id);
	const int32_t unit = civ3::deref(was_type) == 2 ? civ3::deref(was_id).get() : -1;
	set_production(city, 0, -1, 0u);
	city.queue_count() = civ3::clamp_int(0, 0, 9);
	for (uint32_t i = 0; i < 9; ++i) {
		city.queue()[i].type() = 0;
		city.queue()[i].id() = -1;
	}
	const int32_t defenders = map::count_units_at(int32_t{city.x()}, int32_t{city.y()}, 6u, -1, 0, -1);
	const CityOrder order = CityOrder(chosen);
	const auto keep = [&] {
		if (unit == -1 || !can_build_unit(city, unit, true, 0, false)) return false;
		order.type() = City::unit;
		order.id() = unit;
		return true;
	};
	const auto cheapest = [&] {
		if (!static_cast<uint8_t>(ask) || (city.build_never() & 3)) return false;
		if (defenders != 0) {
			if (defenders != 1 || civ3::player(u32(int32_t{city.owner()})).city_count() >= 3 ||
			    city.population().size() != 1 || city.food() != 0 || city.yields()[City::shields_net] <= 1 ||
			    players::war_count(player_at(city.owner()), true) != 0)
				return false;
		}
		cities::cheapest_defender_order(city, CityOrder(chosen));
		return true;
	};
	const bool networked = static_cast<uint8_t>(civ3::net::is_multiplayer()) &&
	                       human_id(civ3::player(u32(int32_t{city.owner()})).id());
	bool done;
	if (!networked)
		done = (city.owner() == civ3::the_main_screen().screen_player() && (city.governor() & 0x10) != 0x10 &&
		        (the_game().preferences() & Game::repeat_unit_production) && keep()) ||
		       cheapest();
	else
		done = (player_at(city.owner()).repeat_unit_production() != 0 && (city.governor() & 0x10) != 0x10 && keep()) || cheapest();
	if (!done) choose_production(city, chosen);
	set_production(city, order.type(), order.id(), 0u);
}

// The defenders it wants, its slot 0x5c: 2 to 4 by its size's level, one
// more for each wonder it has that its owner's government and techs let
// work, half as many again in a capital of three cities or more, the
// foreign tiles of its area where it has culture_level above 1, and by the
// game's rules (flags 0x400, 0x800, 0x1000, 0x2000, 0x24000) with units of
// filters 0x12 and 0x13 there. The rules' part calls higher, as the
// original's frame loses two registers before it.
int32_t defenders_wanted(City city) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const int32_t size = city.population().size();
	const int32_t level = size > civ3::the_scenario().rules().city_level_max_size()[1] ? 2
	                      : size > civ3::the_scenario().rules().city_level_max_size()[0] ? 1
	                                                                                           : 0;
	int32_t n = plus(level, 2);
	const int32_t own = city.owner();
	for (int32_t b = 0; b < civ3::the_scenario().building_count(); ++b) {
		const biq::Building r = building(b);
		if ((r.characteristics() & 4) != 4 || !has_improvement(city, b, false)) continue;
		const Player p = player_at(own);
		if (r.required_government() != -1 && r.required_government() != p.government()) continue;
		if (r.obsolete_by() != -1 && players::has_tech(p, r.obsolete_by())) continue;
		++n;
	}
	if (city.id() == civ3::player(u32(own)).capital() && civ3::player(u32(own)).city_count() >= 3)
		n = times(n, 3) / 2;
	if (city.culture_level() > 1) {
		int32_t foreign = 0;
		const Map map = the_map();
		for (int32_t k = 1; k < 21; ++k) {
			map::neighbor_offset(k, dx, dy);
			const int32_t x = map::wrap_x(map, plus(int32_t{city.x()}, civ3::deref(dx)));
			const int32_t y = map::wrap_y(map, plus(int32_t{city.y()}, civ3::deref(dy)));
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const uint8_t t = static_cast<uint8_t>(map::tile(map, index_of(map, x, y)).get_territory());
			if (t != city.owner() && t != 0) ++foreign;
		}
		if (n <= foreign) n = foreign;
	}
	const uint32_t rules = the_game().flags();
	if (rules & 0x400) n = times(n, 2);
	const auto at = [&](uint32_t filter) {
		return map::count_units_at(int32_t{city.x()}, int32_t{city.y()}, filter, -1, -1, -1);
	};
	if (rules & 0x800) {
		if (at(0x12) > 0) n = times(n, 2);
	} else if (rules & 0x1000) {
		n = times(plus(at(0x12), 2), n) / 2;
	}
	if (rules & 0x2000) {
		const Map map = the_map();
		if (static_cast<uint8_t>(map::tile(map, index_of(map, city.x(), city.y())).has_victory_location()))
			n = times(n, 2);
	}
	if ((rules & 0x24000) && at(0x13) > 0) return times(n, 2);
	return n;
}

// Its slot 0x50: the costliest improvement or unit type it can build (of
// improvements, none of flag 1, small wonder flag 0x20 or, in the capital,
// flag 0x100), the last of equal ones. With none, the order's type is 0 and
// its id what the original's frame holds 8 below the entry esp. The unit
// types' part calls higher, as the original's frame loses a register before
// it.
void build_costliest(City city) {

	civ3::storage_t<int32_t> id_storage{};
	int32_t best = 0, type = 0, id = civ3::local_view<int32_t>(id_storage);
	const Player p = player_at(city.owner());
	for (int32_t b = 0; b < civ3::the_scenario().building_count(); ++b) {
		if (!can_build_improvement(city, b, 1)) continue;
		const biq::Building r = building(b);
		if ((r.flags() & 1) || (r.small_wonder_flags() & 0x20)) continue;
		if (city.id() == civ3::player(u32(int32_t{city.owner()})).capital() && (r.flags() & 0x100)) continue;
		const int32_t cost = civ3::players::improvement_cost(p, b, false);
		if (best > cost) continue;
		best = cost, type = City::improvement, id = b;
	}
	for (int32_t t = 0; t < civ3::the_scenario().unit_type_count(); ++t) {
		if (!can_build_unit(city, t, true, 0, false)) continue;
		const int32_t cost = civ3::players::unit_cost(p, t, false);
		if (best > cost) continue;
		best = cost, type = City::unit, id = t;
	}
	set_production(city, type, id, 0u);
}

// The cheapest unit type of the best of a kind it can build (-1 for none):
// its slot 0x1c, of strategy 0 by attack; its slot 0x20, draftable ones for
// `draftable` (of any strategy for a person's), else of strategy 1 or, with
// `offence`, strategy 0 too, by defence, a defender winning a tie of cost
// with `offence`; its slot 0x24, of strategy 8 by attack and defence.
int32_t best_attacker(City city) {
	const int32_t count = civ3::the_scenario().unit_type_count();
	int32_t most = 0;
	for (int32_t t = 0; t < count; ++t)
		if (can_build_unit(city, t, true, 0, false) && strategy(t, 0) && type_of(t).attack() > most)
			most = type_of(t).attack();
	int32_t cheapest = INT32_MAX, best = -1;
	for (int32_t t = 0; t < count; ++t) {
		if (!can_build_unit(city, t, true, 0, false) || !strategy(t, 0) || type_of(t).attack() != most) continue;
		const int32_t cost = civ3::players::unit_cost(player_at(city.owner()), t, false);
		if (cost < cheapest) cheapest = cost, best = t;
	}
	return best;
}

int32_t best_defender(City city, uint32_t draftable, uint32_t offence) {
	const bool drafted = static_cast<uint8_t>(draftable) != 0, any = static_cast<uint8_t>(offence) != 0;
	const auto fits = [&](int32_t t) {
		if (drafted && !biq::unit_type::has_ability(type_of(t), biq::UnitType::draftable)) return false;
		if (!can_build_unit(city, t, true, 0, false)) return false;
		if (drafted && human_id(civ3::player(u32(int32_t{city.owner()})).id())) return true;
		return strategy(t, 1) || (any && strategy(t, 0));
	};
	const int32_t count = civ3::the_scenario().unit_type_count();
	int32_t most = 0;
	for (int32_t t = 0; t < count; ++t)
		if (fits(t) && type_of(t).defence() > most) most = type_of(t).defence();
	int32_t cheapest = INT32_MAX, best = -1;
	for (int32_t t = 0; t < count; ++t) {
		if (!fits(t) || type_of(t).defence() != most) continue;
		const int32_t cost = civ3::players::unit_cost(player_at(city.owner()), t, false);
		if (cost < cheapest || (any && cost == cheapest && strategy(t, 1))) cheapest = cost, best = t;
	}
	return best;
}

int32_t best_warship(City city) {
	const int32_t count = civ3::the_scenario().unit_type_count();
	const auto power = [&](int32_t t) { return plus(type_of(t).defence(), type_of(t).attack()); };
	int32_t most = 0;
	for (int32_t t = 0; t < count; ++t)
		if (can_build_unit(city, t, true, 0, false) && strategy(t, 8) && most < power(t)) most = power(t);
	int32_t cheapest = INT32_MAX, best = -1;
	for (int32_t t = 0; t < count; ++t) {
		if (!can_build_unit(city, t, true, 0, false) || !strategy(t, 8) || power(t) != most) continue;
		const int32_t cost = civ3::players::unit_cost(player_at(city.owner()), t, false);
		if (cost < cheapest) cheapest = cost, best = t;
	}
	return best;
}

} // namespace civ3::cities


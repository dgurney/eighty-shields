// What a player's turn asks of it (civ3/include/civ3/game/player.h): whether
// a tech can be reached, its research and capital set, which units count as
// its enemies', its cities' slot 0x4c, and the AI's picks of its best land
// unit, of a tech to take from another, of the city an uprising's message
// names and of a rival's city to sabotage or turn by propaganda.

#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

#include <cstdint>

namespace {

using civ3::City;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
constexpr uint32_t none = 0xFFFFFFFFu;
// A city's order of an improvement; the improvement flag that makes
// propaganda harder [guess: a courthouse-like flag].
constexpr int32_t order_improvement = 1;
constexpr uint32_t propaganda_flag = 0x80;
// The distance below which an uprising's camp is near a city; none found.
constexpr int32_t camp_near = 10, far = 9999;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

UnitType unit_type(int32_t t) { return civ3::the_scenario().unit_types()[u32(t)]; }
civ3::biq::Tech tech(int32_t t) { return civ3::the_scenario().techs()[u32(t)]; }
int32_t tech_count() { return civ3::the_scenario().tech_count(); }
bool knows(const Player& p, int32_t t) {
	return (static_cast<uint32_t>(civ3::the_game().per_tech_1()[u32(t)].get()) & bit(p.id())) != 0;
}
bool player_in_game(int32_t id) { return (civ3::the_game().player_bits() & bit(id)) != 0; }

// The tile at (x, y), by the index the original inlines.
Tile tile_at(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
	return civ3::map::tile(map, static_cast<int32_t>(index));
}

CIV3_GLOBAL(nearest_distance, nearest_city_distance, int32_t);

// A signed division as the original's idiv, which traps on a zero divisor
// and on the one overflow.
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (b == -1 && a == INT32_MIN)) civ3::divide_error(fn);
	return a / b;
}

} // namespace

namespace civ3::players {

// A tech is reachable where it is none, known, or of an era with each of its
// prerequisites reachable.
bool tech_reachable(Player p, int32_t t) {
	if (t == -1) return true;
	if (t != tech_count() && knows(p, t)) return true;
	if (tech(t).era() == -1) return false;
	for (uint32_t i = 0; i < 4; ++i)
		if (!tech_reachable(p, tech(t).prerequisites()[i])) return false;
	return true;
}

// A new research starts with no bulbs and no turns; the original leaves eax
// the tech where it was the research already, else 0.
int32_t set_research(Player p, int32_t t) {
	if (t == p.research()) return t;
	p.research() = t;
	p.research_bulbs() = 0;
	p.research_turns() = 0;
	return 0;
}

// Its at_war byte toward the unit's owner, or toward the barbarians for a
// unit of hidden nationality where it is a civilization other than the
// owner.
uint8_t is_enemy_unit(Player p, Unit u) {
	const int32_t id = p.id();
	if (units::has_ability(u, UnitType::hidden_nationality) && id != -1 && id != 0 && id != u.owner())
		return p.at_war()[0];
	return p.at_war()[u32(u.owner())];
}

// The capital set, or none; with one, the trade network's resources
// recomputed and the players in the game with an embassy or a spy with it
// shown its tile.
void set_capital(Player p, City city) {
	if (!city) {
		p.capital() = -1;
		return;
	}
	p.capital() = city.id();
	civ3::trade_net::recompute_resources(civ3::the_trade_net(), false);
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p.id()) continue;
		const Player other = player(u32(q));
		if (!player_in_game(other.id())) continue;
		if (p.embassy()[u32(q)] || p.spy()[u32(q)]) reveal_tile(other, city.x(), city.y());
	}
}

// Each of its cities' rush_unit (their slot 0x4c), the list read anew after
// each.
void cities_rush_unit(Player p) {
	for (int32_t i = 0; i <= the_city_list().last(); ++i)
		if (const City city = find_city(the_city_list(), i); city && int32_t{city.owner()} == p.id())
			city.rush_unit();
}

// The land unit type it can build and has a unit of with the best of three
// times the attack, twice the defence and the bombard, with twice the moves
// added where that is above none, if that is above none; -1 for none.
int32_t best_unit(Player p) {
	int32_t best = 0, best_type = -1;
	for (int32_t t = 0; t < civ3::the_scenario().unit_type_count(); ++t) {
		if (unit_type(t).unit_class() != UnitType::land) continue;
		if (!can_build_unit(p, t, 0, false)) continue;
		const IdList units = the_unit_list();
		const int32_t last = units.last();
		for (int32_t i = 0; i <= last; ++i) {
			const Unit u = find_unit(units, i);
			if (!u || u.type() != t || u.owner() != p.id()) continue;
			const UnitType r = unit_type(t);
			int32_t score = static_cast<int32_t>(u32(r.attack()) * 3 + u32(r.defence()) * 2 + u32(r.bombard_strength()));
			if (score > 0) score = static_cast<int32_t>(u32(score) + u32(r.movement()) * 2);
			if (score > best) {
				best = score;
				best_type = t;
			}
			break;
		}
	}
	return best_type;
}

// Its units of a type with the AI strategy on the landmass.
int32_t strategy_units_on(Player p, int32_t strategy, int32_t landmass) {
	int32_t count = 0;
	for (int32_t i = 0; i <= the_unit_list().last(); ++i) {
		const Unit u = find_unit(the_unit_list(), i);
		if (!u || u.owner() != p.id()) continue;
		if (!(unit_type(u.type()).ai_strategies() & bit(strategy))) continue;
		if (tile_at(u.x(), u.y()).get_landmass() == landmass) ++count;
	}
	return count;
}

// The tech other knows that it can research and values most (slot 0x54, as
// its own research's), above none; -1 for none.
int32_t best_tech_from(Player p, int32_t other) {
	int32_t best = 0, best_tech = -1;
	for (int32_t t = 0; t < tech_count(); ++t) {
		if (!can_research(p, t)) continue;
		if (!has_tech(player(u32(other)), t)) continue;
		const int32_t v = static_cast<int32_t>(p.tech_value(t, false, false));
		if (v > best) {
			best = v;
			best_tech = t;
		}
	}
	return best_tech;
}

// The city near a barbarian camp of the landmass (any for -1) that an
// uprising's message names: of the cities find_nearest_city finds for it
// on the camp's landmass, the nearest within 10. Its tribe into `tribe`,
// where given, -1 for none.
City city_for_message(Player p, int32_t landmass, gaddr<int32_t> tribe) {
	if (tribe) deref(tribe) = -1;
	int32_t best = far;
	City found{0};
	const Map map = the_map();
	for (uint32_t i = 0; i < (u32(map.tile_count()) & 0xFFFF); ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t y = quotient(static_cast<int32_t>(i), half, "player_city_for_message");
		const int32_t x = static_cast<int32_t>(u32(y & 1) + u32(static_cast<int32_t>(i) % half) * 2);
		if (landmass != -1 && tile_at(x, y).get_landmass() != landmass) continue;
		if (!tile_at(x, y).has_camp(0u)) continue;
		const int32_t on = tile_at(x, y).get_landmass();
		const City city = map::nearest_city(static_cast<int32_t>(u32(x) & 0xFFFF), static_cast<int32_t>(u32(y) & 0xFFFF), p.id(), on, none, none, City(0));
		if (!city || nearest_distance() >= camp_near || nearest_distance() >= best) continue;
		if (tribe)
			deref(tribe) =
			    static_cast<int16_t>(tile_at(x, y).get_barbarian_tribe());
		best = nearest_distance();
		found = city;
	}
	return found;
}

// The target's city with the most stored shields toward its order, 16 times
// for a spaceship part and 4 times for a wonder; -1 for none above none.
int32_t ai_sabotage_target(Player, int32_t target) {
	int32_t best = 0;
	City found{0};
	for (int32_t i = 0; i <= the_city_list().last(); ++i) {
		const City city = find_city(the_city_list(), i);
		if (!city || int32_t{city.owner()} != target) continue;
		int32_t v = city.shields();
		if (city.order().type() == order_improvement) {
			const biq::Building b = civ3::the_scenario().buildings()[u32(city.order().id())];
			if (b.spaceship_part() != -1) v = static_cast<int32_t>(u32(v) << 4);
			if (b.characteristics() & biq::Building::wonder) v = static_cast<int32_t>(u32(v) << 2);
		}
		if (v > best) {
			best = v;
			found = city;
		}
	}
	return found ? found.id().get() : -1;
}

// The target's city most open to its propaganda: its citizens and those of
// its race, by a thousand over the distance to its nearest city; more where
// no unit is there and less the more units are; less for a capital, a city
// with an improvement of flag 0x80 and one celebrating, more for one in
// civil disorder. -1 for none above none.
int32_t ai_propaganda_target(Player p, int32_t target) {
	int32_t best = 0;
	City found{0};
	for (int32_t i = 0; i <= the_city_list().last(); ++i) {
		const City city = find_city(the_city_list(), i);
		if (!city || int32_t{city.owner()} != target) continue;
		const int32_t ours = civ3::cities::count_citizens_of_race(city, p.race());
		int32_t v = static_cast<int32_t>(u32(city.population().size()) + u32(ours));
		civ3::map::nearest_city(int32_t{city.x()}, int32_t{city.y()}, p.id(), static_cast<int32_t>(none), static_cast<int32_t>(none), static_cast<int32_t>(none), civ3::City(0));
		v = quotient(times(v, 1000), nearest_distance(), "player_ai_propaganda_target");
		const int32_t units =
		    civ3::map::count_units_at(int32_t{city.x()}, int32_t{city.y()}, 4, static_cast<int32_t>(none), 0, static_cast<int32_t>(none));
		if (units == 0) v = times(v, 3) / 2;
		else if (units == 2) v = times(v, 3) / 4;
		else if (units == 3) v = times(v, 2) / 3;
		else if (units >= 4) v /= 2;
		if (city.id() == player(city.owner()).capital())
			v /= 2;
		if (static_cast<uint32_t>(civ3::cities::count_improvements_with_flag(city, propaganda_flag))) v = times(v, 2) / 3;
		if (city.status() & City::celebrating) v = times(v, 3) / 4;
		if (city.status() & City::civil_disorder) v = times(v, 3) / 2;
		if (v > best) {
			best = v;
			found = city;
		}
	}
	return found ? found.id().get() : -1;
}

} // namespace civ3::players

namespace civ3::units {

// A nuclear weapon (ability 0x10), or a bombard of a cruise missile (3).
bool has_military_ability(Unit u) {
	if (has_ability(u, UnitType::nuclear)) return true;
	return unit_type(u.type()).bombard_strength() > 0 && has_ability(u, UnitType::cruise_missile);
}

} // namespace civ3::units


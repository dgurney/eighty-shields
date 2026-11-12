// What a player's turn asks of it (civ3/include/civ3/game/player.h): whether
// a tech can be reached, its research and capital set, which units count as
// its enemies', its cities' slot 0x4c, and the AI's picks of its best land
// unit, of a tech to take from another, of the city an uprising's message
// names and of a rival's city to sabotage or turn by propaganda.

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
#include "civ3/override.h"

#include <cstdint>

CIV3_HAND_WRITTEN(trade_net_recompute_resources);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_RECOMPILED(count_units_at);
CIV3_RECOMPILED(city_count_citizens_of_race);
CIV3_RECOMPILED(city_count_improvements_with_flag);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
// The unit abilities that hide a unit's nationality (its owner taken for the
// barbarians) and that make a unit military with those of bombard and the
// ability 3.
constexpr int32_t ability_hidden_nationality = 0x11, ability_military = 0x10, ability_bombard = 3;
// A city's order of an improvement; the city statuses and the improvement
// flag that make propaganda harder or easier [guess: civil disorder,
// resistance, a courthouse-like flag].
constexpr int32_t order_improvement = 1;
constexpr uint32_t status_1 = 0x1, status_2 = 0x2, propaganda_flag = 0x80;
// The distance below which an uprising's camp is near a city; none found.
constexpr int32_t camp_near = 10, far = 9999;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

UnitType unit_type(const Cpu& c, int32_t t) { return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)]; }
civ3::biq::Tech tech(const Cpu& c, int32_t t) { return civ3::Ptr<civ3::biq::Tech>(c.mem, civ3::globals::scenario_techs)[u32(t)]; }
int32_t tech_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_tech_count); }
bool knows(const Cpu& c, const Player& p, int32_t t) {
	return (static_cast<uint32_t>(civ3::the_game(c).per_tech_1()[u32(t)].get()) & bit(p.id())) != 0;
}
bool in_game(const Cpu& c, int32_t id) { return (civ3::the_game(c).player_bits() & bit(id)) != 0; }

// The tile at (x, y), by the index the original inlines.
Tile tile_at(Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
	return civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
}

int32_t nearest_distance(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::nearest_city_distance); }

// A signed division as the original's idiv, which traps on a zero divisor
// and on the one overflow.
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (b == -1 && a == INT32_MIN)) civ3::divide_error(c, fn);
	return a / b;
}

} // namespace

namespace civ3::players {

// A tech is reachable where it is none, known, or of an era with each of its
// prerequisites reachable.
bool tech_reachable(rc::Cpu& c, Player p, int32_t t) {
	if (t == -1) return true;
	if (t != tech_count(c) && knows(c, p, t)) return true;
	if (tech(c, t).era() == -1) return false;
	for (uint32_t i = 0; i < 4; ++i)
		if (!direct<tech_reachable>(c, p, tech(c, t).prerequisites()[i])) return false;
	return true;
}

// A new research starts with no bulbs and no turns; the original leaves eax
// the tech where it was the research already, else 0.
int32_t set_research(rc::Cpu&, Player p, int32_t t) {
	if (t == p.research()) return t;
	p.research() = t;
	p.research_bulbs() = 0;
	p.research_turns() = 0;
	return 0;
}

// Its at_war byte toward the unit's owner, or toward the barbarians for a
// unit of hidden nationality where it is a civilization other than the
// owner.
uint8_t is_enemy_unit(rc::Cpu& c, Player p, Unit u) {
	const int32_t id = p.id();
	if (direct<units::has_ability>(c, u, ability_hidden_nationality) && id != -1 && id != 0 && id != u.owner())
		return p.at_war()[0];
	return p.at_war()[u32(u.owner())];
}

// The capital set, or none; with one, the trade network's resources
// recomputed and the players in the game with an embassy or a spy with it
// shown its tile.
void set_capital(rc::Cpu& c, Player p, City city) {
	if (!city) {
		p.capital() = -1;
		return;
	}
	p.capital() = city.id();
	call_method(c, civ3_trade_net_recompute_resources, globals::trade_net, {0});
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		if (q == p.id()) continue;
		const Player other = player(c, u32(q));
		if (!in_game(c, other.id())) continue;
		if (p.embassy()[u32(q)] || p.spy()[u32(q)]) direct<reveal_tile>(c, other, city.x(), city.y());
	}
}

// Each of its cities' slot 0x4c, the list read anew after each.
void cities_method_4c(rc::Cpu& c, Player p) {
	for (int32_t i = 0; i <= the_city_list(c).last(); ++i)
		if (const City city = find_city(the_city_list(c), i); city && int32_t{city.owner()} == p.id())
			call_virtual(c, city.addr, City::rush_unit);
}

// The land unit type it can build and has a unit of with the best of three
// times the attack, twice the defence and the bombard, with twice the moves
// added where that is above none, if that is above none; -1 for none.
int32_t best_unit(rc::Cpu& c, Player p) {
	int32_t best = 0, best_type = -1;
	for (int32_t t = 0; t < Field<int32_t>(c.mem, globals::scenario_unit_type_count); ++t) {
		if (unit_type(c, t).unit_class() != UnitType::land) continue;
		if (!direct<can_build_unit>(c, p, t, 0, false)) continue;
		const IdList units = the_unit_list(c);
		const int32_t last = units.last();
		for (int32_t i = 0; i <= last; ++i) {
			const Unit u = find_unit(units, i);
			if (!u || u.type() != t || u.owner() != p.id()) continue;
			const UnitType r = unit_type(c, t);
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
int32_t strategy_units_on(rc::Cpu& c, Player p, int32_t strategy, int32_t landmass) {
	int32_t count = 0;
	for (int32_t i = 0; i <= the_unit_list(c).last(); ++i) {
		const Unit u = find_unit(the_unit_list(c), i);
		if (!u || u.owner() != p.id()) continue;
		if (!(unit_type(c, u.type()).ai_strategies() & bit(strategy))) continue;
		if (tile_at(c, u.x(), u.y()).landmass_of(c) == landmass) ++count;
	}
	return count;
}

// The tech other knows that it can research and values most (slot 0x54, as
// its own research's), above none; -1 for none.
int32_t best_tech_from(rc::Cpu& c, Player p, int32_t other) {
	int32_t best = 0, best_tech = -1;
	for (int32_t t = 0; t < tech_count(c); ++t) {
		if (!direct<can_research>(c, p, t)) continue;
		if (!direct<has_tech>(c, player(c, u32(other)), t)) continue;
		const int32_t v = static_cast<int32_t>(p.call_virtual(c, Player::tech_value, {u32(t), 0, 0}));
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
City city_for_message(rc::Cpu& c, Player p, int32_t landmass, gaddr<int32_t> tribe) {
	if (tribe.addr) Field<int32_t>(c.mem, tribe.addr) = -1;
	int32_t best = far;
	City found{c, 0};
	const Map map = the_map(c);
	for (uint32_t i = 0; i < (u32(map.tile_count()) & 0xFFFF); ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t y = quotient(c, static_cast<int32_t>(i), half, "player_city_for_message");
		const int32_t x = static_cast<int32_t>(u32(y & 1) + u32(static_cast<int32_t>(i) % half) * 2);
		if (landmass != -1 && tile_at(c, x, y).landmass_of(c) != landmass) continue;
		if (!tile_at(c, x, y).overlay(c, Tile::has_camp, 0)) continue;
		const int32_t on = tile_at(c, x, y).landmass_of(c);
		const City city{c.mem, call(c, civ3_find_nearest_city, {u32(x) & 0xFFFF, u32(y) & 0xFFFF, u32(p.id()), u32(on), none, none, 0})};
		if (!city || nearest_distance(c) >= camp_near || nearest_distance(c) >= best) continue;
		if (tribe.addr)
			Field<int32_t>(c.mem, tribe.addr) =
			    static_cast<int16_t>(tile_at(c, x, y).call_virtual(c, Tile::get_barbarian_tribe));
		best = nearest_distance(c);
		found = city;
	}
	return found;
}

// The target's city with the most stored shields toward its order, 16 times
// for a spaceship part and 4 times for a wonder; -1 for none above none.
int32_t ai_sabotage_target(rc::Cpu& c, Player, int32_t target) {
	int32_t best = 0;
	City found{c, 0};
	for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
		const City city = find_city(the_city_list(c), i);
		if (!city || int32_t{city.owner()} != target) continue;
		int32_t v = city.shields();
		if (city.order().type() == order_improvement) {
			const biq::Building b = Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(city.order().id())];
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
// with an improvement of flag 0x80 and status 2, more for status 1. -1 for
// none above none.
int32_t ai_propaganda_target(rc::Cpu& c, Player p, int32_t target) {
	int32_t best = 0;
	City found{c, 0};
	for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
		const City city = find_city(the_city_list(c), i);
		if (!city || int32_t{city.owner()} != target) continue;
		const int32_t ours = static_cast<int32_t>(call_method(c, civ3_city_count_citizens_of_race, city.addr, {u32(p.race())}));
		int32_t v = static_cast<int32_t>(u32(city.population().size()) + u32(ours));
		call(c, civ3_find_nearest_city, {u32(int32_t{city.x()}), u32(int32_t{city.y()}), u32(p.id()), none, none, none, 0});
		v = quotient(c, times(v, 1000), nearest_distance(c), "player_ai_propaganda_target");
		const int32_t units =
		    static_cast<int32_t>(call(c, civ3_count_units_at, {u32(int32_t{city.x()}), u32(int32_t{city.y()}), 4, none, 0, none}));
		if (units == 0) v = times(v, 3) / 2;
		else if (units == 2) v = times(v, 3) / 4;
		else if (units == 3) v = times(v, 2) / 3;
		else if (units >= 4) v /= 2;
		if (city.id() == Field<int32_t>(c.mem, globals::players_capital + u32(city.owner()) * uint32_t{sizeof(Player::Layout)}))
			v /= 2;
		if (call_method(c, civ3_city_count_improvements_with_flag, city.addr, {propaganda_flag})) v = times(v, 2) / 3;
		if (city.status() & status_2) v = times(v, 3) / 4;
		if (city.status() & status_1) v = times(v, 3) / 2;
		if (v > best) {
			best = v;
			found = city;
		}
	}
	return found ? found.id().get() : -1;
}

} // namespace civ3::players

namespace civ3::units {

// An ability of nuclear weapons [guess], or a bombard with ability 3.
bool has_military_ability(rc::Cpu& c, Unit u) {
	if (direct<has_ability>(c, u, ability_military)) return true;
	return unit_type(c, u.type()).bombard_strength() > 0 && direct<has_ability>(c, u, ability_bombard);
}

} // namespace civ3::units

CIV3_ADAPTER(player_tech_reachable, civ3::players::tech_reachable);
CIV3_ADAPTER(player_set_research, civ3::players::set_research);
CIV3_ADAPTER(player_is_enemy_unit, civ3::players::is_enemy_unit);
CIV3_ADAPTER(player_set_capital, civ3::players::set_capital);
CIV3_ADAPTER(player_cities_method_4c, civ3::players::cities_method_4c);
CIV3_ADAPTER(player_best_unit, civ3::players::best_unit);
CIV3_ADAPTER(player_strategy_units_on, civ3::players::strategy_units_on);
CIV3_ADAPTER(player_best_tech_from, civ3::players::best_tech_from);
CIV3_ADAPTER(player_city_for_message, civ3::players::city_for_message);
CIV3_ADAPTER(player_ai_sabotage_target, civ3::players::ai_sabotage_target);
CIV3_ADAPTER(player_ai_propaganda_target, civ3::players::ai_propaganda_target);
CIV3_ADAPTER(unit_has_military_ability, civ3::units::has_military_ability);

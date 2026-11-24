// The AI's ships, aircraft and missiles (#218): the dispatcher's move
// functions of the naval, air and missile strategies and the evaluations they
// share.
//
// The offsets that neighbor_offset gives stay at the original's places
// below the entry esp (or in its argument slots, where it keeps them
// there), and the calls go below them.

#include "civ3/crt/runtime.h"
#include "civ3/game/ai.h"
#include "civ3/game/attitude.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

#include <climits>
#include <array>
#include <utility>

CIV3_HAND_WRITTEN(unit_set_escortee);
CIV3_HAND_WRITTEN(city_count_citizens_of_race);
CIV3_HAND_WRITTEN(tile_resource_visible_to);
CIV3_HAND_WRITTEN(resource_is_strategic);
CIV3_HAND_WRITTEN(resource_is_luxury);
CIV3_HAND_WRITTEN(unit_carried_count);
CIV3_HAND_WRITTEN(city_has_improvements);
CIV3_HAND_WRITTEN(map_distance_sum);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(unit_attack_strength);
CIV3_HAND_WRITTEN(unit_defence_strength);
CIV3_HAND_WRITTEN(unit_ai_naval_power);
CIV3_HAND_WRITTEN(city_on_sea);
CIV3_HAND_WRITTEN(tile_first_unit_at);
CIV3_HAND_WRITTEN(unit_ai_seek_escortee);
CIV3_HAND_WRITTEN(map_military_owner_at);
CIV3_HAND_WRITTEN(map_territory_near);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(map_sea_direction);
CIV3_HAND_WRITTEN(map_distance_sum);
CIV3_HAND_WRITTEN(unit_capacity);
CIV3_HAND_WRITTEN(player_strategy_units_on);

namespace {

using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::gaddr;
using rc::Cpu;
namespace biq = civ3::biq;
namespace globals = civ3::globals;

constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t relation_row = 19 * 4;
// The state of air superiority.
constexpr int32_t superiority = 0xf;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
template <class T> Field<T> others(const Cpu& c, uint32_t global, int32_t q, uint32_t offset = 0) {
	return {c.mem, global + u32(q) * player_size + offset};
}
Player player_at(int32_t q, const Cpu& c) { return {c.mem, globals::players + u32(q) * player_size}; }
int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(times(map.width() >> 1, y)) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
bool inside(const Map map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }
biq::UnitType type_of(const Cpu& c, int32_t t) { return Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(t)]; }
bool strategy(const Cpu& c, int32_t type, int32_t s) { return (type_of(c, type).ai_strategies() & bit(s)) != 0; }
bool enemy(Cpu& c, uint32_t depth, Unit u, int32_t player) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, u.addr, Unit::is_enemy_of_player_slot, {u32(player), 1})) != 0;
}
// A tile's landmass (its get_landmass), asked from `depth` below the entry
// esp, below the caller's kept locals.
int16_t landmass_of(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<int16_t>(civ3::virtual_at(c, depth, t.addr, Tile::get_landmass_slot));
}
int32_t citizens_of_race(Cpu& c, uint32_t depth, City city, int32_t player) {
	return static_cast<int32_t>(
	    civ3::method_at(c, depth, civ3_city_count_citizens_of_race, city.addr, {u32(others<int32_t>(c, globals::players_race, player))}));
}

// The tile within `range` of (x, y) that `value` gives the most, more than
// 0, in the order of neighbor_offset's (from 1), the first of the best; or
// none (-1, -1). The offsets stay at dx and dy.
template <class Range, class Value>
std::pair<int32_t, int32_t> best_in_range(Cpu& c, uint32_t depth, int32_t x, int32_t y, gaddr<int32_t> dx, gaddr<int32_t> dy,
                                          Range&& range, Value&& value) {
	const Map map = civ3::the_map(c);
	int32_t best = 0, bx = -1, by = -1;
	const auto tiles = [&] {
		const int32_t side = plus(times(range(), 2), 1);
		return times(side, side);
	};
	for (int32_t n = 1; n < tiles(); ++n) {
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t tx = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(Field<int32_t>(c.mem, dx.addr), x));
		const int32_t ty = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(Field<int32_t>(c.mem, dy.addr), y));
		if (!inside(map, tx, ty)) continue;
		const int32_t v = value(tx, ty);
		if (v > best) best = v, bx = tx, by = ty;
	}
	return {bx, by};
}

// The turns a path of `length` takes the unit, as the AI's searches count
// them: none for none, else by its moves left this turn.
int32_t path_turns(Cpu& c, Unit u, int32_t length, uint32_t depth, const char* fn) {
	if (length < 1) return 0;
	const int32_t used = u.moves_used();
	const int32_t left = static_cast<int32_t>(
	    civ3::call_at(c, depth, civ3_clamp_int, {u32(minus(civ3::direct_at<civ3::units::max_move_points>(c, depth, u), used)), 0, 9999}));
	const int32_t spent = minus(civ3::direct_at<civ3::units::max_move_points>(c, depth, u), left);
	return plus(quotient(c, plus(minus(spent, 1), length), civ3::direct_at<civ3::units::max_move_points>(c, depth, u), fn), 1);
}

// Whether (x, y) is a flags' place the unit's owner guards: a unit of
// filter 0x12 in a regicide game (0x1800), a victory location (0x2000),
// filter 0x13 in a flag game.
bool flag_place(Cpu& c, Unit u, int32_t x, int32_t y, uint32_t depth) {
	const Map map = civ3::the_map(c);
	if ((civ3::the_game(c).flags() & 0x1800) && civ3::direct_at<civ3::map::count_units_at>(c, depth, x, y, 0x12u, u.owner(), -1, -1) > 0)
		return true;
	if ((civ3::the_game(c).flags() & 0x2000) &&
	    static_cast<uint8_t>(civ3::direct_at<civ3::map::tile>(c, depth, map, index_of(map, x, y)).call_virtual(c, Tile::has_victory_location_slot)))
		return true;
	return (civ3::the_game(c).flags() & 0x24000) && civ3::direct_at<civ3::map::count_units_at>(c, depth, x, y, 0x13u, u.owner(), -1, -1) > 0;
}

// An unguarded tile's worth for an attack: a quarter, a half where a
// military unit holds it, as it is where a unit of combat stands.
int32_t unguarded(Cpu& c, Unit u, int32_t x, int32_t y, int32_t value, uint32_t depth) {
	if (civ3::direct_at<civ3::map::combat_occupier_at>(c, depth, x, y, u.owner(), true) != -1) return value;
	return static_cast<int32_t>(civ3::call_at(c, depth, civ3_map_military_owner_at, {u32(x), u32(y), u32(u.owner()), 1})) == -1 ? value / 4
	                                                                                                                             : value / 2;
}

// Half the sum of the distances from (x, y) to (ux, uy) along x and y, as
// the original inlines map::distance_x and distance_y: each difference made
// positive, then the size less it where the map wraps and it is more than
// half the size.
int32_t half_distance(const Map& map, int32_t x, int32_t y, int32_t ux, int32_t uy) {
	const uint32_t wraps = map.wrap_flags();
	const auto along = [](bool wrap, int32_t size, int32_t d) {
		if (d < 0) d = minus(0, d);
		return wrap && d > size / 2 ? minus(size, d) : d;
	};
	const int32_t dx = along(wraps & Map::wraps_x, map.width(), minus(x, ux));
	const int32_t dy = along(wraps & Map::wraps_y, map.height(), minus(y, uy));
	return plus(dx, dy) / 2;
}

// A coordinate plus an offset, wrapped once around a map that wraps, as the
// original inlines map::wrap_x and wrap_y.
int32_t wrapped(bool wrap, int32_t size, int32_t v) {
	if (!wrap) return v;
	if (v < 0) return plus(size, v);
	return v >= size ? minus(v, size) : v;
}

} // namespace

namespace civ3::units {

// The enemies' bombers (aircraft of some bombard strength) that the unit's
// owner sees and whose range reaches (x, y), by half the distances: 16 for
// each of an enemy's, 1 for each that is only hostile.
int32_t ai_air_threat_at(Cpu& c, Unit u, int32_t x, int32_t y) {
	const IdList units = the_unit_list(c);
	const Map map = the_map(c);
	const Player owner = player_at(u.owner(), c);
	int32_t threat = 0;
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{c.mem, units.object(i)};
		if (!v) continue;
		const biq::UnitType t = type_of(c, v.type());
		if (t.unit_class() != biq::UnitType::air || t.bombard_strength() <= 0) continue;
		if (!direct<is_visible_to>(c, v, u.owner(), 1u)) continue;
		if (half_distance(map, x, y, v.x(), v.y()) > t.operational_range()) continue;
		if (static_cast<uint8_t>(call_method(c, civ3_player_is_enemy_unit, owner.addr, {v.addr})))
			threat = plus(threat, 16);
		else if (direct<players::is_hostile_unit>(c, owner, v))
			threat = plus(threat, 1);
	}
	return threat;
}

// What an aircraft risks at (x, y): 1 for a city of an enemy there with an
// air defence, and one more for each enemy aircraft it sees on air
// superiority (state 0xf) within half its range (at least 1, none for a
// range of 0), by half the distances.
int32_t ai_air_danger_at(Cpu& c, Unit u, int32_t x, int32_t y) {
	int32_t danger = 0;
	if (const City city = direct<map::city_at>(c, x, y)) {
		const uint8_t holder = city.owner();
		if (int32_t{holder} != u.owner() && static_cast<uint8_t>(call_virtual(c, u.addr, Unit::is_enemy_of_player_slot, {holder, 0})) &&
		    direct<cities::air_defence>(c, city) > 0)
			danger = 1;
	}
	const IdList units = the_unit_list(c);
	const Map map = the_map(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v{c.mem, units.object(i)};
		if (!v) continue;
		if (!static_cast<uint8_t>(call_virtual(c, u.addr, Unit::is_enemy_of_unit_slot, {v.addr, 0}))) continue;
		if (type_of(c, v.type()).unit_class() != biq::UnitType::air || v.state() != superiority) continue;
		if (!direct<is_visible_to>(c, v, u.owner(), 1u)) continue;
		const int32_t range = type_of(c, v.type()).operational_range();
		const int32_t reach = range == 0 ? 0 : range / 2 > 1 ? range / 2 : 1;
		if (half_distance(map, x, y, v.x(), v.y()) <= reach) ++danger;
	}
	return danger;
}

// Whether the unit's owner holds a tile within 3 of the city on its
// landmass: one whose combat occupier, as the owner sees it, is the owner.
// The offsets are locals 0x10 and 0xc below the entry esp.
bool ai_holds_near_city(Cpu& c, Unit u, City city) {
	constexpr uint32_t depth = 0x10;
	const gaddr<int32_t> dx(c.esp - 0x10), dy(c.esp - 0xc);
	const Map map = the_map(c);
	const int16_t land = direct<map::tile>(c, map, index_of(map, city.x(), city.y())).landmass_of(c);
	for (int32_t n = 1; n < 0x31; ++n) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const uint32_t wraps = map.wrap_flags();
		const int32_t x = wrapped(wraps & Map::wraps_x, map.width(), plus(city.x(), Field<int32_t>(c.mem, dx.addr)));
		const int32_t y = wrapped(wraps & Map::wraps_y, map.height(), plus(city.y(), Field<int32_t>(c.mem, dy.addr)));
		if (!inside(map, x, y)) continue;
		if (direct_at<map::tile>(c, depth, map, index_of(map, x, y)).landmass_of(c) != land) continue;
		const int32_t owner = u.owner();
		if (direct_at<map::combat_occupier_at>(c, depth, x, y, owner, true) == owner) return true;
	}
	return false;
}

// Whether the unit can land on (x, y), or with `passengers` the units it
// carries can: none on impassable terrain, nor a wheeled one on terrain
// impassable to wheels. The walk of its tile's units keeps its next in the
// last argument's slot.
bool ai_can_drop_at(Cpu& c, Unit u, int32_t x, int32_t y, bool passengers) {
	const Map map = the_map(c);
	const auto blocked = [&](const Unit& w) {
		const Tile t = direct<map::tile>(c, map, index_of(map, x, y));
		const biq::Terrain r = Ptr<biq::Terrain>(c.mem, globals::scenario_terrains)[u32(static_cast<int32_t>(t.call_virtual(c, Tile::terrain_type_slot)))];
		if (r.impassable()) return true;
		return direct<has_ability>(c, w, biq::UnitType::wheeled) && r.impassable_by_wheeled();
	};
	if (!passengers) return !blocked(u);
	const units::Stack walk{c, c.esp + 0xc};
	int32_t slot = -1;
	if (direct<map::in_bounds>(c, map, u.x(), u.y())) slot = walk.first(direct<map::tile_at>(c, u.x(), u.y()), 0);
	const IdList units = the_unit_list(c);
	for (; slot != -1; slot = walk.after()) {
		const Unit w{c.mem, units.object(slot)};
		if (w && w.container() == u.id() && blocked(w)) return false;
	}
	return true;
}

// What a strike at (x, y) is worth to the unit: the cost of the defender it
// would bombard, an enemy's of another race than its owner's, by its
// experience (half for green, twice for veteran, four times for elite) if it
// has an attack or a defence; none unless that is more than the unit's own
// cost.
int32_t ai_strike_value(Cpu& c, Unit u, int32_t x, int32_t y) {
	const Unit d = direct<fighter::bombard_defender>(c, civ3::the_fighter(c), u, x, y, u.owner(), true, true);
	if (!d) return 0;
	if (!static_cast<uint8_t>(call_virtual(c, u.addr, Unit::is_enemy_of_unit_slot, {d.addr, 0}))) return 0;
	if (d.race() == others<int32_t>(c, globals::players_race, u.owner())) return 0;
	const auto cost = [&](const Unit& v) {
		return static_cast<int32_t>(call_method(c, civ3_player_unit_cost, player_at(v.owner(), c).addr, {u32(v.type()), 0}));
	};
	int32_t value = cost(d);
	if (direct<attack_strength>(c, d) > 0 || direct<defence_strength>(c, d) > 0) {
		switch (u32(d.experience())) {
		case 0: value /= 2; break;
		case 2: value = plus(value, value); break;
		case 3: value = times(value, 4); break;
		default: break;
		}
	}
	return value > cost(u) ? value : 0;
}

// A city's worth to the unit as a nuclear target ([guess]: the tactical
// nuke, ICBM and naval missile transport AIs ask it): 0 where its owner is
// no enemy, with `checked` where the unit's owner's attitude toward it is
// not the map's half size (width and height over 2) and the owner has
// neither of its relations 11 and 12 above 0, or where a neighbour's
// territory or holder (by sight) is someone it is not the enemy of. Else
// the citizens of the owner's race twice and one, its culture twice, its
// commerce and shields, the units of all players on its tile and around
// it, and the strategic (over 40) and luxury (over 80) resources its owner
// sees on roads among them at its owner's value; halved where the owner
// has a wonder of small flag 0x40; over one more than its citizens of the
// unit's owner's race.
//
// The offsets are the original's argument slot (the city's) and its local
// 0x14 below the entry esp.
int32_t ai_nuke_value(Cpu& c, Unit u, City city, uint32_t checked) {
	constexpr uint32_t depth = 0x24;
	const Map map = the_map(c);
	const int32_t owner = city.owner();
	if (!enemy(c, depth, u, owner)) return 0;
	if (static_cast<uint8_t>(checked)) {
		const int32_t attitude = direct_at<players::attitude_toward>(c, depth, player_at(u.owner(), c), owner, false);
		const uint32_t row = u32(owner) * relation_row;
		if (attitude != (map.height() + map.width()) / 2 &&
		    others<int32_t>(c, globals::players_relations, u.owner(), row + 11 * 4) <= 0 &&
		    others<int32_t>(c, globals::players_relations, u.owner(), row + 12 * 4) <= 0)
			return 0;
	}
	const gaddr<int32_t> dx(c.esp + 4), dy(c.esp - 0x14);
	const auto around = [&](int32_t n, auto&& visit) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, dx.addr)));
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(city.y(), Field<int32_t>(c.mem, dy.addr)));
		return !inside(map, x, y) || visit(x, y);
	};
	for (int32_t n = 1; n < 9; ++n) {
		const bool friendly_near = !around(n, [&](int32_t x, int32_t y) {
			const int32_t territory =
			    static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index_of(map, x, y)).call_virtual(c, Tile::get_territory_slot));
			if (territory > 0 && !enemy(c, depth, u, territory)) return false;
			const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
			return holder <= 0 || enemy(c, depth, u, holder);
		});
		if (friendly_near) return 0;
	}
	int32_t value = plus(times(citizens_of_race(c, depth, city, owner), 2), 1);
	value = plus(value, plus(plus(city.yields()[City::commerce_net], times(city.culture_income(), 2)), city.yields()[City::shields_net]));
	for (int32_t n = 0; n < 9; ++n) {
		around(n, [&](int32_t x, int32_t y) {
			value = plus(value, direct_at<map::count_units_at>(c, depth, x, y, 0, u.owner(), -1, -1));
			const Tile t = direct_at<map::tile>(c, depth, map, index_of(map, x, y));
			if (!t.overlay(c, Tile::has_road_slot, 0)) return true;
			const auto resource = static_cast<int32_t>(method_at(c, depth, civ3_tile_resource_visible_to, t.addr, {u32(owner)}));
			if (resource == -1) return true;
			const uint32_t good = Field<uint32_t>(c.mem, globals::scenario_goods) + u32(resource) * sizeof(biq::Resource::Layout);
			if (static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_strategic, good)))
				value = plus(value, direct_at<players::strategic_value>(c, depth, player_at(owner, c), resource, false, false) / 40);
			else if (static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_luxury, good)))
				value = plus(value, direct_at<players::luxury_value>(c, depth, player_at(owner, c), resource, false, false) / 80);
			return true;
		});
	}
	if (direct_at<players::count_wonders_with_small_flag>(c, depth, player_at(owner, c), 0x40, City{c, 0}) > 0) value /= 2;
	return quotient(c, value, plus(citizens_of_race(c, depth, city, u.owner()), 1), "unit_ai_nuke_value");
}

// The cruise missiles' move function (strategy bit 5): it strikes the tile
// within its bombard range that its strike value gives the most, or else
// fortifies. The offsets are the original's locals 8 and 4 below the entry
// esp.
void ai_cruise_missile(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x24;
	const auto [x, y] = best_in_range(
	    c, depth, u.x(), u.y(), gaddr<int32_t>(c.esp - 8), gaddr<int32_t>(c.esp - 4),
	    [&] { return type_of(c, u.type()).bombard_range().get(); },
	    [&](int32_t tx, int32_t ty) { return direct_at<ai_strike_value>(c, depth, u, tx, ty); });
	method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
	if (x != -1) direct_at<units::bombard>(c, depth, u, x, y);
	else direct_at<set_state>(c, depth, u, 1);
}

// The tactical nukes' move function (strategy bit 15): it strikes the
// enemy city within its bombard range of the highest nuclear value, or
// boards the first naval missile transport (strategy bit 17) on its tile
// that takes it, or else fortifies. The offsets are the original's locals
// 8 and 4 below the entry esp, the tile's next unit 0x18.
void ai_nuke(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x28;
	const Map map = the_map(c);
	const auto [x, y] = best_in_range(
	    c, depth, u.x(), u.y(), gaddr<int32_t>(c.esp - 8), gaddr<int32_t>(c.esp - 4),
	    [&] { return type_of(c, u.type()).bombard_range().get(); },
	    [&](int32_t tx, int32_t ty) {
		    const City city = direct_at<map::city_at>(c, depth, tx, ty);
		    if (!city || city.owner() == u.owner()) return 0;
		    return direct_at<ai_nuke_value>(c, depth, u, city, 1u);
	    });
	if (x != -1) {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<units::bombard>(c, depth, u, x, y);
		return;
	}
	if (direct_at<map::in_bounds>(c, depth, map, u.x(), u.y())) {
		const IdList units = the_unit_list(c);
		const TileUnits list = the_tile_units(c);
		const gaddr<int32_t> next(c.esp - 0x18);
		const Tile t = direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y()));
		int32_t id = direct_at<tile_units::get>(c, depth, list, static_cast<int32_t>(t.call_virtual(c, Tile::get_unit_slot)), next);
		while (id != -1) {
			const Unit carrier = find_unit(units, id);
			if (carrier && strategy(c, carrier.type(), 17) && direct_at<can_load>(c, depth, carrier, u)) {
				method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
				direct_at<load>(c, depth, u, carrier);
				return;
			}
			const int32_t slot = Field<int32_t>(c.mem, next.addr);
			if (list.slots().get() && slot >= 0 && slot <= list.last()) {
				Field<int32_t>(c.mem, next.addr) = list.slots()[u32(slot)].next();
				id = list.slots()[u32(slot)].unit();
			} else {
				Field<int32_t>(c.mem, next.addr) = -1;
				id = list.no_unit();
			}
		}
	}
	method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
	direct_at<set_state>(c, depth, u, 1);
}

// The ICBMs' move function (strategy bit 16): it strikes the city of
// another player of the highest nuclear value anywhere, the first of the
// best, or else fortifies.
void ai_icbm(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x14;
	const IdList cities = the_city_list(c);
	int32_t best = 0, x = -1, y = -1;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{c.mem, cities.object(id)};
		if (!city || city.owner() == u.owner()) continue;
		const int32_t value = direct_at<ai_nuke_value>(c, depth + 4, u, city, 1u);
		if (value > best) best = value, x = city.x(), y = city.y();
	}
	method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
	if (inside(the_map(c), x, y)) direct_at<units::bombard>(c, depth, u, x, y);
	else direct_at<set_state>(c, depth, u, 1);
}


// What an airdrop on (x, y) is worth to the unit (C3X's
// Unit_ai_eval_airdrop_target): 0 where it cannot drop there (by its drop
// test, asked whether it is an aircraft) or someone else holds the tile
// by its sight. Else, where its owner has a city of the tile's landmass
// (the 0x1608 array), 0x400 over the distance to it and one for each of
// the eight neighbours that no one occupies by its sight, which it asks
// of each neighbour only where (x, y) itself is on the map, not the
// neighbour; then the tile's improvements (a railroad 0x10 more than the
// 1 it starts at, a road 8, irrigation 8, a mine 0x40, a radar or an
// airfield 0x20, a colony 0x40), twice that on a tile of feature bit 17,
// a strategic (0x200) or luxury (0x100) resource that both its holder and
// the unit's owner see, all over 8 where the owner is neither at war with
// the territory's owner nor has its contact bit 0x20; and 0x100 more for
// its owner's units of filter 0x12 there in a game of flag 0x800 or
// 0x1000, a victory location in one of 0x2000, or units of filter 0x13 in
// one of 0x4000 or 0x20000.
//
// The offsets are the original's locals 0xc and 8 below the entry esp.
int32_t ai_airdrop_value(Cpu& c, Unit u, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x28;
	const Map map = the_map(c);
	const int32_t land = static_cast<int16_t>(direct_at<map::tile>(c, depth, map, index_of(map, x, y)).call_virtual(c, Tile::get_landmass_slot));
	const uint32_t aircraft = type_of(c, u.type()).unit_class() == 2;
	if (!direct_at<ai_can_drop_at>(c, depth, u, x, y, aircraft != 0)) return 0;
	const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
	if (holder != -1 && holder != u.owner()) return 0;
	int32_t value = 0;
	const uint32_t homes = others<uint32_t>(c, globals::players_unknown_1608, u.owner());
	if (const City home{c.mem, the_city_list(c).object(Field<int32_t>(c.mem, homes + u32(land) * 4))}; home) {
		value = quotient(c, 0x400, direct_at<map::distance>(c, depth, map, x, y, home.x(), home.y()), "unit_ai_airdrop_value");
		const gaddr<int32_t> dx(c.esp - 0xc), dy(c.esp - 8);
		for (int32_t n = 1; n < 9; ++n) {
			direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
			const int32_t tx = direct_at<map::wrap_x>(c, depth, map, plus(Field<int32_t>(c.mem, dx.addr), x));
			const int32_t ty = direct_at<map::wrap_y>(c, depth, map, plus(Field<int32_t>(c.mem, dy.addr), y));
			if (inside(map, x, y) && direct_at<map::combat_occupier_at>(c, depth, tx, ty, u.owner(), true) == -1) value = plus(value, 1);
		}
	}
	const Tile t = direct_at<map::tile>(c, depth, map, index_of(map, x, y));
	int32_t worth = t.overlay(c, Tile::has_railroad_slot, 0) ? 0x11 : 1;
	if (t.overlay(c, Tile::has_road_slot, 0)) worth = plus(worth, 8);
	if (t.overlay(c, Tile::has_irrigation_slot, 0)) worth = plus(worth, 8);
	if (t.overlay(c, Tile::has_mine_slot, 0)) worth = plus(worth, 0x40);
	if (t.overlay(c, Tile::has_radar_slot, 0) || t.overlay(c, Tile::has_airfield_slot, 0)) worth = plus(worth, 0x20);
	if (direct_at<tile::has_colony>(c, depth, t)) worth = plus(worth, 0x40);
	if (t.call_virtual(c, Tile::get_features_slot) & (1u << 17)) worth = times(worth, 2);
	const auto resource = static_cast<int32_t>(method_at(c, depth, civ3_tile_resource_visible_to, t.addr, {u32(holder)}));
	if (resource != -1 && resource == static_cast<int32_t>(method_at(c, depth, civ3_tile_resource_visible_to, t.addr, {u32(u.owner())}))) {
		const uint32_t good = Field<uint32_t>(c.mem, globals::scenario_goods) + u32(resource) * sizeof(biq::Resource::Layout);
		if (static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_strategic, good))) worth = plus(worth, 0x200);
		else if (static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_luxury, good))) worth = plus(worth, 0x100);
	}
	const uint32_t territory = static_cast<uint8_t>(t.call_virtual(c, Tile::get_territory_slot));
	const Player owner = player_at(u.owner(), c);
	if (!owner.at_war()[territory] && !(owner.contact()[territory] & 0x20)) worth /= 8;
	value = plus(value, worth);
	const uint32_t flags = the_game(c).flags();
	if (((flags & 0x1800) && direct_at<map::count_units_at>(c, depth, x, y, 0x12, u.owner(), -1, -1) > 0) ||
	    ((flags & 0x2000) && direct_at<map::tile>(c, depth, map, index_of(map, x, y)).call_virtual(c, Tile::has_victory_location_slot) & 0xFF) ||
	    ((flags & 0x24000) && direct_at<map::count_units_at>(c, depth, x, y, 0x13, u.owner(), -1, -1) > 0))
		value = plus(value, 0x100);
	return value;
}

// The air transports' move function (strategy bit 9). A damaged one sets
// its passengers down where it is and fortifies. One that can airdrop
// drops on the tile within its operational range of the highest airdrop
// value where no danger threatens. Else it looks over its owner's cities
// of slot 0x2c in its rebase range for the one whose landmasses' cities of
// the owner (the 0x1608 array, by landmass) lie within its operational
// range, by half the sum of the distances: its own city, if it is there,
// ends the search; else each such landmass gives the city's artillery
// and defenders of filter 2 and one, twice that without units of filter
// 2's kind 9 there and twice again for a landmass of more than 21 tiles,
// and it rebases to the city of the most, the first, and sets its
// passengers down where it was. Where it stays, it sets them down and
// fortifies.
//
// The offsets are the original's locals 0xc and 8 below the entry esp; the
// calls are below its frame. Its trace of the rebase ("AirTransMove_1",
// through debug_trace, which does nothing) is left out.
void ai_air_transport(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x34;
	const Map map = the_map(c);
	const auto carried = [&] { return static_cast<int32_t>(method_at(c, depth, civ3_unit_carried_count, u.addr)); };
	const auto set_down = [&] {
		if (carried() > 0) direct_at<disembark_passengers>(c, depth, u, u.x(), u.y());
	};
	const auto stay = [&] {
		set_down();
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 1);
	};
	if (u.damage() > 0) return stay();
	if (direct_at<can_airdrop>(c, depth, u)) {
		const auto [x, y] = best_in_range(
		    c, depth, u.x(), u.y(), gaddr<int32_t>(c.esp - 0xc), gaddr<int32_t>(c.esp - 8),
		    [&] { return type_of(c, u.type()).operational_range().get(); },
		    [&](int32_t tx, int32_t ty) {
			    if (direct_at<ai_air_danger_at>(c, depth, u, tx, ty)) return 0;
			    return direct_at<ai_airdrop_value>(c, depth, u, tx, ty);
		    });
		if (x != -1) {
			method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
			direct_at<airdrop>(c, depth, u, x, y);
			return;
		}
	}
	const IdList cities = the_city_list(c);
	const uint32_t homes = others<uint32_t>(c, globals::players_unknown_1608, u.owner());
	const auto landmasses = [&] {
		const uint16_t n = Field<uint16_t>(c.mem, globals::map_landmass_count);
		return n ? int32_t{n}
		         : static_cast<int32_t>(u32(Field<int32_t>(c.mem, globals::map_landmass_last)) -
		                                u32(Field<int32_t>(c.mem, globals::map_landmass_free_count)) + 1);
	};
	const auto here = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	int32_t best = 0, tx = -1, ty = -1;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{c.mem, cities.object(id)};
		if (!city || city.owner() != u.owner() || !static_cast<uint8_t>(virtual_at(c, depth, city.addr, City::enough_defenders_slot)) ||
		    !direct_at<in_rebase_range>(c, depth, u, city.x(), city.y()))
			continue;
		for (int32_t k = 0; k < landmasses(); ++k) {
			const City home{c.mem, cities.object(Field<int32_t>(c.mem, homes + u32(k) * 4))};
			if (!home) continue;
			const int32_t dy = direct_at<map::distance_y>(c, depth, map, city.y(), home.y());
			const int32_t dx = direct_at<map::distance_x>(c, depth, map, city.x(), home.x());
			if (plus(dx, dy) / 2 > type_of(c, u.type()).operational_range()) continue;
			if (here(city.x(), city.y())) {
				tx = city.x(), ty = city.y();
				break;
			}
			int32_t value = plus(direct_at<map::count_units_at>(c, depth, city.x(), city.y(), 2, 0, -1, -1), 1);
			value = plus(value, direct_at<map::count_units_at>(c, depth + 0x18, city.x(), city.y(), 2, 1, -1, -1));
			if (direct_at<map::count_units_at>(c, depth + 0x30, city.x(), city.y(), 2, 9, -1, -1) == 0) value = times(value, 2);
			const uint32_t continent = Field<uint32_t>(c.mem, globals::map_continents) + u32(k) * sizeof(civ3::Continent::Layout);
			if (civ3::Continent{c.mem, continent}.tile_count() > 0x15) value = times(value, 2);
			if (value > best) best = value, tx = city.x(), ty = city.y();
		}
		if (here(tx, ty)) break;
	}
	if (!inside(map, tx, ty) || here(tx, ty)) return stay();
	method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
	direct_at<rebase>(c, depth, u, tx, ty);
	set_down();
}


// The victory location a captive takes home in a game of Reverse Capture
// the Flag, or none (0): of those its owner may enter (where its owner's
// race has an alliance, one whose holder by its sight is of the same
// alliance; else one no one holds, or its owner's with at most one
// defender of filter 3) and that it does not stand on, the nearest of its
// landmass by the path's length (under 9999), the first of the nearest.
// Where none of its landmass has a path, it takes the first of all such
// places with a length under 9999 by the path's length that the last
// search left, not searching again: the game's, which reads a local never
// set where no search ran, which the rewrite takes as none found
// (docs/re/departures.md, "The captive's victory location").
//
// The path's length is the original's local 0xc below the entry esp, read
// after the searches as the last one left it, so the landmasses of the
// places after it are asked from below it.
civ3::MapBuilding ai_captive_home(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x28;
	const int16_t land = direct_at<map::tile_at>(c, depth, u.x(), u.y()).landmass_of(c);
	const IdList places(c, globals::victory_location_list);
	const biq::GameSetup setup{c.mem, globals::game_setup};
	const gaddr<int32_t> length(c.esp - 0xc);
	const auto race = [&](int32_t q) { return others<int32_t>(c, globals::players_race, q); };
	const auto alliance = [&](int32_t q) { return direct_at<biq::game_setup::civ_alliance>(c, depth, setup, race(q)); };
	const auto may_enter = [&](civ3::MapBuilding b) {
		const int32_t holder = direct_at<map::holder_at>(c, depth, b.x(), b.y(), u.owner(), true);
		if (alliance(u.owner())) {
			const int32_t theirs = alliance(holder);
			if (alliance(u.owner()) == theirs) return true;
		}
		if (holder == -1) return true;
		return holder == u.owner() && direct_at<map::count_units_at>(c, depth, b.x(), b.y(), 3, 1, -1, -1) <= 1;
	};
	int32_t nearest = 9999;
	bool searched = false;
	civ3::MapBuilding found{c.mem, 0};
	for (int32_t id = 0; id <= places.last(); ++id) {
		const civ3::MapBuilding b{c.mem, places.object(id)};
		if (!b || landmass_of(c, depth, direct_at<map::tile_at>(c, depth, b.x(), b.y())) != land || !may_enter(b)) continue;
		if (u.x() == b.x() && u.y() == b.y()) continue;
		const int32_t direction = direct_at<trade_net::set_unit_path>(c, depth, civ3::TradeNet(c, globals::trade_net), u.x(), u.y(),
		                                                              b.x(), b.y(), u, u.owner(), 1u, length);
		searched = true;
		if (direction > 0 && Field<int32_t>(c.mem, length.addr) < nearest) nearest = Field<int32_t>(c.mem, length.addr), found = b;
	}
	if (found || !searched) return found;
	const int32_t last = Field<int32_t>(c.mem, length.addr);
	for (int32_t id = 0; id <= places.last(); ++id) {
		const civ3::MapBuilding b{c.mem, places.object(id)};
		if (!b || !may_enter(b) || (u.x() == b.x() && u.y() == b.y())) continue;
		if (last < nearest) nearest = last, found = b;
	}
	return found;
}


// Where the unit fortifies its air defence: its state 0xf, its escortee
// let go.
void air_guard(Cpu& c, Unit u, uint32_t depth) {
	method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
	direct_at<set_state>(c, depth, u, 0xf);
}

// An aircraft's strike on (x, y): a precision strike (air mission bit 4,
// its owner knowing the tech of flag 0x80) on a city that is not its
// owner's city of that landmass (the 0x1608 array) and is larger than
// size 1 or has improvements of the kind its query asks, else a
// bombardment.
void strike(Cpu& c, Unit u, int32_t x, int32_t y, uint32_t depth) {
	const Map map = the_map(c);
	const City city = direct_at<map::city_at>(c, depth, x, y);
	if ((type_of(c, u.type()).actions()[biq::UnitType::air_missions] & 0x10) &&
	    direct_at<units::can_precision_strike>(c, depth, u) && city) {
		const int32_t land =
		    static_cast<int16_t>(direct_at<map::tile>(c, depth, map, index_of(map, city.x(), city.y())).call_virtual(c, Tile::get_landmass_slot));
		const uint32_t homes = others<uint32_t>(c, globals::players_unknown_1608, u.owner());
		if (city.id() != Field<int32_t>(c.mem, homes + u32(land) * 4) &&
		    (city.population().size() > 1 || static_cast<uint8_t>(method_at(c, depth, civ3_city_has_improvements, city.addr)))) {
			method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
			direct_at<precision_strike>(c, depth, u, x, y);
			return;
		}
	}
	method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
	direct_at<units::bombard>(c, depth, u, x, y);
}

// The air defence units' move function (strategy bit 7), which clears its
// orders first: a damaged one fortifies (state 1). One in its owner's city
// of slot 0x2c that has fewer than the city's slot 0x64 (at least 1) of
// its owner's units in air defence there stays on air defence. Else it
// rebases to the base in its rebase range where enemy aircraft threaten
// most per defender of filter 2's kind 7 there (one more where it is not
// already there), the first of the best: its owner's cities of slot 0x2c,
// then its owner's carriers that take it (by their slot 0x64), then its
// owner's airbases with at least two defenders of filter 3. Where none is
// better than where it is, a bomber (air mission bit 0, of a bombard
// strength), but one that has attacked this turn without blitz (ability
// 2), where no more aircraft threaten its tile than its owner has on air
// defence there, strikes the tile in its operational range of the highest
// bombardment value over one more than the danger there (strike).
// Otherwise it stays on air defence.
//
// The offsets are the original's locals 8 and 4 below the entry esp. Its
// trace of the rebase ("AirDefenseMove_1") is left out, as the air
// transports'.
void ai_air_defence(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x28;
	const Map map = the_map(c);
	direct_at<set_state>(c, depth, u, 0);
	if (u.damage() > 0) {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 1);
		return;
	}
	const auto guarding = [&](int32_t x, int32_t y) {
		return direct_at<players::units_in_state_at>(c, depth, player_at(u.owner(), c), 0xf, x, y);
	};
	const auto threat = [&](int32_t x, int32_t y) {
		return direct_at<ai_air_threat_at>(c, depth, u, x, y);
	};
	if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y());
	    city && static_cast<uint8_t>(virtual_at(c, depth, city.addr, City::enough_defenders_slot))) {
		auto need = static_cast<int32_t>(virtual_at(c, depth, city.addr, City::is_city_or_larger_slot));
		need = need < 1 ? 1 : static_cast<int32_t>(virtual_at(c, depth, city.addr, City::is_city_or_larger_slot));
		if (guarding(u.x(), u.y()) < need) return air_guard(c, u, depth);
	}
	int32_t best = 0, tx = -1, ty = -1;
	const auto weigh = [&](int32_t x, int32_t y) {
		const int32_t danger = plus(threat(x, y), 1);
		const bool here = u.x() == x && u.y() == y;
		const int32_t guards = direct_at<map::count_units_at>(c, depth, x, y, 2, 7, -1, -1);
		const int32_t value = quotient(c, danger, plus(guards, here ? 0 : 1), "unit_ai_air_defence");
		if (value > best) best = value, tx = x, ty = y;
	};
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{c.mem, cities.object(id)};
		if (city && city.owner() == u.owner() && static_cast<uint8_t>(virtual_at(c, depth, city.addr, City::enough_defenders_slot)) &&
		    direct_at<in_rebase_range>(c, depth, u, city.x(), city.y()))
			weigh(city.x(), city.y());
	}
	const IdList units = the_unit_list(c);
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit carrier{c.mem, units.object(id)};
		if (carrier && carrier.owner() == u.owner() && direct_at<can_load>(c, depth, carrier, u) &&
		    direct_at<in_rebase_range>(c, depth, u, carrier.x(), carrier.y()) &&
		    static_cast<uint8_t>(virtual_at(c, depth, carrier.addr, Unit::escorter_here_slot)))
			weigh(carrier.x(), carrier.y());
	}
	const IdList bases(c, globals::airbase_list);
	for (int32_t id = 0; id <= bases.last(); ++id) {
		const civ3::MapBuilding b{c.mem, bases.object(id)};
		if (b && b.owner() == u.owner() && direct_at<in_rebase_range>(c, depth, u, b.x(), b.y()) &&
		    direct_at<map::count_units_at>(c, depth, b.x(), b.y(), 3, 1, -1, -1) >= 2)
			weigh(b.x(), b.y());
	}
	if (inside(map, tx, ty) && (u.x() != tx || u.y() != ty)) {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<rebase>(c, depth, u, tx, ty);
		return;
	}
	if ((u.status() & 4) && !direct_at<has_ability>(c, depth, u, 2)) return air_guard(c, u, depth);
	const biq::UnitType type = type_of(c, u.type());
	if (!(type.actions()[biq::UnitType::air_missions] & 1) || type.bombard_strength() <= 0) return air_guard(c, u, depth);
	const int32_t guards = guarding(u.x(), u.y());
	if (threat(u.x(), u.y()) > guards) return air_guard(c, u, depth);
	const auto [x, y] = best_in_range(
	    c, depth, u.x(), u.y(), gaddr<int32_t>(c.esp - 8), gaddr<int32_t>(c.esp - 4),
	    [&] { return type_of(c, u.type()).operational_range().get(); },
	    [&](int32_t bx, int32_t by) {
		    const int32_t value = direct_at<ai_bombard_value>(c, depth, u, bx, by, 1u);
		    const int32_t danger = direct_at<ai_air_danger_at>(c, depth, u, bx, by);
		    return quotient(c, value, plus(danger, 1), "unit_ai_air_defence");
	    });
	if (x == -1) return air_guard(c, u, depth);
	strike(c, u, x, y, depth);
}


// The bombers' move function (strategy bit 6); a damaged one fortifies.
// First its target: where it may attack (not having attacked this turn
// without blitz, ability 2), the tile in its operational range of the
// highest bombardment value over one more than the danger there. Then a
// base near the fronts: of its owner's cities of slot 0x2c in its rebase
// range, then its carriers that take it (by their slot 0x64) and in that
// range, then its airbases of at least two defenders of filter 3 in that
// range, the first kind with one, the base whose owner's cities by
// landmass (the 0x1608 array) that it holds a tile near lie within its operational range
// (by map_distance_sum for the cities, half the distances for the others)
// rate highest: the owner's cities on the landmass and one (two by its
// flag 2, twice by flag 1) less the base's bombers of filter 2's kind 6
// (one less where it is already there), at least 1. It rebases there if
// that is not where it is, else bombards its target (no precision
// strike), else fortifies. With no such base, where it has no target, stands in a city
// not of slot 0x2c, is carried by a unit not of slot 0x64, or stands on an
// airfield of an airbase with fewer than two defenders, it rebases to the
// base (as above, but cities and airbases with at most two bombers, one
// more where it is) nearest to an enemy in the game by the city search's
// steps, the first of the nearest, if that is elsewhere. Else it strikes
// its target, or fortifies.
//
// The offsets are locals 8 and 4 below the entry esp (the original's frame
// has them at 0xc and 8). Its traces of the rebases
// ("AirBombardMove_1" to 4) are left out, as the air
// transports'.
void ai_air_bombard(Cpu& c, Unit u) {
	// The calls are at each original's depth: the strike's confirmation
	// builds a popup whose destructor puts a field that may be unset, what
	// the stack held there, into object_arena.
	constexpr uint32_t depth = 0x3c;
	const Map map = the_map(c);
	const auto fortify = [&] {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 1);
	};
	if (u.damage() > 0) return fortify();
	int32_t bx = -1, by = -1;
	if (!(u.status() & 4) || direct_at<has_ability>(c, depth, u, 2)) {
		const gaddr<int32_t> dx(c.esp - 8), dy(c.esp - 4);
		const auto tiles = [&] {
			const int32_t side = plus(times(type_of(c, u.type()).operational_range(), 2), 1);
			return times(side, side);
		};
		int32_t best = 0;
		for (int32_t n = 1; n < tiles(); ++n) {
			direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
			const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(u.x(), Field<int32_t>(c.mem, dx.addr)));
			const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(u.y(), Field<int32_t>(c.mem, dy.addr)));
			if (!direct_at<map::in_bounds>(c, depth, map, x, y)) continue;
			const int32_t value = direct_at<ai_bombard_value>(c, depth, u, x, y, 1u);
			const int32_t danger = direct_at<ai_air_danger_at>(c, depth, u, x, y);
			const int32_t v = quotient(c, value, plus(danger, 1), "unit_ai_air_bombard");
			if (v > best) best = v, bx = x, by = y;
		}
	}
	const auto attack = [&] {
		if (inside(map, bx, by)) return strike(c, u, bx, by, depth);
		fortify();
	};
	const auto here = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto rebase_to = [&](int32_t x, int32_t y) {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<rebase>(c, depth, u, x, y);
	};
	const IdList cities = the_city_list(c);
	const IdList units = the_unit_list(c);
	const IdList bases(c, globals::airbase_list);
	const auto landmasses = [&] {
		const uint16_t n = Field<uint16_t>(c.mem, globals::map_landmass_count);
		return n ? int32_t{n}
		         : static_cast<int32_t>(u32(Field<int32_t>(c.mem, globals::map_landmass_last)) -
		                                u32(Field<int32_t>(c.mem, globals::map_landmass_free_count)) + 1);
	};
	const auto array = [&](uint32_t global, int32_t k) {
		return Field<int32_t>(c.mem, others<uint32_t>(c, global, u.owner()) + u32(k) * 4);
	};
	const auto bombers = [&](int32_t x, int32_t y) { return direct_at<map::count_units_at>(c, depth, x, y, 2, 6, -1, -1); };
	// The fronts' rating of a base at (x, y), `near` its test of a city.
	int32_t best = 0, tx = -1, ty = -1;
	const auto rate = [&](int32_t x, int32_t y, auto&& near) {
		for (int32_t k = 0; k < landmasses(); ++k) {
			const City home{c.mem, cities.object(array(globals::players_unknown_1608, k))};
			if (!home || !direct_at<ai_holds_near_city>(c, depth, u, home) || !near(home))
				continue;
			const int32_t count = array(globals::players_cities_on_landmass, k);
			const uint32_t flags = u32(array(globals::players_unknown_1600, k));
			int32_t v = (flags & 2) ? plus(count, 2) : plus(count, 1);
			if (flags & 1) v = times(v, 2);
			const int32_t there = here(x, y) ? 1 : 0;
			if (minus(plus(there, v), bombers(x, y)) < 1) v = 1;
			else v = plus(v, minus(there, bombers(x, y)));
			if (v > best) best = v, tx = x, ty = y;
		}
	};
	const auto within = [&](int32_t x, int32_t y) {
		return [&, x, y](City home) {
			const int32_t dy = direct_at<map::distance_y>(c, depth, map, y, home.y());
			const int32_t dx = direct_at<map::distance_x>(c, depth, map, x, home.x());
			return plus(dx, dy) / 2 <= type_of(c, u.type()).operational_range();
		};
	};
	// The end of a search that found a base, which bombards its target
	// without a precision strike.
	const auto settle = [&] {
		if (!here(tx, ty)) return rebase_to(tx, ty);
		if (!inside(map, bx, by)) return fortify();
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<units::bombard>(c, depth, u, bx, by);
	};
	const auto carrier_takes = [&](Unit carrier) {
		return carrier && carrier.owner() == u.owner() && direct_at<can_load>(c, depth, carrier, u) &&
		       static_cast<uint8_t>(virtual_at(c, depth, carrier.addr, Unit::escorter_here_slot)) &&
		       direct_at<in_rebase_range>(c, depth, u, carrier.x(), carrier.y());
	};
	if (cities.last() >= 0) {
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city{c.mem, cities.object(id)};
			if (!city || city.owner() != u.owner() || !static_cast<uint8_t>(virtual_at(c, depth, city.addr, City::enough_defenders_slot)) ||
			    !direct_at<in_rebase_range>(c, depth, u, city.x(), city.y()))
				continue;
			rate(city.x(), city.y(), [&](City home) {
				const int32_t range = type_of(c, u.type()).operational_range();
				return static_cast<int32_t>(method_at(c, depth, civ3_map_distance_sum, map.addr,
				                                      {u32(city.x()), u32(city.y()), u32(home.x()), u32(home.y())})) <= range;
			});
		}
		if (inside(map, tx, ty)) return settle();
	}
	best = 0, tx = -1, ty = -1;
	if (units.last() >= 0) {
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit carrier{c.mem, units.object(id)};
			if (carrier_takes(carrier)) rate(carrier.x(), carrier.y(), within(carrier.x(), carrier.y()));
		}
		if (inside(map, tx, ty)) return settle();
	}
	best = 0, tx = -1, ty = -1;
	if (bases.last() >= 0) {
		for (int32_t id = 0; id <= bases.last(); ++id) {
			const civ3::MapBuilding b{c.mem, bases.object(id)};
			if (!b || b.owner() != u.owner() || direct_at<map::count_units_at>(c, depth, b.x(), b.y(), 3, 1, -1, -1) <= 1 ||
			    !direct_at<in_rebase_range>(c, depth, u, b.x(), b.y()))
				continue;
			rate(b.x(), b.y(), within(b.x(), b.y()));
		}
		if (inside(map, tx, ty)) return settle();
	}
	const auto exposed = [&] {
		if (!inside(map, bx, by)) return true;
		if (const City city = direct_at<map::city_at>(c, depth, u.x(), u.y());
		    city && !static_cast<uint8_t>(virtual_at(c, depth, city.addr, City::enough_defenders_slot)))
			return true;
		if (const Unit carrier{c.mem, units.object(u.container())};
		    carrier && !static_cast<uint8_t>(virtual_at(c, depth, carrier.addr, Unit::escorter_here_slot)))
			return true;
		if (!direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).overlay(c, Tile::has_airfield_slot, 0)) return false;
		const int16_t id = static_cast<int16_t>(
		    direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())).call_virtual(c, Tile::get_building_slot));
		const civ3::MapBuilding b{c.mem, bases.object(id)};
		return b && direct_at<map::count_units_at>(c, depth, b.x(), b.y(), 3, 1, -1, -1) < 2;
	};
	if (exposed()) {
		int32_t nearest = 9999;
		tx = -1, ty = -1;
		const auto toward_enemies = [&](int32_t x, int32_t y) {
			for (int32_t p = 1; p < 32; ++p) {
				if (!(the_game(c).player_bits() & bit(player_at(p, c).id())) || !static_cast<uint8_t>(virtual_at(
				        c, depth, u.addr, Unit::is_enemy_of_player_slot, {u32(p), 0})))
					continue;
				if (call_at(c, depth, civ3_find_nearest_city, {u32(x), u32(y), u32(p), ~0u, ~0u, ~0u, 0}) &&
				    Field<int32_t>(c.mem, globals::nearest_city_steps) < nearest)
					nearest = Field<int32_t>(c.mem, globals::nearest_city_steps), tx = x, ty = y;
			}
		};
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city{c.mem, cities.object(id)};
			if (!city || city.owner() != u.owner()) continue;
			const int32_t there = here(city.x(), city.y()) ? 1 : 0;
			if (bombers(city.x(), city.y()) > plus(there, 2) || !static_cast<uint8_t>(virtual_at(c, depth, city.addr, City::enough_defenders_slot)) ||
			    !direct_at<in_rebase_range>(c, depth, u, city.x(), city.y()))
				continue;
			toward_enemies(city.x(), city.y());
		}
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit carrier{c.mem, units.object(id)};
			if (carrier_takes(carrier)) toward_enemies(carrier.x(), carrier.y());
		}
		for (int32_t id = 0; id <= bases.last(); ++id) {
			const civ3::MapBuilding b{c.mem, bases.object(id)};
			if (!b || b.owner() != u.owner()) continue;
			const int32_t there = here(b.x(), b.y()) ? 1 : 0;
			if (bombers(b.x(), b.y()) > plus(there, 2) ||
			    direct_at<map::count_units_at>(c, depth, b.x(), b.y(), 3, 1, -1, -1) <= 1 ||
			    !direct_at<in_rebase_range>(c, depth, u, b.x(), b.y()))
				continue;
			toward_enemies(b.x(), b.y());
		}
		if (inside(map, tx, ty) && !here(tx, ty)) return rebase_to(tx, ty);
	}
	attack();
}


// The carriers' move function (strategy bit 11). It takes the shortest
// operational range of its owner's bombers (strategy bit 6, of the types
// it has units of; 362 for none). It waits while its aircraft aboard have
// moves left; follows its path; heals (state 0x1b) where damaged, unless
// its orders or the go-to it is given (its state) carry it on; and waits
// for escorts. Then, where its owner has bombers: where a city of its
// owner by landmass (the 0x1608 array) of flag 2 that it holds a tile near is
// within that range (by half the distances) it stays; else it heads for
// the nearest empty tile (no units of filter 2's kind 0xb) of its own sea
// (slot 0x34's) within that range of those cities, by the path's length,
// and failing that for one within that range of the enemy city on its sea
// (at war, or of contact bit 0x20) nearest by its own measure (the larger
// distance less half the smaller's excess, as the code computes it). A
// carrier with no ships of strategy 8 (by either count), attack and
// defence and no aircraft aboard moves as the naval power units do. Else
// it waits (state 0x1d), carrying out its orders where it can, or
// fortifies.
//
// The offsets are the original's locals 0x10 and 0xc below the entry esp,
// the paths' length 0x1c.
void ai_carrier(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x40;
	const Map map = the_map(c);
	const int32_t sea = static_cast<int32_t>(virtual_at(c, depth, u.addr, Unit::adjacent_sea_slot));
	const Player owner = player_at(u.owner(), c);
	int32_t range = 0x16a;
	for (int32_t t = 0; t < Field<int32_t>(c.mem, globals::scenario_unit_type_count); ++t)
		if (strategy(c, t, 6) && owner.unit_type_counts()[u32(t)] > 0 && type_of(c, t).operational_range() <= range)
			range = type_of(c, t).operational_range();
	const auto fortify = [&] {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 1);
	};
	// Its wait (state 0x1d): whether its orders or state carried it on.
	const auto wait = [&] {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 0x1d);
		if (static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::carry_out_orders_slot)) || u.state() != 0) return;
		fortify();
	};
	const auto go = [&](int32_t direction) {
		if (direction <= 0) return wait();
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		virtual_at(c, depth, u.addr, Unit::step_slot, {u32(direction), 0});
	};
	if (direct_at<ai_wait_for_aircraft>(c, depth, u)) return;
	const int32_t next = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (next > 0) {
		virtual_at(c, depth, u.addr, Unit::step_slot, {u32(next), 0});
		return;
	}
	if (next < 0) return wait();
	if (u.damage() > 0) {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 0x1b);
		if (static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::carry_out_orders_slot)) || u.state() != 0) return;
	}
	if (direct_at<ai_wait_for_escorts>(c, depth, u)) return;
	const civ3::TradeNet net(c, globals::trade_net);
	const gaddr<int32_t> dx(c.esp - 0x10), dy(c.esp - 0xc), length(c.esp - 0x1c);
	const auto bombers = [&] { return others<int16_t>(c, globals::players_units_by_strategy, u.owner(), 6 * 2) > 0; };
	int32_t best = 9999, tx = -1, ty = -1;
	// The nearest empty tile of its sea within the range of (x, y) by the
	// path's length.
	const auto near = [&](int32_t x, int32_t y) {
		const int32_t side = plus(times(range, 2), 1);
		const int32_t tiles = times(side, side);
		for (int32_t n = 1; n < tiles; ++n) {
			direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
			const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(x, Field<int32_t>(c.mem, dx.addr)));
			const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(y, Field<int32_t>(c.mem, dy.addr)));
			if (!inside(map, nx, ny)) continue;
			if (static_cast<int16_t>(direct_at<map::tile>(c, depth, map, index_of(map, nx, ny)).call_virtual(c, Tile::get_landmass_slot)) != sea ||
			    direct_at<map::count_units_at>(c, depth, nx, ny, 2, 0xb, -1, -1) != 0)
				continue;
			if (direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), nx, ny, u, u.owner(), 1u, length) > 0 &&
			    Field<int32_t>(c.mem, length.addr) < best)
				best = Field<int32_t>(c.mem, length.addr), tx = nx, ty = ny;
		}
	};
	const auto head = [&] {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), tx, ty, u, u.owner(), 0x101u, gaddr<int32_t>(0u));
	};
	if (bombers()) {
		const IdList cities = the_city_list(c);
		const auto landmasses = [&] {
			const uint16_t n = Field<uint16_t>(c.mem, globals::map_landmass_count);
			return n ? int32_t{n}
			         : static_cast<int32_t>(u32(Field<int32_t>(c.mem, globals::map_landmass_last)) -
			                                u32(Field<int32_t>(c.mem, globals::map_landmass_free_count)) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			if (!(Field<uint32_t>(c.mem, others<uint32_t>(c, globals::players_unknown_1600, u.owner()) + u32(k) * 4) & 2)) continue;
			const City home{c.mem, cities.object(Field<int32_t>(c.mem, others<uint32_t>(c, globals::players_unknown_1608, u.owner()) + u32(k) * 4))};
			if (!home || !direct_at<ai_holds_near_city>(c, depth, u, home)) continue;
			const int32_t far_y = direct_at<map::distance_y>(c, depth, map, u.y(), home.y());
			const int32_t far_x = direct_at<map::distance_x>(c, depth, map, u.x(), home.x());
			if (plus(far_x, far_y) / 2 <= range) return fortify();
			near(home.x(), home.y());
		}
		if (inside(map, tx, ty)) {
			if (const int32_t d = head(); d != 0) return go(d);
		}
	}
	if (bombers()) {
		const IdList cities = the_city_list(c);
		best = 9999;
		City target{c.mem, 0};
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city{c.mem, cities.object(id)};
			if (!city || (!others<uint8_t>(c, globals::players_at_war, u.owner(), city.owner()) && !(owner.contact()[city.owner()] & 0x20)) ||
			    !static_cast<uint8_t>(method_at(c, depth, civ3_city_on_sea, city.addr, {u32(sea)})))
				continue;
			const int32_t ax = direct_at<map::distance_x>(c, depth, map, u.x(), city.x());
			const int32_t far_x = ax < 0 ? minus(0, ax) : ax;
			const int32_t ay = direct_at<map::distance_y>(c, depth, map, u.y(), city.y());
			const int32_t far_y = ay < 0 ? minus(0, ay) : ay;
			const int32_t larger = far_x > far_y ? far_x : far_y, smaller = far_x < far_y ? far_x : far_y;
			const int32_t d = minus(larger, plus(minus(plus(far_y, far_x) / 2, smaller), 1) / 2);
			Field<int32_t>(c.mem, length.addr) = d;
			if (d < best) best = d, target = city;
		}
		if (target) {
			const int32_t far_x = direct_at<map::distance_x>(c, depth, map, u.x(), target.x());
			const int32_t far_y = direct_at<map::distance_y>(c, depth, map, u.y(), target.y());
			if (plus(far_y, far_x) / 2 <= range) return fortify();
			best = 9999, tx = -1, ty = -1;
			near(target.x(), target.y());
			if (inside(map, tx, ty)) {
				if (const int32_t d = head(); d != 0) return go(d);
			}
		}
	}
	if (others<int16_t>(c, globals::players_units_by_strategy, u.owner(), 8 * 2) == 0 && owner.units_in_production()[8] == 0 &&
	    static_cast<int32_t>(method_at(c, depth, civ3_unit_attack_strength, u.addr)) > 0 &&
	    static_cast<int32_t>(method_at(c, depth, civ3_unit_defence_strength, u.addr)) > 0 &&
	    method_at(c, depth, civ3_unit_carried_count, u.addr) == 0) {
		method_at(c, depth, civ3_unit_ai_naval_power, u.addr);
		return;
	}
	wait();
}


// The naval missile transports' move function (strategy bit 17). It takes
// the shortest bombard range of the missiles it carries (362 for none),
// waits while its aircraft have moves left, follows its path, heals (state
// 0x1b) where damaged unless its orders or state carry it on, and waits
// for escorts. Empty, it heads for its owner's city on its sea (slot
// 0x34's) that has missiles (filter 2's kind 0xf) and no other transport
// of filter 2's kind 0x11 (one, its own, where it is there), by landmass,
// the nearest by the path's length, staying where that is where it is.
// Loaded, it looks over every city twice, by its nuclear value (its
// attitude and relations asked the first time only): it stays and wakes
// its missiles where the best city is within their range of it, else
// heads for the nearest tile of its sea within that range of it without
// such a transport. A transport with no ships of strategy 8 (by either
// count), attack and defence and no passengers moves as the naval power
// units do. Where its path or go-to leads nowhere, a loaded one wanders
// to the neighbour of its sea that no one else holds with the highest
// random draw out of 0x100, where Game+0x514 is set and on every other
// turn by its id, and stays otherwise; else it waits (state 0x1d),
// carrying out its orders where it can, or fortifies.
//
// The offsets are the original's locals 0x14 and 0x10 below the entry
// esp, the paths' length 0x20 and the tile's next unit 0x2c.
void ai_naval_missile(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x50;
	const Map map = the_map(c);
	const int32_t sea = static_cast<int32_t>(virtual_at(c, depth, u.addr, Unit::adjacent_sea_slot));
	const IdList units = the_unit_list(c);
	const TileUnits list = the_tile_units(c);
	const gaddr<int32_t> next_slot(c.esp - 0x2c), dx(c.esp - 0x14), dy(c.esp - 0x10), length(c.esp - 0x20);
	int32_t range = 0x16a;
	for (auto id = static_cast<int32_t>(call_at(c, depth, civ3_tile_first_unit_at, {u32(u.x()), u32(u.y()), next_slot.addr}));
	     id != -1;) {
		if (const Unit m = find_unit(units, id); m && m.container() == u.id() && type_of(c, m.type()).bombard_range() <= range)
			range = type_of(c, m.type()).bombard_range();
		const int32_t slot = Field<int32_t>(c.mem, next_slot.addr);
		if (list.slots().get() && slot >= 0 && slot <= list.last()) {
			Field<int32_t>(c.mem, next_slot.addr) = list.slots()[u32(slot)].next();
			id = list.slots()[u32(slot)].unit();
		} else {
			Field<int32_t>(c.mem, next_slot.addr) = -1;
			id = list.no_unit();
		}
	}
	const auto carried = [&] { return static_cast<int32_t>(method_at(c, depth, civ3_unit_carried_count, u.addr)); };
	const auto stay = [&] {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 1);
	};
	const auto wait = [&] {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 0x1d);
		if (static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::carry_out_orders_slot)) || u.state() != 0) return;
		stay();
	};
	const auto wander = [&] {
		if (carried() <= 0) return wait();
		int32_t best = 0, tx = -1, ty = -1;
		for (int32_t n = 1; n < 9; ++n) {
			direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
			const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(Field<int32_t>(c.mem, dx.addr), u.x()));
			const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(u.y(), Field<int32_t>(c.mem, dy.addr)));
			if (!inside(map, x, y) ||
			    static_cast<int16_t>(direct_at<map::tile>(c, depth, map, index_of(map, x, y)).call_virtual(c, Tile::get_landmass_slot)) != sea)
				continue;
			const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
			if (holder != -1 && holder != u.owner()) continue;
			const int32_t draw = direct_at<random::draw>(c, depth, the_game(c).random(), 0x100) & 0xFFFF;
			if (draw > best) best = draw, tx = x, ty = y;
		}
		if (!inside(map, tx, ty)) return wait();
		if (!the_game(c).ai_patrol() || !((u32(u.id()) ^ ~u32(the_game(c).turn())) & 1)) return stay();
		const int32_t d = direct_at<trade_net::set_unit_path>(c, depth, civ3::TradeNet(c, globals::trade_net), u.x(), u.y(), tx, ty,
		                                                      u, u.owner(), 0x81u, gaddr<int32_t>(0u));
		if (d <= 0) return wait();
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		virtual_at(c, depth, u.addr, Unit::step_slot, {u32(d), 1});
	};
	// The end of a go-to that leads somewhere or nowhere.
	const auto go = [&](int32_t d) {
		if (d <= 0) return wander();
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		virtual_at(c, depth, u.addr, Unit::step_slot, {u32(d), 0});
	};
	if (direct_at<ai_wait_for_aircraft>(c, depth, u)) return;
	const int32_t next = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (next > 0) {
		virtual_at(c, depth, u.addr, Unit::step_slot, {u32(next), 0});
		return;
	}
	if (next < 0) return wander();
	if (u.damage() > 0) {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 0x1b);
		if (static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::carry_out_orders_slot)) || u.state() != 0) return;
	}
	if (direct_at<ai_wait_for_escorts>(c, depth, u)) return;
	const civ3::TradeNet net(c, globals::trade_net);
	const IdList cities = the_city_list(c);
	const auto head = [&](int32_t x, int32_t y) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), 0x101u, gaddr<int32_t>(0u));
	};
	if (carried() == 0) {
		const City here = direct_at<map::city_at>(c, depth, u.x(), u.y());
		int32_t best = 9999;
		City found{c.mem, 0};
		const auto landmasses = [&] {
			const uint16_t n = Field<uint16_t>(c.mem, globals::map_landmass_count);
			return n ? int32_t{n}
			         : static_cast<int32_t>(u32(Field<int32_t>(c.mem, globals::map_landmass_last)) -
			                                u32(Field<int32_t>(c.mem, globals::map_landmass_free_count)) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			for (int32_t id = 0; id <= cities.last(); ++id) {
				const City city{c.mem, cities.object(id)};
				if (!city || city.owner() != u.owner()) continue;
				if (static_cast<int16_t>(direct_at<map::tile>(c, depth, map, index_of(map, city.x(), city.y())).call_virtual(c, Tile::get_landmass_slot)) != k ||
				    !static_cast<uint8_t>(method_at(c, depth, civ3_city_on_sea, city.addr, {u32(sea)})) ||
				    direct_at<map::count_units_at>(c, depth, city.x(), city.y(), 2, 0xf, -1, -1) <= 0 ||
				    direct_at<map::count_units_at>(c, depth, city.x(), city.y(), 2, 0x11, -1, -1) != (city.addr == here.addr ? 1 : 0))
					continue;
				if (city.addr == here.addr) {
					found = here;
					break;
				}
				if (direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), city.x(), city.y(), u, u.owner(), 1u, length) > 0 &&
				    Field<int32_t>(c.mem, length.addr) < best)
					best = Field<int32_t>(c.mem, length.addr), found = city;
			}
		}
		if (found) {
			if (found.addr == here.addr) return stay();
			if (const int32_t d = head(found.x(), found.y()); d != 0) return go(d);
		}
	}
	if (carried() > 0) {
		for (int32_t pass = 0; pass < 2; ++pass) {
			int32_t most = 0, best = 9999, tx = -1, ty = -1;
			for (int32_t id = 0; id <= cities.last(); ++id) {
				const City city{c.mem, cities.object(id)};
				if (!city) continue;
				const int32_t value = direct_at<ai_nuke_value>(c, depth, u, city, pass == 0 ? 1u : 0u);
				if (value <= most) continue;
				const int32_t far_y = direct_at<map::distance_y>(c, depth, map, u.y(), city.y());
				const int32_t far_x = direct_at<map::distance_x>(c, depth, map, u.x(), city.x());
				if (plus(far_x, far_y) / 2 <= range) {
					most = value, best = 0, tx = u.x(), ty = u.y();
					continue;
				}
				const int32_t side = plus(times(range, 2), 1);
				const int32_t tiles = times(side, side);
				for (int32_t n = 1; n < tiles; ++n) {
					direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
					const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, dx.addr)));
					const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(city.y(), Field<int32_t>(c.mem, dy.addr)));
					if (!inside(map, x, y) ||
					    static_cast<int16_t>(direct_at<map::tile>(c, depth, map, index_of(map, x, y)).call_virtual(c, Tile::get_landmass_slot)) != sea ||
					    direct_at<map::count_units_at>(c, depth, x, y, 2, 0x11, -1, -1) != 0)
						continue;
					if (direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), 1u, length) > 0 &&
					    Field<int32_t>(c.mem, length.addr) < best)
						best = Field<int32_t>(c.mem, length.addr), most = value, tx = x, ty = y;
				}
			}
			if (!inside(map, tx, ty)) continue;
			if (u.x() == tx && u.y() == ty) {
				direct_at<wake_passengers>(c, depth, u);
				return stay();
			}
			if (const int32_t d = head(tx, ty); d != 0) return go(d);
			break;
		}
	}
	if (others<int16_t>(c, globals::players_units_by_strategy, u.owner(), 8 * 2) == 0 && player_at(u.owner(), c).units_in_production()[8] == 0 &&
	    static_cast<int32_t>(method_at(c, depth, civ3_unit_attack_strength, u.addr)) > 0 &&
	    static_cast<int32_t>(method_at(c, depth, civ3_unit_defence_strength, u.addr)) > 0 && carried() == 0) {
		method_at(c, depth, civ3_unit_ai_naval_power, u.addr);
		return;
	}
	wander();
}


// The naval power units' move function (strategy bit 8), which the
// carriers and naval missile transports without other ships fall back on.
// One that has attacked this turn without blitz (ability 2) fortifies on
// a tile of feature 23 or next to (or, of a bombard strength and without
// ability 3, within bombard range of) its owner's city by landmass (the
// 0x1608 array) that it holds a tile near; else it waits (state 0x1d), carrying out
// its orders where it can, or fortifies. Otherwise it fortifies where
// damaged and able to heal; follows its path; escorts a transport
// (strategies 10 and 11, the slower and the loaded first); attacks the
// enemy tile of its sea (slot 0x34's) among the 288 around it whose
// battle's odds are best, at least 0x100 and eight times its owner's
// civilization's aggression, 0x100 more for a flags' place, an unguarded
// one counting a quarter or a half, within a turn or next to its owner's
// territory, the soonest reached of the better; heals (state 0x1b) where
// damaged; bombards the best target in its bombard range; stays on a
// tile of feature 23 of its own, its owner's or an enemy's territory as
// its only unit of filter 4's kind; then heads, by the path's length, for
// the nearest of: such a tile of its sea without its owner's units of
// filter 4; without ability 7, the sea tiles next to its owner's cities by
// landmass (flag 2) that it holds a tile near, owned by an enemy, on its sea and
// trade by water, where no tile of another sea is next to them and no
// one at peace with the city's owner occupies them (staying where it is
// the only unit of filter 4 there); of a bombard strength without ability
// 3, the tiles of its sea in bombard range of such cities with fewer than
// two of its owner's units of filter 7 (staying where it is one of at most
// two); and the coasts (terrain 0xb) of its sea with something in bombard
// range worth bombarding. It guards its sea (state 0x1a) where its
// owner's units do so fewer than twice (once at war) and the sea's flags
// (0x1604) lack bit 2 where it lacks ability 0xb or its owner knows the
// tech of flag 0x2000 or has a wonder of flag 1, or lack bit 4 where it
// lacks ability 0xc or its owner knows the tech of flag 0x4000. It then
// heads for the enemy tile of its sea with the best odds over 64 (4 more
// for a flags' place; the barbarians' halved; unguarded ones a quarter or
// a half), above 0 and not below the best, the barbarians' within four
// turns, the nearest. Failing all that it wanders to a neighbour of its
// sea it did not come from by a random draw out of 0x100 where a city is
// within 10 steps, as the naval missile transports do, or waits.
//
// The offsets are the original's locals 0x2c and 0x28 below the entry
// esp, the paths' lengths 0xc (its attack) and 0x14 (the rest).
void ai_naval_power(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x54;
	constexpr const char* fn = "unit_ai_naval_power";
	const Map map = the_map(c);
	const int32_t sea = static_cast<int32_t>(virtual_at(c, depth, u.addr, Unit::adjacent_sea_slot));
	const civ3::TradeNet net(c, globals::trade_net);
	const IdList cities = the_city_list(c);
	const gaddr<int32_t> dx(c.esp - 0x2c), dy(c.esp - 0x28), length(c.esp - 0x14), attack_length(c.esp - 0xc);
	const auto tile_at = [&](int32_t x, int32_t y) { return direct_at<map::tile>(c, depth, map, index_of(map, x, y)); };
	const auto land_of = [&](int32_t x, int32_t y) { return static_cast<int16_t>(tile_at(x, y).call_virtual(c, Tile::get_landmass_slot)); };
	const auto ability = [&](int32_t a) { return direct_at<has_ability>(c, depth, u, a); };
	const auto enemy0 = [&](int32_t p) { return static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::is_enemy_of_player_slot, {u32(p), 0})) != 0; };
	const auto fortify = [&] {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 1);
	};
	// A state that its orders or go-to may carry on from: whether they did.
	const auto settle = [&](int32_t state) {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, state);
		return static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::carry_out_orders_slot)) || u.state() != 0;
	};
	const auto wait = [&] {
		if (!settle(0x1d)) fortify();
	};
	// The neighbour n of (x, y) by neighbor_offset, wrapped and cut to 16
	// bits as the code keeps it, if it is on the map.
	const auto around = [&](int32_t n, int32_t x, int32_t y, int32_t& nx, int32_t& ny) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		nx = direct_at<map::wrap_x>(c, depth, map, plus(x, Field<int32_t>(c.mem, dx.addr))) & 0xFFFF;
		ny = direct_at<map::wrap_y>(c, depth, map, plus(Field<int32_t>(c.mem, dy.addr), y)) & 0xFFFF;
		return nx < map.width() && ny < map.height();
	};
	const auto tiles_in = [&](int32_t range) {
		const int32_t side = plus(times(range, 2), 1);
		return times(side, side);
	};
	const auto bombard_range = [&] { return type_of(c, u.type()).bombard_range().get(); };
	const auto bombards = [&] { return type_of(c, u.type()).bombard_strength() > 0 && !ability(3); };
	const auto home_of = [&](int32_t k) {
		return City{c.mem, cities.object(Field<int32_t>(c.mem, others<uint32_t>(c, globals::players_unknown_1608, u.owner()) + u32(k) * 4))};
	};
	const auto held_near = [&](City city) { return direct_at<ai_holds_near_city>(c, depth, u, city); };
	// Whether a city at the tile is its owner's city of its landmass and the
	// owner holds a tile near it.
	const auto besieged_home = [&](int32_t x, int32_t y) {
		const City city = direct_at<map::city_at>(c, depth, x, y);
		if (!city) return false;
		const int32_t id = city.id();
		return id == Field<int32_t>(c.mem, others<uint32_t>(c, globals::players_unknown_1608, u.owner()) + u32(land_of(city.x(), city.y())) * 4) &&
		       held_near(city);
	};
	const auto only = [&](int32_t filter) {
		return direct_at<units::count_at>(c, depth, u, u32(filter), -1, 1, -1);
	};
	const auto here = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto path = [&](int32_t x, int32_t y, uint32_t flags, gaddr<int32_t> len) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), flags, len);
	};
	const auto landmasses = [&] {
		const uint16_t n = Field<uint16_t>(c.mem, globals::map_landmass_count);
		return n ? int32_t{n}
		         : static_cast<int32_t>(u32(Field<int32_t>(c.mem, globals::map_landmass_last)) -
		                                u32(Field<int32_t>(c.mem, globals::map_landmass_free_count)) + 1);
	};
	// The map's tiles by index, as the code finds a tile's coordinates.
	const auto each_tile = [&](auto&& visit) {
		for (int32_t i = 0; i < int32_t{Field<uint16_t>(c.mem, map.addr + offsetof(Map::Layout, tile_count))}; ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t y = quotient(c, i & 0xFFFF, half, fn);
			const int32_t x = plus(y & 1, times((i & 0xFFFF) % half, 2));
			if (!visit(x, y)) return;
		}
	};
	const auto own_territory = [&](int32_t x, int32_t y) {
		const int32_t t = static_cast<uint8_t>(tile_at(x, y).call_virtual(c, Tile::get_territory_slot));
		return t == 0 || t == u.owner() || enemy0(t);
	};

	if ((u.status() & 4) && !ability(2)) {
		if (static_cast<uint8_t>(tile_at(u.x(), u.y()).call_virtual(c, Tile::is_chokepoint_slot))) return fortify();
		int32_t x, y;
		if (!ability(7))
			for (int32_t n = 1; n < 9; ++n)
				if (around(n, u.x(), u.y(), x, y) && besieged_home(x, y)) return fortify();
		if (bombards())
			for (int32_t n = 1; n < tiles_in(bombard_range()); ++n)
				if (around(n, u.x(), u.y(), x, y) && besieged_home(x, y)) return fortify();
		return wait();
	}
	if (direct_at<can_heal_at>(c, depth, u, u.x(), u.y()) && u.damage() > 0) return fortify();
	// The end of a go-to: a step where it leads somewhere, a wander where it
	// leads nowhere.
	int32_t direction = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (direction > 0) {
		virtual_at(c, depth, u.addr, Unit::step_slot, {u32(direction), 0});
		return;
	}
	const auto decide = [&]() -> int32_t {
		// The escortees it seeks: loaded, away from a city and slower, then
		// with fewer of these.
		constexpr std::array<std::array<uint32_t, 3>, 4> escortees{{{1, 1, 1}, {0, 1, 1}, {0, 0, 1}, {0, 0, 0}}};
		for (const auto& [loaded, away, slower] : escortees)
			for (int32_t s : {10, 11})
				if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_ai_seek_escortee, u.addr, {u32(s), slower, away, loaded}))) return -2;
		// The attack.
		{
			int32_t best = 0, fewest = 9999, tx = -1, ty = -1;
			for (int32_t n = 1; n < 0x121; ++n) {
				int32_t x, y;
				if (!around(n, u.x(), u.y(), x, y) || land_of(x, y) != sea) continue;
				const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
				if (holder == -1 || !enemy0(holder)) continue;
				int32_t value = direct_at<fighter::eval_tile_vulnerability>(c, depth, the_fighter(c), u, x, y);
				const bool held = flag_place(c, u, x, y, depth);
				if (held) value = plus(value, 0x100);
				const biq::Civilization civ =
				    Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(others<int32_t>(c, globals::players_race, u.owner()))];
				const auto aggression = static_cast<int32_t>(virtual_at(c, depth, civ.addr, biq::Civilization::effective_aggression_slot));
				if (value < plus(times(aggression, 8), 0x100)) continue;
				if (!held) value = unguarded(c, u, x, y, value, depth);
				if (value <= best || path(x, y, 0x81u, attack_length) <= 0) continue;
				const int32_t len = Field<int32_t>(c.mem, attack_length.addr);
				int32_t turns = 0;
				if (len > 0) {
					turns = path_turns(c, u, len, depth, fn);
					if (turns > 1 && !static_cast<uint8_t>(method_at(c, depth, civ3_map_territory_near, globals::map, {u32(x), u32(y), u32(u.owner())})))
						continue;
				}
				if (turns <= fewest) fewest = turns, best = value, tx = x, ty = y;
			}
			if (inside(map, tx, ty))
				if (const int32_t d = path(tx, ty, 0x181u, gaddr<int32_t>(0u)); d != 0) return d;
		}
		if (u.damage() > 0 && settle(0x1b)) return -2;
		if (bombards()) {
			int32_t best = 0, tx = -1, ty = -1;
			for (int32_t n = 1; n < tiles_in(bombard_range()); ++n) {
				int32_t x, y;
				if (!around(n, u.x(), u.y(), x, y)) continue;
				const int32_t value = direct_at<ai_bombard_value>(c, depth, u, x, y, 1u);
				if (value > best) best = value, tx = x, ty = y;
			}
			if (inside(map, tx, ty)) {
				method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
				direct_at<units::bombard>(c, depth, u, tx, ty);
				return -2;
			}
		}
		if (static_cast<uint8_t>(tile_at(u.x(), u.y()).call_virtual(c, Tile::is_chokepoint_slot)) && own_territory(u.x(), u.y()) && only(4) == 1) {
			fortify();
			return -2;
		}
		int32_t best = 9999, tx = -1, ty = -1;
		const auto consider = [&](int32_t x, int32_t y) {
			if (path(x, y, 1u, length) > 0 && Field<int32_t>(c.mem, length.addr) < best) best = Field<int32_t>(c.mem, length.addr), tx = x, ty = y;
		};
		const auto head = [&]() -> int32_t {
			if (!inside(map, tx, ty)) return 0;
			return path(tx, ty, 0x101u, gaddr<int32_t>(0u));
		};
		if (Field<uint16_t>(c.mem, map.addr + offsetof(Map::Layout, tile_count))) {
			each_tile([&](int32_t x, int32_t y) {
				if (land_of(x, y) != sea || !static_cast<uint8_t>(tile_at(x, y).call_virtual(c, Tile::is_chokepoint_slot)) || !own_territory(x, y))
					return true;
				const int32_t mx = x & 0xFFFF, my = y & 0xFFFF;
				if (direct_at<map::count_units_at>(c, depth, mx, my, 4, u.owner(), 1, -1) == 0) consider(mx, my);
				return true;
			});
			if (const int32_t d = head(); d != 0) return d;
		}
		bool stayed = false;
		if (!ability(7)) {
			best = 9999, tx = -1, ty = -1;
			for (int32_t k = 0; k < landmasses() && !stayed; ++k) {
				if (!(Field<uint32_t>(c.mem, others<uint32_t>(c, globals::players_unknown_1600, u.owner()) + u32(k) * 4) & 2)) continue;
				const City home = home_of(k);
				if (!home || !held_near(home) || !enemy0(home.owner()) ||
				    !static_cast<uint8_t>(method_at(c, depth, civ3_city_on_sea, home.addr, {u32(sea)})) ||
				    !direct_at<cities::can_trade_via_water>(c, depth, home))
					continue;
				bool blocked = false;
				for (int32_t n = 1; n < 9 && !blocked; ++n) {
					int32_t x, y;
					if (!around(n, home.x(), home.y(), x, y) || !static_cast<uint8_t>(tile_at(x, y).call_virtual(c, Tile::is_water_slot))) continue;
					if (land_of(x, y) != sea) {
						blocked = true;
						break;
					}
					if (direct_at<map::combat_occupier_at>(c, depth, x, y, u.owner(), true) == -1) continue;
					const int32_t occupier = direct_at<map::combat_occupier_at>(c, depth, x, y, home.owner(), false);
					if (occupier != -1 && !others<uint8_t>(c, globals::players_at_war, home.owner(), occupier)) blocked = true;
				}
				if (blocked) continue;
				for (int32_t n = 1; n < 9; ++n) {
					int32_t x, y;
					if (!around(n, home.x(), home.y(), x, y) || land_of(x, y) != sea) continue;
					if (here(x, y)) {
						if (only(4) == 1) {
							stayed = true;
							break;
						}
					} else if (direct_at<map::count_units_at>(c, depth, x, y, 4, u.owner(), 1, -1) == 0) {
						consider(x, y);
					}
				}
			}
			if (stayed) {
				fortify();
				return -2;
			}
			if (const int32_t d = head(); d != 0) return d;
		}
		if (bombards()) {
			best = 9999, tx = -1, ty = -1;
			for (int32_t k = 0; k < landmasses() && !stayed; ++k) {
				if (!(Field<uint32_t>(c.mem, others<uint32_t>(c, globals::players_unknown_1600, u.owner()) + u32(k) * 4) & 2)) continue;
				const City home = home_of(k);
				if (!home || !held_near(home) || !enemy0(home.owner()) ||
				    !static_cast<uint8_t>(method_at(c, depth, civ3_city_on_sea, home.addr, {u32(sea)})))
					continue;
				for (int32_t n = 1; n < tiles_in(bombard_range()); ++n) {
					int32_t x, y;
					if (!around(n, home.x(), home.y(), x, y) || land_of(x, y) != sea) continue;
					if (here(x, y)) {
						if (only(7) < 3) {
							stayed = true;
							break;
						}
					} else if (direct_at<map::count_units_at>(c, depth, x, y, 7, u.owner(), 1, -1) < 2) {
						consider(x, y);
					}
				}
			}
			if (stayed) {
				fortify();
				return -2;
			}
			if (const int32_t d = head(); d != 0) return d;
		}
		if (bombards()) {
			best = 9999, tx = -1, ty = -1;
			if (Field<uint16_t>(c.mem, map.addr + offsetof(Map::Layout, tile_count))) {
				each_tile([&](int32_t x, int32_t y) {
					if (land_of(x, y) != sea || static_cast<int32_t>(tile_at(x, y).call_virtual(c, Tile::terrain_type_slot)) != 0xb) return true;
					const int32_t mx = x & 0xFFFF, my = y & 0xFFFF;
					for (int32_t n = 1; n < tiles_in(bombard_range()); ++n) {
						int32_t bx, by;
						if (!around(n, mx, my, bx, by) || direct_at<ai_bombard_value>(c, depth, u, bx, by, 0u) <= 0) continue;
						consider(mx, my);
						break;
					}
					return true;
				});
				if (const int32_t d = head(); d != 0) return d;
			}
		}
		const uint32_t sea_flags = Field<uint32_t>(c.mem, others<uint32_t>(c, globals::players_unknown_1604, u.owner()) + u32(sea) * 4);
		const Player owner = player_at(u.owner(), c);
		const bool unguarded_sea =
		    sea_flags == 0 ||
		    (!(sea_flags & 2) && (!ability(0xb) || direct_at<players::knows_tech_with_flags>(c, depth, owner, 0x2000u) ||
		                          direct_at<players::count_wonders_with_flag>(c, depth, owner, 1u, City{c, 0}) != 0)) ||
		    (!(Field<uint32_t>(c.mem, others<uint32_t>(c, globals::players_unknown_1604, u.owner()) + u32(sea) * 4) & 4) &&
		     (!ability(0xc) || direct_at<players::knows_tech_with_flags>(c, depth, owner, 0x4000u)));
		if (unguarded_sea) {
			const auto guards = direct_at<players::units_in_state_on>(c, depth, owner, 0x1a, sea);
			const int32_t wars = direct_at<players::war_count>(c, depth, owner, true);
			if (guards < (wars != 0 ? 1 : 2) && settle(0x1a)) return -2;
		}
		int32_t most = 0;
		best = 9999, tx = -1, ty = -1;
		if (!Field<uint16_t>(c.mem, map.addr + offsetof(Map::Layout, tile_count))) return -1;
		each_tile([&](int32_t x, int32_t y) {
			if (land_of(x, y) != sea) return true;
			const int32_t mx = x & 0xFFFF, my = y & 0xFFFF;
			const int32_t holder = direct_at<map::holder_at>(c, depth, mx, my, u.owner(), true);
			if (holder == -1 || !enemy0(holder)) return true;
			const int32_t odds = direct_at<fighter::eval_tile_vulnerability>(c, depth, the_fighter(c), u, mx, my);
			int32_t value = odds / 64;
			if (flag_place(c, u, mx, my, depth)) {
				value = plus(value, 4);
			} else {
				if (holder == 0) value /= 2;
				value = unguarded(c, u, mx, my, value, depth);
			}
			if (value <= 0 || value < most || path(mx, my, 0x81u, length) <= 0) return true;
			const int32_t len = Field<int32_t>(c.mem, length.addr);
			if (holder == 0 && len > 0) {
				const int32_t spare = minus(direct_at<max_move_points>(c, depth, u), u.moves_used());
				const int32_t left = spare < 0 ? 0 : spare > 9999 ? 9999 : spare;
				const int32_t spent = minus(direct_at<max_move_points>(c, depth, u), left);
				if (plus(quotient(c, plus(minus(len, 1), spent), direct_at<max_move_points>(c, depth, u), fn), 1) > 4) return true;
			}
			if (len < best) best = len, most = value, tx = mx, ty = my;
			return true;
		});
		if (!inside(map, tx, ty)) return -1;
		return path(tx, ty, 0x181u, gaddr<int32_t>(0u));
	};
	if (direction == 0) {
		direction = decide();
		if (direction == -2) return;
	}
	if (direction > 0) {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		virtual_at(c, depth, u.addr, Unit::step_slot, {u32(direction), 0});
		return;
	}
	int32_t best = 0, tx = -1, ty = -1;
	for (int32_t n = 1; n < 9; ++n) {
		int32_t x, y;
		if (!around(n, u.x(), u.y(), x, y) || land_of(x, y) != sea || (x == u.previous_x() && y == u.previous_y())) continue;
		call_at(c, depth, civ3_find_nearest_city, {u32(x), u32(y), u32(u.owner()), ~0u, ~0u, ~0u, 0});
		const int32_t draw =
		    Field<int32_t>(c.mem, globals::nearest_city_steps) < 10 ? direct_at<random::draw>(c, depth, the_game(c).random(), 0x100) & 0xFFFF : 0;
		if (draw > best && path(x, y, 0x81u, gaddr<int32_t>(0u)) > 0) best = draw, tx = x, ty = y;
	}
	if (inside(map, tx, ty)) {
		if (!the_game(c).ai_patrol() || !((u32(u.id()) ^ ~u32(the_game(c).turn())) & 1)) return fortify();
		if (const int32_t d = path(tx, ty, 0x81u, gaddr<int32_t>(0u)); d > 0) {
			method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
			virtual_at(c, depth, u.addr, Unit::step_slot, {u32(d), 1});
			return;
		}
	}
	wait();
}


// The naval transports' move function (strategy bit 10). It keeps the
// tile where it means to set its passengers down (target_x, target_y; -1
// for none). It fortifies where damaged and able to heal; waits while its
// aircraft have moves left; follows its path, setting its passengers down
// on the target where a step brings it next to it (by map_distance_sum);
// and waits for escorts. In a flag game (0x24000) one carrying a captive
// (filters 0x14 and 0x16) takes it to the nearest coast of its sea where
// it may drop it on the landmass of its home (the captive's victory
// location in Reverse Capture the Flag, else its owner's capital) that
// its owner or no one (or the same alliance) holds, and one with room
// heads for the nearest of its owner's land units with a captive, not in
// a transport and in a city, on another landmass than the capital's, among
// the 169 tiles around it within 6 tiles (fortifying where its own captive
// carrier, filter 0x15, is off the capital's landmass). One carrying
// settlers (filter 0xb's kind 0xd and filter 0xb) takes them to the coast
// of its sea whose city site is worth the most (unclaimed, held by its
// owner or no one), reached within a turn, else 8 turns, else any. One
// carrying units without settlers, at war, takes them to the coast of its
// sea nearest to its owner's target city of each landmass (0x160c), held
// by its owner or, carrying attackers (filter 0xd), by an enemy, where
// they can land, the soonest reached (twice the path on a landmass of
// fewer than 21 tiles). On a city it sets down its settlers, and with
// nothing else to do all its passengers; heals (state 0x1b) where damaged;
// and heads for its owner's coastal city by landmass (where its owner has
// no more than one transport, one where it is) with no other transport
// (kind 0xa), by the path plus 100 over its owner's cities on the landmass, a
// quarter where a captive is in a city and the tile its last search of the
// map ended on this turn holds one (the game's bug: it means the city's,
// and reads a local never set where no search ran, which the rewrite takes
// as no tile: docs/re/departures.md, "The naval transport's port search"),
// twice where its connected city is not the
// capital's and twice off the capital's landmass, staying where that is
// where it is; then as the naval power units do; then the same search
// without the count of transports and the captive. Else it waits.
//
// The offsets are the original's locals below the entry esp: the sea's
// direction and sea 0x30 and 0x24, the paths' length 0x5c, and the walks'
// next units 0x34, 0x44 and 0x48; neighbor_offset's at 4 and 8, or 0x20
// and 0x1c.
void ai_naval_transport(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x70;
	constexpr const char* fn = "unit_ai_naval_transport";
	const Map map = the_map(c);
	const civ3::TradeNet net(c, globals::trade_net);
	const IdList units = the_unit_list(c);
	const IdList cities = the_city_list(c);
	const TileUnits list = the_tile_units(c);
	const Player owner = player_at(u.owner(), c);
	const gaddr<int32_t> dir(c.esp - 0x30), sea_of(c.esp - 0x24),
	    length(c.esp - 0x5c), ndx(c.esp - 0x20), ndy(c.esp - 0x1c);
	const auto F = [&](gaddr<int32_t> a) { return Field<int32_t>(c.mem, a.addr); };
	const int32_t sea = static_cast<int32_t>(virtual_at(c, depth, u.addr, Unit::adjacent_sea_slot));
	// From below the path's length, which the port search reads after asking
	// the capital's landmass.
	const auto land_of = [&](int32_t x, int32_t y) {
		return landmass_of(c, depth, direct_at<map::tile>(c, depth, map, index_of(map, x, y)));
	};
	const auto here = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto path = [&](int32_t x, int32_t y, uint32_t flags, gaddr<int32_t> len) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), flags, len);
	};
	const auto clear_target = [&] { u.target_x() = -1, u.target_y() = -1; };
	const auto fortify = [&] {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 1);
	};
	const auto set_down = [&](int32_t x, int32_t y) {
		clear_target();
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<disembark_passengers>(c, depth, u, x, y);
	};
	const auto count_with = [&](int32_t filter, int32_t a, int32_t b, int32_t d) {
		return direct_at<units::count_at>(c, depth, u, u32(filter), a, b, d);
	};
	const auto turns = [&](int32_t len) { return path_turns(c, u, len, depth, fn); };
	// The walk of a tile's units by tile_units_get, `next` in the frame.
	const auto walk = [&](int32_t first, gaddr<int32_t> next, auto&& visit) {
		for (int32_t id = first; id != -1;) {
			if (const Unit k = find_unit(units, id); k && !visit(k)) return;
			const int32_t slot = F(next);
			if (list.slots().get() && slot >= 0 && slot <= list.last()) {
				Field<int32_t>(c.mem, next.addr) = list.slots()[u32(slot)].next();
				id = list.slots()[u32(slot)].unit();
			} else {
				Field<int32_t>(c.mem, next.addr) = -1;
				id = list.no_unit();
			}
		}
	};
	// The tile's unit from below the path's length too, which the port
	// search reads after its walk.
	const auto first_unit = [&](Tile t, gaddr<int32_t> next) {
		return direct_at<tile_units::get>(c, depth, list, static_cast<int32_t>(virtual_at(c, depth, t.addr, Tile::get_unit_slot)), next);
	};
	const auto tile_count = [&] { return int32_t{Field<uint16_t>(c.mem, map.addr + offsetof(Map::Layout, tile_count))}; };
	// The last tile a search of the map visited this turn, which the port
	// search asks after (none where no search ran).
	bool scanned = false;
	int32_t last_x = 0, last_y = 0;
	// The map's tiles by index, cut to 16 bits as the code keeps them.
	const auto each_tile = [&](auto&& visit) {
		for (int32_t i = 0; i < tile_count(); ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t y = quotient(c, i & 0xFFFF, half, fn);
			const int32_t x = plus(y & 1, times((i & 0xFFFF) % half, 2));
			scanned = true, last_x = x & 0xFFFF, last_y = y;
			visit(x & 0xFFFF, y & 0xFFFF);
		}
	};
	// Whether (x, y) is a coast of its sea where it may drop its passengers.
	const auto coast = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_map_sea_direction, globals::map, {u32(x), u32(y), u32(u.owner()), dir.addr, sea_of.addr})) &&
		       F(dir) != 0 && F(sea_of) == sea &&
		       direct_at<ai_can_drop_at>(c, depth, u, x, y, true);
	};
	// The tile of the sea next to a coast in its direction.
	const auto offshore = [&](int32_t d, int32_t x, int32_t y, int32_t& nx, int32_t& ny) {
		direct_at<map::neighbor_offset>(c, depth, d, ndx, ndy);
		nx = direct_at<map::wrap_x>(c, depth, map, plus(F(ndx), x));
		ny = direct_at<map::wrap_y>(c, depth, map, plus(F(ndy), y));
	};

	if (direct_at<can_heal_at>(c, depth, u, u.x(), u.y()) && u.damage() > 0) {
		clear_target();
		return fortify();
	}
	if (direct_at<ai_wait_for_aircraft>(c, depth, u)) return;
	Field<int32_t>(c.mem, c.esp - 0x2c) = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	int32_t direction = Field<int32_t>(c.mem, c.esp - 0x2c);
	const auto alive_after = [&] {
		const int32_t left = static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {u32(minus(direct_at<max_hit_points>(c, depth, u), u.damage())), 0, 9999}));
		return left != 0;
	};
	if (direction > 0) {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		virtual_at(c, depth, u.addr, Unit::step_slot, {u32(direction), 0});
		if (!alive_after() || !direct_at<map::in_bounds>(c, depth, map, u.target_x(), u.target_y())) return;
		if (static_cast<int32_t>(method_at(c, depth, civ3_map_distance_sum, globals::map, {u32(u.x()), u32(u.y()), u32(u.target_x()), u32(u.target_y())})) != 1)
			return;
		const int32_t tx = u.target_x(), ty = u.target_y();
		clear_target();
		direct_at<disembark_passengers>(c, depth, u, tx, ty);
		return;
	}
	// The searches for its passengers: the direction they give, or 0 to go
	// on, or -2 where they ended its turn.
	const auto loaded = [&]() -> int32_t {
		if (direct_at<ai_wait_for_escorts>(c, depth, u)) {
			clear_target();
			return -2;
		}
		if (the_game(c).flags() & 0x24000) {
			if (count_with(0x14, u.id(), -1, -1) > 0 || count_with(0x16, u.id(), -1, -1) > 0) {
				civ3::MapBuilding home{c.mem, 0};
				if (the_game(c).flags() & 0x20000) home = direct_at<ai_captive_home>(c, depth, u);
				int32_t hx = 0, hy = 0;
				bool found = false;
				if ((the_game(c).flags() & 0x20000) && home) {
					hx = home.x(), hy = home.y(), found = true;
				} else if (const City capital{c.mem, cities.object(others<int32_t>(c, globals::players_capital, u.owner()))}; capital) {
					hx = capital.x(), hy = capital.y(), found = true;
				} else if (home) {
					hx = home.x(), hy = home.y(), found = true;
				}
				if (found) {
					const int16_t land = direct_at<map::tile_at>(c, depth, hx, hy).landmass_of(c);
					int32_t nearest = 9999, way = 0, tx = -1, ty = -1;
					if (tile_count())
						each_tile([&](int32_t x, int32_t y) {
							if (direct_at<map::tile_at>(c, depth, x, y).landmass_of(c) != land || !coast(x, y)) return;
							const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
							bool allowed = false;
							if ((the_game(c).flags() & 0x20000) && others<int32_t>(c, globals::players_race, u.owner()) != 0) {
								const biq::GameSetup setup{c.mem, globals::game_setup};
								const int32_t theirs = direct_at<biq::game_setup::civ_alliance>(c, depth, setup, others<int32_t>(c, globals::players_race, holder));
								allowed = direct_at<biq::game_setup::civ_alliance>(c, depth, setup, others<int32_t>(c, globals::players_race, u.owner())) == theirs;
							}
							if (!allowed && holder != -1 && holder != u.owner()) return;
							const int32_t d = direct_at<map::distance>(c, depth, map, x, y, hx, hy);
							Field<int32_t>(c.mem, length.addr) = d;
							if (d < nearest) nearest = d, way = F(dir), tx = x, ty = y;
						});
					if (direct_at<map::in_bounds>(c, depth, map, tx, ty)) {
						int32_t nx, ny;
						offshore(way, tx, ty, nx, ny);
						if (here(nx, ny)) {
							set_down(tx, ty);
							return -2;
						}
						if (path(nx, ny, 1u, length) > 0) {
							u.target_x() = tx, u.target_y() = ty;
							if (const int32_t d = path(nx, ny, 0x101u, gaddr<int32_t>(0u)); d != 0) return d;
						}
					}
				}
			} else if (minus(static_cast<int32_t>(method_at(c, depth, civ3_unit_capacity, u.addr)), static_cast<int32_t>(method_at(c, depth, civ3_unit_carried_count, u.addr))) >= 0 &&
			           minus(static_cast<int32_t>(method_at(c, depth, civ3_unit_capacity, u.addr)), static_cast<int32_t>(method_at(c, depth, civ3_unit_carried_count, u.addr))) > 0) {
				int32_t nearest = 7, tx = -1, ty = -1;
				const City capital{c.mem, cities.object(others<int32_t>(c, globals::players_capital, u.owner()))};
				const int16_t land = land_of(capital.x(), capital.y());
				if (count_with(0x15, u.owner(), -1, -1) > 0 && land_of(u.x(), u.y()) != land) {
					clear_target();
					fortify();
					return -2;
				}
				const gaddr<int32_t> dx(c.esp - 4), dy(c.esp - 8), walk_next(c.esp - 0x34);
				for (int32_t n = 0; n < 0xa9; ++n) {
					direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
					const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(F(dx), u.x()));
					const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(F(dy), u.y()));
					if (land_of(x, y) != land && direct_at<map::in_bounds>(c, depth, map, x, y))
						walk(first_unit(direct_at<map::tile>(c, depth, map, index_of(map, x, y)), walk_next), walk_next, [&](Unit k) {
							if (type_of(c, k.type()).unit_class() != 0 || k.owner() != u.owner() || k.captive_race() == -1 || k.container() != -1 ||
							    !direct_at<map::city_at>(c, depth, k.x(), k.y()) || path(k.x(), k.y(), 1u, length) == 0)
								return true;
							const int32_t d = direct_at<map::distance>(c, depth, map, u.x(), u.y(), k.x(), k.y());
							Field<int32_t>(c.mem, length.addr) = d;
							if (d < nearest) nearest = d, tx = k.x(), ty = k.y();
							return true;
						});
					if (nearest <= 0) break;
				}
				if (inside(map, tx, ty))
					if (const int32_t d = path(tx, ty, 0x101u, gaddr<int32_t>(0u)); d != 0) return d;
			}
		}
		if (count_with(0xb, 0xd, u.id(), -1) > 0) {
			const int32_t settlers = count_with(0xb, 1, u.id(), -1);
			if (plus(settlers, count_with(0xb, 0, u.id(), -1)) > 0) {
				// The passes keep what the earlier ones found.
				int32_t most = 0, fewest = 0, site_x = -1, site_y = -1, tx = -1, ty = -1;
				for (int32_t pass = 0; pass < 3; ++pass) {
					if (tile_count())
						each_tile([&](int32_t x, int32_t y) {
							if (y == 0 || y >= map.height() - 1 || !coast(x, y)) return;
							const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
							if ((holder != -1 && holder != u.owner()) || !direct_at<site_unclaimed>(c, depth, u, x, y)) return;
							const int32_t value = direct_at<ai::city_site_value>(c, depth, the_game(c), x, y, u.owner(), false, gaddr<int32_t>(0u));
							if (value <= most) return;
							int32_t nx, ny;
							offshore(F(dir), x, y, nx, ny);
							if (here(nx, ny)) {
								fewest = 0, most = value, site_x = x, site_y = y, tx = nx, ty = ny;
								return;
							}
							if (path(nx, ny, 1u, length) <= 0) return;
							const int32_t len = F(length);
							if (pass <= 0 && len > 0 && turns(len) > 1) return;
							if (pass <= 1 && len > 0 && turns(len) > 8) return;
							fewest = len, most = value, site_x = x, site_y = y, tx = nx, ty = ny;
						});
					if (inside(map, tx, ty) && inside(map, site_x, site_y)) break;
				}
				if (inside(map, tx, ty) && inside(map, site_x, site_y)) {
					if (here(tx, ty)) {
						set_down(site_x, site_y);
						return -2;
					}
					if (!(u.damage() != 0 && fewest > 0 && turns(fewest) > 1)) {
						u.target_x() = site_x, u.target_y() = site_y;
						if (const int32_t d = path(tx, ty, 0x101u, gaddr<int32_t>(0u)); d != 0) return d;
					}
				}
			}
		}
		if (direct_at<tile::has_city>(c, depth, direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())))) {
			const gaddr<int32_t> next(c.esp - 0x48);
			walk(static_cast<int32_t>(call_at(c, depth, civ3_tile_first_unit_at, {u32(u.x()), u32(u.y()), next.addr})), next, [&](Unit k) {
				if (k.container() == u.id() && strategy(c, k.type(), 13)) direct_at<disembark>(c, depth, k, -1, -1);
				return true;
			});
		}
		if (static_cast<int32_t>(method_at(c, depth, civ3_unit_carried_count, u.addr)) <= 0 || count_with(0xb, 0xd, u.id(), -1) != 0 ||
		    direct_at<players::war_count>(c, depth, owner, true) <= 0)
			return 0;
		const bool attackers = count_with(0xd, u.id(), -1, -1) > 0;
		int32_t fewest = 9999, site_x = -1, site_y = -1, tx = -1, ty = -1;
		const auto landmasses = [&] {
			const uint16_t n = Field<uint16_t>(c.mem, globals::map_landmass_count);
			return n ? int32_t{n}
			         : static_cast<int32_t>(u32(Field<int32_t>(c.mem, globals::map_landmass_last)) -
			                                u32(Field<int32_t>(c.mem, globals::map_landmass_free_count)) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			const City goal{c.mem, cities.object(owner.unknown_160c()[u32(k)])};
			if (!goal) continue;
			int32_t nearest = 9999, way = 0, cx = -1, cy = -1;
			if (tile_count())
				each_tile([&](int32_t x, int32_t y) {
					if (land_of(x, y) != k || !coast(x, y)) return;
					const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, -1, true);
					if (holder != -1 && holder != u.owner() &&
					    (!attackers || (!owner.at_war()[u32(holder)] && !(owner.contact()[u32(holder)] & 0x20))))
						return;
					const int32_t d = direct_at<map::distance>(c, depth, map, x, y, goal.x(), goal.y());
					Field<int32_t>(c.mem, length.addr) = d;
					if (d >= nearest || !direct_at<can_disembark_anything>(c, depth, u, x, y)) return;
					nearest = d, way = F(dir), cx = x, cy = y;
				});
			if (!inside(map, cx, cy)) continue;
			int32_t nx, ny;
			offshore(way, cx, cy, nx, ny);
			if (here(nx, ny)) {
				fewest = 0, site_x = cx, site_y = cy, tx = nx, ty = ny;
				continue;
			}
			if (path(nx, ny, 1u, length) <= 0) continue;
			const uint32_t continent = Field<uint32_t>(c.mem, globals::map_continents) + u32(k) * sizeof(civ3::Continent::Layout);
			if (civ3::Continent{c.mem, continent}.tile_count() < 0x15) Field<int32_t>(c.mem, length.addr) = times(F(length), 2);
			if (F(length) < fewest) fewest = F(length), site_x = cx, site_y = cy, tx = nx, ty = ny;
		}
		if (!inside(map, tx, ty) || !inside(map, site_x, site_y)) return 0;
		if (here(tx, ty)) {
			set_down(site_x, site_y);
			return -2;
		}
		if (u.damage() != 0 && fewest > 0 && turns(fewest) > 1) return 0;
		u.target_x() = site_x, u.target_y() = site_y;
		return path(tx, ty, 0x101u, gaddr<int32_t>(0u));
	};
	if (direction == 0) {
		direction = loaded();
		if (direction == -2) return;
	}
	const auto wait = [&] {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 0x1d);
		const bool carried_on = static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::carry_out_orders_slot)) || u.state() != 0;
		clear_target();
		if (!carried_on) fortify();
	};
	const auto go = [&](int32_t d) {
		if (d <= 0) return wait();
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		virtual_at(c, depth, u.addr, Unit::step_slot, {u32(d), 0});
		const int32_t left = minus(direct_at<max_hit_points>(c, depth, u), u.damage());
		if (left < 0 || (left <= 9999 && left == 0)) return;
		const int32_t tx = u.target_x(), ty = u.target_y();
		if (!inside(map, tx, ty)) return;
		if (plus(direct_at<map::distance_x>(c, depth, map, u.x(), tx), direct_at<map::distance_y>(c, depth, map, u.y(), ty)) / 2 != 1) return;
		clear_target();
		direct_at<disembark_passengers>(c, depth, u, tx, ty);
	};
	if (direction != 0) return go(direction);
	// With nothing else to do.
	if (direct_at<tile::has_city>(c, depth, direct_at<map::tile>(c, depth, map, index_of(map, u.x(), u.y())))) {
		const gaddr<int32_t> next(c.esp - 0x48);
		const int32_t first =
		    direct_at<map::in_bounds>(c, depth, map, u.x(), u.y()) ? first_unit(direct_at<map::tile_at>(c, depth, u.x(), u.y()), next) : -1;
		walk(first, next, [&](Unit k) {
			if (k.container() == u.id()) direct_at<disembark>(c, depth, k, -1, -1);
			return true;
		});
	}
	if (u.damage() > 0) {
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		direct_at<set_state>(c, depth, u, 0x1b);
		if (static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::carry_out_orders_slot)) || u.state() != 0) return clear_target();
	}
	bool captives = false;
	for (int32_t id = 0; id <= units.last() && !captives; ++id) {
		const Unit k{c.mem, units.object(id)};
		captives = k && k.owner() == u.owner() && k.captive_race() != -1 && direct_at<map::city_at>(c, depth, k.x(), k.y());
	}
	const auto landmasses = [&] {
		const uint16_t n = Field<uint16_t>(c.mem, globals::map_landmass_count);
		return n ? int32_t{n}
		         : static_cast<int32_t>(u32(Field<int32_t>(c.mem, globals::map_landmass_last)) -
		                                u32(Field<int32_t>(c.mem, globals::map_landmass_free_count)) + 1);
	};
	// The search of a port, with the count of transports and the captive by
	// `first`: the city, or none.
	const auto port = [&](bool first) {
		const City capital{c.mem, cities.object(others<int32_t>(c, globals::players_capital, u.owner()))};
		const City at = direct_at<map::city_at>(c, depth, u.x(), u.y());
		int32_t fewest = 9999;
		City found{c.mem, 0};
		for (int32_t k = 0; k < landmasses(); ++k) {
			if (first) {
				const int16_t mine = land_of(u.x(), u.y());
				if (static_cast<int32_t>(method_at(c, depth, civ3_player_strategy_units_on, owner.addr, {0xa, u32(k)})) > (mine == k ? 1 : 0)) continue;
			}
			for (int32_t id = 0; id <= cities.last(); ++id) {
				const City city{c.mem, cities.object(id)};
				if (!city || city.owner() != u.owner() || land_of(city.x(), city.y()) != k ||
				    !static_cast<uint8_t>(method_at(c, depth, civ3_city_on_sea, city.addr, {u32(sea)})) ||
				    direct_at<map::count_units_at>(c, depth, city.x(), city.y(), 2, 0xa, -1, -1) > (city.addr == at.addr ? 1 : 0))
					continue;
				if (city.addr == at.addr) {
					fewest = 0, found = at;
					break;
				}
				if (path(city.x(), city.y(), 1u, length) <= 0) continue;
				const int32_t count = Field<int32_t>(c.mem, others<uint32_t>(c, globals::players_cities_on_landmass, u.owner()) + u32(k) * 4);
				Field<int32_t>(c.mem, length.addr) = plus(F(length), 100 / (count < 1 ? 1 : count));
				// The game's: the tile asked after is the last search's, not the
				// city's.
				if (first && captives && scanned && direct_at<map::in_bounds>(c, depth, map, last_x, last_y)) {
					const gaddr<int32_t> next(c.esp - 0x44);
					walk(first_unit(direct_at<map::tile>(c, depth, map, index_of(map, last_x, last_y)), next), next, [&](Unit k2) {
						if (k2.captive_race() == -1) return true;
						Field<int32_t>(c.mem, length.addr) = F(length) / 4;
						return false;
					});
				}
				if (capital) {
					const auto connected = [&](City place) {
						return direct_at<map::tile>(c, depth, map, index_of(map, place.x(), place.y())).connected_city()[u32(u.owner())];
					};
					if (connected(city) != connected(capital)) Field<int32_t>(c.mem, length.addr) = times(F(length), 2);
					if (land_of(capital.x(), capital.y()) != k) Field<int32_t>(c.mem, length.addr) = times(F(length), 2);
				}
				if (F(length) < fewest) fewest = F(length), found = city;
			}
		}
		return std::pair{found, at};
	};
	const auto head_for = [&](City city, City at) {
		if (city.addr == at.addr) {
			clear_target();
			fortify();
			return;
		}
		clear_target();
		go(path(city.x(), city.y(), 0x101u, gaddr<int32_t>(0u)));
	};
	if (const auto [city, at] = port(true); city) {
		if (city.addr == at.addr) return head_for(city, at);
		clear_target();
		if (const int32_t d = path(city.x(), city.y(), 0x101u, gaddr<int32_t>(0u)); d != 0) return go(d);
	}
	if (others<int16_t>(c, globals::players_units_by_strategy, u.owner(), 8 * 2) == 0 && owner.units_in_production()[8] == 0 &&
	    static_cast<int32_t>(method_at(c, depth, civ3_unit_attack_strength, u.addr)) > 0 &&
	    static_cast<int32_t>(method_at(c, depth, civ3_unit_defence_strength, u.addr)) > 0 &&
	    method_at(c, depth, civ3_unit_carried_count, u.addr) == 0) {
		clear_target();
		method_at(c, depth, civ3_unit_ai_naval_power, u.addr);
		return;
	}
	if (const auto [city, at] = port(false); city) return head_for(city, at);
	wait();
}

} // namespace civ3::units

CIV3_ADAPTER(unit_ai_air_threat_at, civ3::units::ai_air_threat_at);
CIV3_ADAPTER(unit_ai_air_danger_at, civ3::units::ai_air_danger_at);
CIV3_ADAPTER(unit_ai_holds_near_city, civ3::units::ai_holds_near_city);
CIV3_ADAPTER(unit_ai_can_drop_at, civ3::units::ai_can_drop_at);
CIV3_ADAPTER(unit_ai_strike_value, civ3::units::ai_strike_value);
CIV3_ADAPTER(unit_ai_nuke_value, civ3::units::ai_nuke_value);
CIV3_ADAPTER(unit_ai_cruise_missile, civ3::units::ai_cruise_missile);
CIV3_ADAPTER(unit_ai_nuke, civ3::units::ai_nuke);
CIV3_ADAPTER(unit_ai_icbm, civ3::units::ai_icbm);
CIV3_ADAPTER(unit_ai_airdrop_value, civ3::units::ai_airdrop_value);
CIV3_ADAPTER(unit_ai_air_transport, civ3::units::ai_air_transport);
CIV3_ADAPTER(unit_ai_captive_home, civ3::units::ai_captive_home);
CIV3_ADAPTER(unit_ai_air_defence, civ3::units::ai_air_defence);
CIV3_ADAPTER(unit_ai_air_bombard, civ3::units::ai_air_bombard);
CIV3_ADAPTER(unit_ai_carrier, civ3::units::ai_carrier);
CIV3_ADAPTER(unit_ai_naval_missile, civ3::units::ai_naval_missile);
CIV3_ADAPTER(unit_ai_naval_power, civ3::units::ai_naval_power);
CIV3_ADAPTER(unit_ai_naval_transport, civ3::units::ai_naval_transport);

// The AI's ships, aircraft and missiles (#218): the dispatcher's move
// functions of the naval, air and missile strategies and the evaluations they
// share.
//
// The offsets that neighbor_offset gives stay at the original's places
// below the entry esp (or in its argument slots, where it keeps them
// there), and the calls go below them.

#include "civ3/guest/bytes.h"
#include "civ3/game/clamp.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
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
namespace biq = civ3::biq;

// The state of air superiority.
constexpr int32_t superiority = 0xf;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a / b;
}
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
Player player_at(int32_t q) { return civ3::player(u32(q)); }
int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(times(map.width() >> 1, y)) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
bool inside(const Map map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }
biq::UnitType type_of(int32_t t) { return civ3::the_scenario().unit_types()[u32(t)]; }
bool strategy(int32_t type, int32_t s) { return (type_of(type).ai_strategies() & bit(s)) != 0; }
bool enemy(Unit u, int32_t player) {
	return static_cast<uint8_t>(u.is_enemy_of_player(player, true)) != 0;
}
// A tile's landmass (its get_landmass), asked from `depth` below the entry
// esp, below the caller's kept locals.
int16_t landmass_of(const Tile& t) {
	return static_cast<int16_t>(t.get_landmass());
}
int32_t citizens_of_race(City city, int32_t player) {
	return static_cast<int32_t>(
	    static_cast<uint32_t>(civ3::cities::count_citizens_of_race(city, civ3::player(u32(player)).race())));
}

// The tile within `range` of (x, y) that `value` gives the most, more than
// 0, in the order of neighbor_offset's (from 1), the first of the best; or
// none (-1, -1). The offsets stay at dx and dy.
template <class Range, class Value>
std::pair<int32_t, int32_t> best_in_range(int32_t x, int32_t y, Range&& range, Value&& value) {
	const Map map = civ3::the_map();
	int32_t dx{}, dy{};
	int32_t best = 0, bx = -1, by = -1;
	const auto tiles = [&] {
		const int32_t side = plus(times(range(), 2), 1);
		return times(side, side);
	};
	for (int32_t n = 1; n < tiles(); ++n) {
		civ3::map::neighbor_offset(n, civ3::local_view<int32_t>(dx).ptr(), civ3::local_view<int32_t>(dy).ptr());
		const int32_t tx = civ3::map::wrap_x(map, plus(dx, x));
		const int32_t ty = civ3::map::wrap_y(map, plus(dy, y));
		if (!inside(map, tx, ty)) continue;
		const int32_t v = value(tx, ty);
		if (v > best) best = v, bx = tx, by = ty;
	}
	return {bx, by};
}

// The turns a path of `length` takes the unit, as the AI's searches count
// them: none for none, else by its moves left this turn.
int32_t path_turns(Unit u, int32_t length, const char* fn) {
	if (length < 1) return 0;
	const int32_t used = u.moves_used();
	const int32_t left = civ3::clamp_int(minus(civ3::units::max_move_points(u), used), 0, 9999);
	const int32_t spent = minus(civ3::units::max_move_points(u), left);
	return plus(quotient(plus(minus(spent, 1), length), civ3::units::max_move_points(u), fn), 1);
}

// Whether (x, y) is a flags' place the unit's owner guards: a unit of
// filter 0x12 in a regicide game (0x1800), a victory location (0x2000),
// filter 0x13 in a flag game.
bool flag_place(Unit u, int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	if ((civ3::the_game().flags() & 0x1800) && civ3::map::count_units_at(x, y, 0x12u, u.owner(), -1, -1) > 0)
		return true;
	if ((civ3::the_game().flags() & 0x2000) &&
	    static_cast<uint8_t>(civ3::map::tile(map, index_of(map, x, y)).has_victory_location()))
		return true;
	return (civ3::the_game().flags() & 0x24000) && civ3::map::count_units_at(x, y, 0x13u, u.owner(), -1, -1) > 0;
}

// An unguarded tile's worth for an attack: a quarter, a half where a
// military unit holds it, as it is where a unit of combat stands.
int32_t unguarded(Unit u, int32_t x, int32_t y, int32_t value) {
	if (civ3::map::combat_occupier_at(x, y, u.owner(), true) != -1) return value;
	return civ3::map::military_owner_at(x, y, u.owner(), true) == -1 ? value / 4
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
int32_t ai_air_threat_at(Unit u, int32_t x, int32_t y) {
	const IdList units = the_unit_list();
	const Map map = the_map();
	const Player owner = player_at(u.owner());
	int32_t threat = 0;
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v = find_unit(units, i);
		if (!v) continue;
		const biq::UnitType t = type_of(v.type());
		if (t.unit_class() != biq::UnitType::air || t.bombard_strength() <= 0) continue;
		if (!is_visible_to(v, u.owner(), 1u)) continue;
		if (half_distance(map, x, y, v.x(), v.y()) > t.operational_range()) continue;
		if (civ3::players::is_enemy_unit(owner, v))
			threat = plus(threat, 16);
		else if (players::is_hostile_unit(owner, v))
			threat = plus(threat, 1);
	}
	return threat;
}

// What an aircraft risks at (x, y): 1 for a city of an enemy there with an
// air defence, and one more for each enemy aircraft it sees on air
// superiority (state 0xf) within half its range (at least 1, none for a
// range of 0), by half the distances.
int32_t ai_air_danger_at(Unit u, int32_t x, int32_t y) {
	int32_t danger = 0;
	if (const City city = map::city_at(x, y)) {
		const uint8_t holder = city.owner();
		if (int32_t{holder} != u.owner() && static_cast<uint8_t>(u.is_enemy_of_player(static_cast<int32_t>(holder), false)) &&
		    cities::air_defence(city) > 0)
			danger = 1;
	}
	const IdList units = the_unit_list();
	const Map map = the_map();
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit v = find_unit(units, i);
		if (!v) continue;
		if (!static_cast<uint8_t>(u.is_enemy_of_unit(v, false))) continue;
		if (type_of(v.type()).unit_class() != biq::UnitType::air || v.state() != superiority) continue;
		if (!is_visible_to(v, u.owner(), 1u)) continue;
		const int32_t range = type_of(v.type()).operational_range();
		const int32_t reach = range == 0 ? 0 : range / 2 > 1 ? range / 2 : 1;
		if (half_distance(map, x, y, v.x(), v.y()) <= reach) ++danger;
	}
	return danger;
}

// Whether the unit's owner holds a tile within 3 of the city on its
// landmass: one whose combat occupier, as the owner sees it, is the owner.
// The offsets are locals 0x10 and 0xc below the entry esp.
bool ai_holds_near_city(Unit u, City city) {
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const Map map = the_map();
	const int16_t land = map::tile(map, index_of(map, city.x(), city.y())).get_landmass();
	for (int32_t n = 1; n < 0x31; ++n) {
		map::neighbor_offset(n, dx, dy);
		const uint32_t wraps = map.wrap_flags();
		const int32_t x = wrapped(wraps & Map::wraps_x, map.width(), plus(city.x(), civ3::deref(dx)));
		const int32_t y = wrapped(wraps & Map::wraps_y, map.height(), plus(city.y(), civ3::deref(dy)));
		if (!inside(map, x, y)) continue;
		if (map::tile(map, index_of(map, x, y)).get_landmass() != land) continue;
		const int32_t owner = u.owner();
		if (map::combat_occupier_at(x, y, owner, true) == owner) return true;
	}
	return false;
}

// Whether the unit can land on (x, y), or with `passengers` the units it
// carries can: none on impassable terrain, nor a wheeled one on terrain
// impassable to wheels. The walk of its tile's units keeps its next in the
// last argument's slot.
bool ai_can_drop_at(Unit u, int32_t x, int32_t y, bool passengers) {
	civ3::storage_t<int32_t> walk_storage = static_cast<int32_t>(passengers);
	const Map map = the_map();
	const auto blocked = [&](const Unit& w) {
		const Tile t = map::tile(map, index_of(map, x, y));
		const biq::Terrain r = civ3::the_scenario().terrains()[u32(static_cast<int32_t>(t.terrain_type()))];
		if (r.impassable()) return true;
		return has_ability(w, biq::UnitType::wheeled) && r.impassable_by_wheeled();
	};
	if (!passengers) return !blocked(u);
	const units::Stack walk{civ3::local_view<int32_t>(walk_storage).ptr()};
	int32_t slot = -1;
	if (map::in_bounds(map, u.x(), u.y())) slot = walk.first(map::tile_at(u.x(), u.y()));
	const IdList units = the_unit_list();
	for (; slot != -1; slot = walk.after()) {
		const Unit w = find_unit(units, slot);
		if (w && w.container() == u.id() && blocked(w)) return false;
	}
	return true;
}

// What a strike at (x, y) is worth to the unit: the cost of the defender it
// would bombard, an enemy's of another race than its owner's, by its
// experience (half for green, twice for veteran, four times for elite) if it
// has an attack or a defence; none unless that is more than the unit's own
// cost.
int32_t ai_strike_value(Unit u, int32_t x, int32_t y) {
	const Unit d = fighter::bombard_defender(civ3::the_fighter(), u, x, y, u.owner(), true, true);
	if (!d) return 0;
	if (!static_cast<uint8_t>(u.is_enemy_of_unit(d, false))) return 0;
	if (d.race() == civ3::player(u32(u.owner())).race()) return 0;
	const auto cost = [&](const Unit& v) {
		return civ3::players::unit_cost(player_at(v.owner()), v.type(), false);
	};
	int32_t value = cost(d);
	if (attack_strength(d) > 0 || defence_strength(d) > 0) {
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
int32_t ai_nuke_value(Unit u, City city, uint32_t checked) {
	civ3::storage_t<int32_t> dx_storage{};
	const Map map = the_map();
	const int32_t owner = city.owner();
	if (!enemy(u, owner)) return 0;
	if (static_cast<uint8_t>(checked)) {
		const int32_t attitude = players::attitude_toward(player_at(u.owner()), owner, false);
		if (attitude != (map.height() + map.width()) / 2 &&
		    player_at(u.owner()).relations()[u32(owner)][11] <= 0 &&
		    player_at(u.owner()).relations()[u32(owner)][12] <= 0)
			return 0;
	}
	civ3::storage_t<int32_t> dy_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const auto around = [&](int32_t n, auto&& visit) {
		map::neighbor_offset(n, dx, dy);
		const int32_t x = map::wrap_x(map, plus(city.x(), civ3::deref(dx)));
		const int32_t y = map::wrap_y(map, plus(city.y(), civ3::deref(dy)));
		return !inside(map, x, y) || visit(x, y);
	};
	for (int32_t n = 1; n < 9; ++n) {
		const bool friendly_near = !around(n, [&](int32_t x, int32_t y) {
			const int32_t territory =
			    static_cast<uint8_t>(map::tile(map, index_of(map, x, y)).get_territory());
			if (territory > 0 && !enemy(u, territory)) return false;
			const int32_t holder = map::holder_at(x, y, u.owner(), true);
			return holder <= 0 || enemy(u, holder);
		});
		if (friendly_near) return 0;
	}
	int32_t value = plus(times(citizens_of_race(city, owner), 2), 1);
	value = plus(value, plus(plus(city.yields()[City::commerce_net], times(city.culture_income(), 2)), city.yields()[City::shields_net]));
	for (int32_t n = 0; n < 9; ++n) {
		around(n, [&](int32_t x, int32_t y) {
			value = plus(value, map::count_units_at(x, y, 0, u.owner(), -1, -1));
			const Tile t = map::tile(map, index_of(map, x, y));
			if (!t.has_road(0)) return true;
			const auto resource = civ3::tile::resource_visible_to(t, owner);
			if (resource == -1) return true;
			const biq::Resource good = civ3::the_scenario().resources()[u32(resource)];
			if (civ3::biq::resource::is_strategic(good))
				value = plus(value, players::strategic_value(player_at(owner), resource, false, false) / 40);
			else if (civ3::biq::resource::is_luxury(good))
				value = plus(value, players::luxury_value(player_at(owner), resource, false, false) / 80);
			return true;
		});
	}
	if (players::count_wonders_with_small_flag(player_at(owner), 0x40, City{0}) > 0) value /= 2;
	return quotient(value, plus(citizens_of_race(city, u.owner()), 1), "unit_ai_nuke_value");
}

// The cruise missiles' move function (strategy bit 5): it strikes the tile
// within its bombard range that its strike value gives the most, or else
// fortifies. The offsets are the original's locals 8 and 4 below the entry
// esp.
void ai_cruise_missile(Unit u) {
	const auto [x, y] = best_in_range(u.x(), u.y(), [&] { return type_of(u.type()).bombard_range().get(); }, [&](int32_t tx, int32_t ty) { return ai_strike_value(u, tx, ty); });
	civ3::units::set_escortee(u, -1);
	if (x != -1) units::bombard(u, x, y);
	else set_state(u, 1);
}

// The tactical nukes' move function (strategy bit 15): it strikes the
// enemy city within its bombard range of the highest nuclear value, or
// boards the first naval missile transport (strategy bit 17) on its tile
// that takes it, or else fortifies. The offsets are the original's locals
// 8 and 4 below the entry esp, the tile's next unit 0x18.
void ai_nuke(Unit u) {
	const Map map = the_map();
	const auto [x, y] = best_in_range(u.x(), u.y(), [&] { return type_of(u.type()).bombard_range().get(); }, [&](int32_t tx, int32_t ty) {
		    const City city = map::city_at(tx, ty);
		    if (!city || city.owner() == u.owner()) return 0;
		    return ai_nuke_value(u, city, 1u);
	    });
	if (x != -1) {
		civ3::units::set_escortee(u, -1);
		units::bombard(u, x, y);
		return;
	}
	if (map::in_bounds(map, u.x(), u.y())) {
		const IdList units = the_unit_list();
		const TileUnits list = the_tile_units();
		civ3::storage_t<int32_t> next_storage{};
		const gaddr<int32_t> next = civ3::local_view<int32_t>(next_storage).ptr();
		const Tile t = map::tile(map, index_of(map, u.x(), u.y()));
		int32_t id = tile_units::get(list, static_cast<int32_t>(t.get_unit()), next);
		while (id != -1) {
			const Unit carrier = find_unit(units, id);
			if (carrier && strategy(carrier.type(), 17) && can_load(carrier, u)) {
				civ3::units::set_escortee(u, -1);
				load(u, carrier);
				return;
			}
			const int32_t slot = civ3::deref(next);
			if (list.slots().get() && slot >= 0 && slot <= list.last()) {
				civ3::deref(next) = list.slots()[u32(slot)].next();
				id = list.slots()[u32(slot)].unit();
			} else {
				civ3::deref(next) = -1;
				id = list.no_unit();
			}
		}
	}
	civ3::units::set_escortee(u, -1);
	set_state(u, 1);
}

// The ICBMs' move function (strategy bit 16): it strikes the city of
// another player of the highest nuclear value anywhere, the first of the
// best, or else fortifies.
void ai_icbm(Unit u) {
	const IdList cities = the_city_list();
	int32_t best = 0, x = -1, y = -1;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || city.owner() == u.owner()) continue;
		const int32_t value = ai_nuke_value(u, city, 1u);
		if (value > best) best = value, x = city.x(), y = city.y();
	}
	civ3::units::set_escortee(u, -1);
	if (inside(the_map(), x, y)) units::bombard(u, x, y);
	else set_state(u, 1);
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
int32_t ai_airdrop_value(Unit u, int32_t x, int32_t y) {
	const Map map = the_map();
	const int32_t land = static_cast<int16_t>(map::tile(map, index_of(map, x, y)).get_landmass());
	const uint32_t aircraft = type_of(u.type()).unit_class() == 2;
	if (!ai_can_drop_at(u, x, y, aircraft != 0)) return 0;
	const int32_t holder = map::holder_at(x, y, u.owner(), true);
	if (holder != -1 && holder != u.owner()) return 0;
	int32_t value = 0;
	const civ3::Bytes homes(civ3::player(u32(u.owner())).unknown_1608());
	if (const City home{the_city_list().object(homes.at<int32_t>(u32(land) * sizeof(int32_t))).as<City>()}; home) {
		value = quotient(0x400, map::distance(map, x, y, home.x(), home.y()), "unit_ai_airdrop_value");
		civ3::storage_t<int32_t> dy_storage{};
		civ3::storage_t<int32_t> dx_storage{};
		const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
		for (int32_t n = 1; n < 9; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t tx = map::wrap_x(map, plus(civ3::deref(dx), x));
			const int32_t ty = map::wrap_y(map, plus(civ3::deref(dy), y));
			if (inside(map, x, y) && map::combat_occupier_at(tx, ty, u.owner(), true) == -1) value = plus(value, 1);
		}
	}
	const Tile t = map::tile(map, index_of(map, x, y));
	int32_t worth = t.has_railroad(0) ? 0x11 : 1;
	if (t.has_road(0)) worth = plus(worth, 8);
	if (t.has_irrigation(0)) worth = plus(worth, 8);
	if (t.has_mine(0)) worth = plus(worth, 0x40);
	if (t.has_radar(0) || t.has_airfield(0)) worth = plus(worth, 0x20);
	if (tile::has_colony(t)) worth = plus(worth, 0x40);
	if (t.get_features() & (1u << 17)) worth = times(worth, 2);
	const auto resource = civ3::tile::resource_visible_to(t, holder);
	if (resource != -1 && resource == civ3::tile::resource_visible_to(t, u.owner())) {
		const biq::Resource good = civ3::the_scenario().resources()[u32(resource)];
		if (civ3::biq::resource::is_strategic(good)) worth = plus(worth, 0x200);
		else if (civ3::biq::resource::is_luxury(good)) worth = plus(worth, 0x100);
	}
	const uint32_t territory = static_cast<uint8_t>(t.get_territory());
	const Player owner = player_at(u.owner());
	// Unclaimed territory is the byte 255. The original indexed reads
	// at player+0xd30+255 and player+0xeb0+4*255 reach these two fields.
	const bool hostile = territory == 255
	    ? (static_cast<uint32_t>(owner.unknown_db0()[31].get()) >> 24) || (owner.password().bytes()[0xa8] & 0x20)
	    : owner.at_war()[territory] || (owner.contact()[territory] & 0x20);
	if (!hostile) worth /= 8;
	value = plus(value, worth);
	const uint32_t flags = the_game().flags();
	if (((flags & 0x1800) && map::count_units_at(x, y, 0x12, u.owner(), -1, -1) > 0) ||
	    ((flags & 0x2000) && static_cast<uint32_t>(map::tile(map, index_of(map, x, y)).has_victory_location()) & 0xFF) ||
	    ((flags & 0x24000) && map::count_units_at(x, y, 0x13, u.owner(), -1, -1) > 0))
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
void ai_air_transport(Unit u) {
	const Map map = the_map();
	const auto carried = [&] { return civ3::units::carried_count(u); };
	const auto set_down = [&] {
		if (carried() > 0) disembark_passengers(u, u.x(), u.y());
	};
	const auto stay = [&] {
		set_down();
		civ3::units::set_escortee(u, -1);
		set_state(u, 1);
	};
	if (u.damage() > 0) return stay();
	if (can_airdrop(u)) {
		const auto [x, y] = best_in_range(u.x(), u.y(), [&] { return type_of(u.type()).operational_range().get(); }, [&](int32_t tx, int32_t ty) {
			    if (ai_air_danger_at(u, tx, ty)) return 0;
			    return ai_airdrop_value(u, tx, ty);
		    });
		if (x != -1) {
			civ3::units::set_escortee(u, -1);
			airdrop(u, x, y);
			return;
		}
	}
	const IdList cities = the_city_list();
	const civ3::Bytes homes(civ3::player(u32(u.owner())).unknown_1608());
	const auto landmasses = [&] {
		const uint16_t n = civ3::the_map().stored_continent_count();
		return n ? int32_t{n}
		         : static_cast<int32_t>(u32(civ3::the_map().landmasses().last()) -
		                                u32(civ3::the_map().landmasses().free_count()) + 1);
	};
	const auto here = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	int32_t best = 0, tx = -1, ty = -1;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (!city || city.owner() != u.owner() || !static_cast<uint8_t>(city.enough_defenders()) ||
		    !in_rebase_range(u, city.x(), city.y()))
			continue;
		for (int32_t k = 0; k < landmasses(); ++k) {
			const City home{cities.object(homes.at<int32_t>(u32(k) * sizeof(int32_t))).as<City>()};
			if (!home) continue;
			const int32_t dy = map::distance_y(map, city.y(), home.y());
			const int32_t dx = map::distance_x(map, city.x(), home.x());
			if (plus(dx, dy) / 2 > type_of(u.type()).operational_range()) continue;
			if (here(city.x(), city.y())) {
				tx = city.x(), ty = city.y();
				break;
			}
			int32_t value = plus(map::count_units_at(city.x(), city.y(), 2, 0, -1, -1), 1);
			value = plus(value, map::count_units_at(city.x(), city.y(), 2, 1, -1, -1));
			if (map::count_units_at(city.x(), city.y(), 2, 9, -1, -1) == 0) value = times(value, 2);
			const Continent continent = civ3::the_map().continents()[u32(k)];
			if (continent.tile_count() > 0x15) value = times(value, 2);
			if (value > best) best = value, tx = city.x(), ty = city.y();
		}
		if (here(tx, ty)) break;
	}
	if (!inside(map, tx, ty) || here(tx, ty)) return stay();
	civ3::units::set_escortee(u, -1);
	rebase(u, tx, ty);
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
civ3::MapBuilding ai_captive_home(Unit u) {
	const int16_t land = map::tile_at(u.x(), u.y()).get_landmass();
	const IdList places = civ3::victory_locations();
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	civ3::storage_t<int32_t> length_storage{};
	const gaddr<int32_t> length = civ3::local_view<int32_t>(length_storage).ptr();
	const auto race = [&](int32_t q) { return civ3::player(u32(q)).race(); };
	const auto alliance = [&](int32_t q) { return biq::game_setup::civ_alliance(setup, race(q)); };
	const auto may_enter = [&](civ3::MapBuilding b) {
		const int32_t holder = map::holder_at(b.x(), b.y(), u.owner(), true);
		if (alliance(u.owner())) {
			const int32_t theirs = alliance(holder);
			if (alliance(u.owner()) == theirs) return true;
		}
		if (holder == -1) return true;
		return holder == u.owner() && map::count_units_at(b.x(), b.y(), 3, 1, -1, -1) <= 1;
	};
	int32_t nearest = 9999;
	bool searched = false;
	civ3::MapBuilding found{0};
	for (int32_t id = 0; id <= places.last(); ++id) {
		const civ3::MapBuilding b{places.object(id).as<civ3::MapBuilding>()};
		if (!b || landmass_of(map::tile_at(b.x(), b.y())) != land || !may_enter(b)) continue;
		if (u.x() == b.x() && u.y() == b.y()) continue;
		const int32_t direction = trade_net::set_unit_path(civ3::the_trade_net(), u.x(), u.y(), b.x(), b.y(), u, u.owner(), 1u, length);
		searched = true;
		if (direction > 0 && civ3::deref(length) < nearest) nearest = civ3::deref(length), found = b;
	}
	if (found || !searched) return found;
	const int32_t last = civ3::deref(length);
	for (int32_t id = 0; id <= places.last(); ++id) {
		const civ3::MapBuilding b{places.object(id).as<civ3::MapBuilding>()};
		if (!b || !may_enter(b) || (u.x() == b.x() && u.y() == b.y())) continue;
		if (last < nearest) nearest = last, found = b;
	}
	return found;
}

// Where the unit fortifies its air defence: its state 0xf, its escortee
// let go.
void air_guard(Unit u) {
	civ3::units::set_escortee(u, -1);
	set_state(u, 0xf);
}

// An aircraft's strike on (x, y): a precision strike (air mission bit 4,
// its owner knowing the tech of flag 0x80) on a city that is not its
// owner's city of that landmass (the 0x1608 array) and is larger than
// size 1 or has improvements of the kind its query asks, else a
// bombardment.
void strike(Unit u, int32_t x, int32_t y) {
	const Map map = the_map();
	const City city = map::city_at(x, y);
	if ((type_of(u.type()).actions()[biq::UnitType::air_missions] & 0x10) &&
	    units::can_precision_strike(u) && city) {
		const int32_t land =
		    static_cast<int16_t>(map::tile(map, index_of(map, city.x(), city.y())).get_landmass());
		const civ3::Bytes homes(civ3::player(u32(u.owner())).unknown_1608());
		if (city.id() != homes.at<int32_t>(u32(land) * sizeof(int32_t)) &&
		    (city.population().size() > 1 || static_cast<uint8_t>(civ3::cities::has_improvements(city)))) {
			civ3::units::set_escortee(u, -1);
			precision_strike(u, x, y);
			return;
		}
	}
	civ3::units::set_escortee(u, -1);
	units::bombard(u, x, y);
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
void ai_air_defence(Unit u) {
	const Map map = the_map();
	set_state(u, 0);
	if (u.damage() > 0) {
		civ3::units::set_escortee(u, -1);
		set_state(u, 1);
		return;
	}
	const auto guarding = [&](int32_t x, int32_t y) {
		return players::units_in_state_at(player_at(u.owner()), 0xf, x, y);
	};
	const auto threat = [&](int32_t x, int32_t y) {
		return ai_air_threat_at(u, x, y);
	};
	if (const City city = map::city_at(u.x(), u.y());
	    city && static_cast<uint8_t>(city.enough_defenders())) {
		auto need = static_cast<int32_t>(city.is_city_or_larger());
		need = need < 1 ? 1 : static_cast<int32_t>(city.is_city_or_larger());
		if (guarding(u.x(), u.y()) < need) return air_guard(u);
	}
	int32_t best = 0, tx = -1, ty = -1;
	const auto weigh = [&](int32_t x, int32_t y) {
		const int32_t danger = plus(threat(x, y), 1);
		const bool here = u.x() == x && u.y() == y;
		const int32_t guards = map::count_units_at(x, y, 2, 7, -1, -1);
		const int32_t value = quotient(danger, plus(guards, here ? 0 : 1), "unit_ai_air_defence");
		if (value > best) best = value, tx = x, ty = y;
	};
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city = find_city(cities, id);
		if (city && city.owner() == u.owner() && static_cast<uint8_t>(city.enough_defenders()) &&
		    in_rebase_range(u, city.x(), city.y()))
			weigh(city.x(), city.y());
	}
	const IdList units = the_unit_list();
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit carrier = find_unit(units, id);
		if (carrier && carrier.owner() == u.owner() && can_load(carrier, u) &&
		    in_rebase_range(u, carrier.x(), carrier.y()) &&
		    static_cast<uint8_t>(carrier.escorter_here()))
			weigh(carrier.x(), carrier.y());
	}
	const IdList bases = civ3::airbases();
	for (int32_t id = 0; id <= bases.last(); ++id) {
		const civ3::MapBuilding b{bases.object(id).as<civ3::MapBuilding>()};
		if (b && b.owner() == u.owner() && in_rebase_range(u, b.x(), b.y()) &&
		    map::count_units_at(b.x(), b.y(), 3, 1, -1, -1) >= 2)
			weigh(b.x(), b.y());
	}
	if (inside(map, tx, ty) && (u.x() != tx || u.y() != ty)) {
		civ3::units::set_escortee(u, -1);
		rebase(u, tx, ty);
		return;
	}
	if ((u.status() & 4) && !has_ability(u, 2)) return air_guard(u);
	const biq::UnitType type = type_of(u.type());
	if (!(type.actions()[biq::UnitType::air_missions] & 1) || type.bombard_strength() <= 0) return air_guard(u);
	const int32_t guards = guarding(u.x(), u.y());
	if (threat(u.x(), u.y()) > guards) return air_guard(u);
	const auto [x, y] = best_in_range(u.x(), u.y(), [&] { return type_of(u.type()).operational_range().get(); }, [&](int32_t bx, int32_t by) {
		    const int32_t value = ai_bombard_value(u, bx, by, 1u);
		    const int32_t danger = ai_air_danger_at(u, bx, by);
		    return quotient(value, plus(danger, 1), "unit_ai_air_defence");
	    });
	if (x == -1) return air_guard(u);
	strike(u, x, y);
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
void ai_air_bombard(Unit u) {
	// The calls are at each original's depth: the strike's confirmation
	// builds a popup whose destructor puts a field that may be unset, what
	// the stack held there, into object_arena.
	const Map map = the_map();
	const auto fortify = [&] {
		civ3::units::set_escortee(u, -1);
		set_state(u, 1);
	};
	if (u.damage() > 0) return fortify();
	int32_t bx = -1, by = -1;
	if (!(u.status() & 4) || has_ability(u, 2)) {
		civ3::storage_t<int32_t> dy_storage{};
		civ3::storage_t<int32_t> dx_storage{};
		const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
		const auto tiles = [&] {
			const int32_t side = plus(times(type_of(u.type()).operational_range(), 2), 1);
			return times(side, side);
		};
		int32_t best = 0;
		for (int32_t n = 1; n < tiles(); ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t x = map::wrap_x(map, plus(u.x(), civ3::deref(dx)));
			const int32_t y = map::wrap_y(map, plus(u.y(), civ3::deref(dy)));
			if (!map::in_bounds(map, x, y)) continue;
			const int32_t value = ai_bombard_value(u, x, y, 1u);
			const int32_t danger = ai_air_danger_at(u, x, y);
			const int32_t v = quotient(value, plus(danger, 1), "unit_ai_air_bombard");
			if (v > best) best = v, bx = x, by = y;
		}
	}
	const auto attack = [&] {
		if (inside(map, bx, by)) return strike(u, bx, by);
		fortify();
	};
	const auto here = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto rebase_to = [&](int32_t x, int32_t y) {
		civ3::units::set_escortee(u, -1);
		rebase(u, x, y);
	};
	const IdList cities = the_city_list();
	const IdList units = the_unit_list();
	const IdList bases = civ3::airbases();
	const auto landmasses = [&] {
		const uint16_t n = civ3::the_map().stored_continent_count();
		return n ? int32_t{n}
		         : static_cast<int32_t>(u32(civ3::the_map().landmasses().last()) -
		                                u32(civ3::the_map().landmasses().free_count()) + 1);
	};
	const Player owner = player_at(u.owner());
	const auto bombers = [&](int32_t x, int32_t y) { return map::count_units_at(x, y, 2, 6, -1, -1); };
	// The fronts' rating of a base at (x, y), `near` its test of a city.
	int32_t best = 0, tx = -1, ty = -1;
	const auto rate = [&](int32_t x, int32_t y, auto&& near) {
		for (int32_t k = 0; k < landmasses(); ++k) {
			const City home{cities.object(owner.unknown_1608()[u32(k)]).as<City>()};
			if (!home || !ai_holds_near_city(u, home) || !near(home))
				continue;
			const int32_t count = owner.cities_on_landmass()[u32(k)];
			const uint32_t flags = u32(owner.unknown_1600()[u32(k)]);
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
			const int32_t dy = map::distance_y(map, y, home.y());
			const int32_t dx = map::distance_x(map, x, home.x());
			return plus(dx, dy) / 2 <= type_of(u.type()).operational_range();
		};
	};
	// The end of a search that found a base, which bombards its target
	// without a precision strike.
	const auto settle = [&] {
		if (!here(tx, ty)) return rebase_to(tx, ty);
		if (!inside(map, bx, by)) return fortify();
		civ3::units::set_escortee(u, -1);
		units::bombard(u, bx, by);
	};
	const auto carrier_takes = [&](Unit carrier) {
		return carrier && carrier.owner() == u.owner() && can_load(carrier, u) &&
		       static_cast<uint8_t>(carrier.escorter_here()) &&
		       in_rebase_range(u, carrier.x(), carrier.y());
	};
	if (cities.last() >= 0) {
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city = find_city(cities, id);
			if (!city || city.owner() != u.owner() || !static_cast<uint8_t>(city.enough_defenders()) ||
			    !in_rebase_range(u, city.x(), city.y()))
				continue;
			rate(city.x(), city.y(), [&](City home) {
				const int32_t range = type_of(u.type()).operational_range();
				return civ3::map::distance_sum(map, city.x(), city.y(), home.x(), home.y()) <= range;
			});
		}
		if (inside(map, tx, ty)) return settle();
	}
	best = 0, tx = -1, ty = -1;
	if (units.last() >= 0) {
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit carrier = find_unit(units, id);
			if (carrier_takes(carrier)) rate(carrier.x(), carrier.y(), within(carrier.x(), carrier.y()));
		}
		if (inside(map, tx, ty)) return settle();
	}
	best = 0, tx = -1, ty = -1;
	if (bases.last() >= 0) {
		for (int32_t id = 0; id <= bases.last(); ++id) {
			const civ3::MapBuilding b{bases.object(id).as<civ3::MapBuilding>()};
			if (!b || b.owner() != u.owner() || map::count_units_at(b.x(), b.y(), 3, 1, -1, -1) <= 1 ||
			    !in_rebase_range(u, b.x(), b.y()))
				continue;
			rate(b.x(), b.y(), within(b.x(), b.y()));
		}
		if (inside(map, tx, ty)) return settle();
	}
	const auto exposed = [&] {
		if (!inside(map, bx, by)) return true;
		if (const City city = map::city_at(u.x(), u.y());
		    city && !static_cast<uint8_t>(city.enough_defenders()))
			return true;
		if (const Unit carrier{units.object(u.container()).as<Unit>()};
		    carrier && !static_cast<uint8_t>(carrier.escorter_here()))
			return true;
		if (!map::tile(map, index_of(map, u.x(), u.y())).has_airfield(0)) return false;
		const int16_t id = static_cast<int16_t>(
		    map::tile(map, index_of(map, u.x(), u.y())).get_building());
		const civ3::MapBuilding b{bases.object(id).as<civ3::MapBuilding>()};
		return b && map::count_units_at(b.x(), b.y(), 3, 1, -1, -1) < 2;
	};
	if (exposed()) {
		int32_t nearest = 9999;
		tx = -1, ty = -1;
		const auto toward_enemies = [&](int32_t x, int32_t y) {
			for (int32_t p = 1; p < 32; ++p) {
				if (!(the_game().player_bits() & bit(player_at(p).id())) || !static_cast<uint8_t>(u.is_enemy_of_player(p, false)))
					continue;
				if (civ3::map::nearest_city(x, y, p, -1, -1, -1, civ3::City(0)) &&
				    civ3::map::nearest_city_steps() < nearest)
					nearest = civ3::map::nearest_city_steps(), tx = x, ty = y;
			}
		};
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city = find_city(cities, id);
			if (!city || city.owner() != u.owner()) continue;
			const int32_t there = here(city.x(), city.y()) ? 1 : 0;
			if (bombers(city.x(), city.y()) > plus(there, 2) || !static_cast<uint8_t>(city.enough_defenders()) ||
			    !in_rebase_range(u, city.x(), city.y()))
				continue;
			toward_enemies(city.x(), city.y());
		}
		for (int32_t id = 0; id <= units.last(); ++id) {
			const Unit carrier = find_unit(units, id);
			if (carrier_takes(carrier)) toward_enemies(carrier.x(), carrier.y());
		}
		for (int32_t id = 0; id <= bases.last(); ++id) {
			const civ3::MapBuilding b{bases.object(id).as<civ3::MapBuilding>()};
			if (!b || b.owner() != u.owner()) continue;
			const int32_t there = here(b.x(), b.y()) ? 1 : 0;
			if (bombers(b.x(), b.y()) > plus(there, 2) ||
			    map::count_units_at(b.x(), b.y(), 3, 1, -1, -1) <= 1 ||
			    !in_rebase_range(u, b.x(), b.y()))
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
void ai_carrier(Unit u) {
	const Map map = the_map();
	const int32_t sea = static_cast<int32_t>(u.adjacent_sea());
	const Player owner = player_at(u.owner());
	int32_t range = 0x16a;
	for (int32_t t = 0; t < civ3::the_scenario().unit_type_count(); ++t)
		if (strategy(t, 6) && owner.unit_type_counts()[u32(t)] > 0 && type_of(t).operational_range() <= range)
			range = type_of(t).operational_range();
	const auto fortify = [&] {
		civ3::units::set_escortee(u, -1);
		set_state(u, 1);
	};
	// Its wait (state 0x1d): whether its orders or state carried it on.
	const auto wait = [&] {
		civ3::units::set_escortee(u, -1);
		set_state(u, 0x1d);
		if (static_cast<uint8_t>(u.carry_out_orders()) || u.state() != 0) return;
		fortify();
	};
	const auto go = [&](int32_t direction) {
		if (direction <= 0) return wait();
		civ3::units::set_escortee(u, -1);
		u.step(direction, false);
	};
	if (ai_wait_for_ready_escorts(u)) return;
	const int32_t next = static_cast<int8_t>(pop_next_move(u));
	if (next > 0) {
		u.step(next, false);
		return;
	}
	if (next < 0) return wait();
	if (u.damage() > 0) {
		civ3::units::set_escortee(u, -1);
		set_state(u, 0x1b);
		if (static_cast<uint8_t>(u.carry_out_orders()) || u.state() != 0) return;
	}
	if (ai_wait_for_escorts(u)) return;
	const civ3::TradeNet net = civ3::the_trade_net();
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	const auto bombers = [&] { return civ3::player(u32(u.owner())).units_by_strategy()[6] > 0; };
	int32_t best = 9999, tx = -1, ty = -1;
	// The nearest empty tile of its sea within the range of (x, y) by the
	// path's length.
	const auto near = [&](int32_t x, int32_t y) {
		const int32_t side = plus(times(range, 2), 1);
		const int32_t tiles = times(side, side);
		for (int32_t n = 1; n < tiles; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t nx = map::wrap_x(map, plus(x, civ3::deref(dx)));
			const int32_t ny = map::wrap_y(map, plus(y, civ3::deref(dy)));
			if (!inside(map, nx, ny)) continue;
			if (static_cast<int16_t>(map::tile(map, index_of(map, nx, ny)).get_landmass()) != sea ||
			    map::count_units_at(nx, ny, 2, 0xb, -1, -1) != 0)
				continue;
			if (trade_net::set_unit_path(net, u.x(), u.y(), nx, ny, u, u.owner(), 1u, length) > 0 &&
			    civ3::deref(length) < best)
				best = civ3::deref(length), tx = nx, ty = ny;
		}
	};
	const auto head = [&] {
		return trade_net::set_unit_path(net, u.x(), u.y(), tx, ty, u, u.owner(), 0x101u, gaddr<int32_t>(nullptr));
	};
	if (bombers()) {
		const IdList cities = the_city_list();
		const auto landmasses = [&] {
			const uint16_t n = civ3::the_map().stored_continent_count();
			return n ? int32_t{n}
			         : static_cast<int32_t>(u32(civ3::the_map().landmasses().last()) -
			                                u32(civ3::the_map().landmasses().free_count()) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			if (!(u32(civ3::player(u32(u.owner())).unknown_1600()[u32(k)]) & 2)) continue;
			const City home{cities.object(civ3::player(u32(u.owner())).unknown_1608()[u32(k)]).as<City>()};
			if (!home || !ai_holds_near_city(u, home)) continue;
			const int32_t far_y = map::distance_y(map, u.y(), home.y());
			const int32_t far_x = map::distance_x(map, u.x(), home.x());
			if (plus(far_x, far_y) / 2 <= range) return fortify();
			near(home.x(), home.y());
		}
		if (inside(map, tx, ty)) {
			if (const int32_t d = head(); d != 0) return go(d);
		}
	}
	if (bombers()) {
		const IdList cities = the_city_list();
		best = 9999;
		City target{0};
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city = find_city(cities, id);
			if (!city || (!civ3::player(u32(u.owner())).at_war()[u32(city.owner())] && !(owner.contact()[city.owner()] & 0x20)) ||
			    !static_cast<uint8_t>(civ3::cities::on_sea(city, sea)))
				continue;
			const int32_t ax = map::distance_x(map, u.x(), city.x());
			const int32_t far_x = ax < 0 ? minus(0, ax) : ax;
			const int32_t ay = map::distance_y(map, u.y(), city.y());
			const int32_t far_y = ay < 0 ? minus(0, ay) : ay;
			const int32_t larger = far_x > far_y ? far_x : far_y, smaller = far_x < far_y ? far_x : far_y;
			const int32_t d = minus(larger, plus(minus(plus(far_y, far_x) / 2, smaller), 1) / 2);
			civ3::deref(length) = d;
			if (d < best) best = d, target = city;
		}
		if (target) {
			const int32_t far_x = map::distance_x(map, u.x(), target.x());
			const int32_t far_y = map::distance_y(map, u.y(), target.y());
			if (plus(far_y, far_x) / 2 <= range) return fortify();
			best = 9999, tx = -1, ty = -1;
			near(target.x(), target.y());
			if (inside(map, tx, ty)) {
				if (const int32_t d = head(); d != 0) return go(d);
			}
		}
	}
	if (civ3::player(u32(u.owner())).units_by_strategy()[8] == 0 && owner.units_in_production()[8] == 0 &&
	    civ3::units::attack_strength(u) > 0 &&
	    civ3::units::defence_strength(u) > 0 &&
	    static_cast<uint32_t>(civ3::units::carried_count(u)) == 0) {
		civ3::units::ai_naval_power(u);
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
void ai_naval_missile(Unit u) {
	const Map map = the_map();
	const int32_t sea = static_cast<int32_t>(u.adjacent_sea());
	const IdList units = the_unit_list();
	const TileUnits list = the_tile_units();
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	civ3::storage_t<int32_t> next_slot_storage{};
	const gaddr<int32_t> next_slot = civ3::local_view<int32_t>(next_slot_storage).ptr(), dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	int32_t range = 0x16a;
	for (auto id = civ3::map::first_unit_at(u.x(), u.y(), next_slot);
	     id != -1;) {
		if (const Unit m = find_unit(units, id); m && m.container() == u.id() && type_of(m.type()).bombard_range() <= range)
			range = type_of(m.type()).bombard_range();
		const int32_t slot = civ3::deref(next_slot);
		if (list.slots().get() && slot >= 0 && slot <= list.last()) {
			civ3::deref(next_slot) = list.slots()[u32(slot)].next();
			id = list.slots()[u32(slot)].unit();
		} else {
			civ3::deref(next_slot) = -1;
			id = list.no_unit();
		}
	}
	const auto carried = [&] { return civ3::units::carried_count(u); };
	const auto stay = [&] {
		civ3::units::set_escortee(u, -1);
		set_state(u, 1);
	};
	const auto wait = [&] {
		civ3::units::set_escortee(u, -1);
		set_state(u, 0x1d);
		if (static_cast<uint8_t>(u.carry_out_orders()) || u.state() != 0) return;
		stay();
	};
	const auto wander = [&] {
		if (carried() <= 0) return wait();
		int32_t best = 0, tx = -1, ty = -1;
		for (int32_t n = 1; n < 9; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t x = map::wrap_x(map, plus(civ3::deref(dx), u.x()));
			const int32_t y = map::wrap_y(map, plus(u.y(), civ3::deref(dy)));
			if (!inside(map, x, y) ||
			    static_cast<int16_t>(map::tile(map, index_of(map, x, y)).get_landmass()) != sea)
				continue;
			const int32_t holder = map::holder_at(x, y, u.owner(), true);
			if (holder != -1 && holder != u.owner()) continue;
			const int32_t draw = random::draw(the_game().random(), 0x100) & 0xFFFF;
			if (draw > best) best = draw, tx = x, ty = y;
		}
		if (!inside(map, tx, ty)) return wait();
		if (!the_game().ai_patrol() || !((u32(u.id()) ^ ~u32(the_game().turn())) & 1)) return stay();
		const int32_t d = trade_net::set_unit_path(civ3::the_trade_net(), u.x(), u.y(), tx, ty, u, u.owner(), 0x81u, gaddr<int32_t>(nullptr));
		if (d <= 0) return wait();
		civ3::units::set_escortee(u, -1);
		u.step(d, true);
	};
	// The end of a go-to that leads somewhere or nowhere.
	const auto go = [&](int32_t d) {
		if (d <= 0) return wander();
		civ3::units::set_escortee(u, -1);
		u.step(d, false);
	};
	if (ai_wait_for_ready_escorts(u)) return;
	const int32_t next = static_cast<int8_t>(pop_next_move(u));
	if (next > 0) {
		u.step(next, false);
		return;
	}
	if (next < 0) return wander();
	if (u.damage() > 0) {
		civ3::units::set_escortee(u, -1);
		set_state(u, 0x1b);
		if (static_cast<uint8_t>(u.carry_out_orders()) || u.state() != 0) return;
	}
	if (ai_wait_for_escorts(u)) return;
	const civ3::TradeNet net = civ3::the_trade_net();
	const IdList cities = the_city_list();
	const auto head = [&](int32_t x, int32_t y) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), 0x101u, gaddr<int32_t>(nullptr));
	};
	if (carried() == 0) {
		const City here = map::city_at(u.x(), u.y());
		int32_t best = 9999;
		City found{0};
		const auto landmasses = [&] {
			const uint16_t n = civ3::the_map().stored_continent_count();
			return n ? int32_t{n}
			         : static_cast<int32_t>(u32(civ3::the_map().landmasses().last()) -
			                                u32(civ3::the_map().landmasses().free_count()) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			for (int32_t id = 0; id <= cities.last(); ++id) {
				const City city = find_city(cities, id);
				if (!city || city.owner() != u.owner()) continue;
				if (static_cast<int16_t>(map::tile(map, index_of(map, city.x(), city.y())).get_landmass()) != k ||
				    !static_cast<uint8_t>(civ3::cities::on_sea(city, sea)) ||
				    map::count_units_at(city.x(), city.y(), 2, 0xf, -1, -1) <= 0 ||
				    map::count_units_at(city.x(), city.y(), 2, 0x11, -1, -1) != (city == here ? 1 : 0))
					continue;
				if (city == here) {
					found = here;
					break;
				}
				if (trade_net::set_unit_path(net, u.x(), u.y(), city.x(), city.y(), u, u.owner(), 1u, length) > 0 &&
				    civ3::deref(length) < best)
					best = civ3::deref(length), found = city;
			}
		}
		if (found) {
			if (found == here) return stay();
			if (const int32_t d = head(found.x(), found.y()); d != 0) return go(d);
		}
	}
	if (carried() > 0) {
		for (int32_t pass = 0; pass < 2; ++pass) {
			int32_t most = 0, best = 9999, tx = -1, ty = -1;
			for (int32_t id = 0; id <= cities.last(); ++id) {
				const City city = find_city(cities, id);
				if (!city) continue;
				const int32_t value = ai_nuke_value(u, city, pass == 0 ? 1u : 0u);
				if (value <= most) continue;
				const int32_t far_y = map::distance_y(map, u.y(), city.y());
				const int32_t far_x = map::distance_x(map, u.x(), city.x());
				if (plus(far_x, far_y) / 2 <= range) {
					most = value, best = 0, tx = u.x(), ty = u.y();
					continue;
				}
				const int32_t side = plus(times(range, 2), 1);
				const int32_t tiles = times(side, side);
				for (int32_t n = 1; n < tiles; ++n) {
					map::neighbor_offset(n, dx, dy);
					const int32_t x = map::wrap_x(map, plus(city.x(), civ3::deref(dx)));
					const int32_t y = map::wrap_y(map, plus(city.y(), civ3::deref(dy)));
					if (!inside(map, x, y) ||
					    static_cast<int16_t>(map::tile(map, index_of(map, x, y)).get_landmass()) != sea ||
					    map::count_units_at(x, y, 2, 0x11, -1, -1) != 0)
						continue;
					if (trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), 1u, length) > 0 &&
					    civ3::deref(length) < best)
						best = civ3::deref(length), most = value, tx = x, ty = y;
				}
			}
			if (!inside(map, tx, ty)) continue;
			if (u.x() == tx && u.y() == ty) {
				wake_passengers(u);
				return stay();
			}
			if (const int32_t d = head(tx, ty); d != 0) return go(d);
			break;
		}
	}
	if (civ3::player(u32(u.owner())).units_by_strategy()[8] == 0 && player_at(u.owner()).units_in_production()[8] == 0 &&
	    civ3::units::attack_strength(u) > 0 &&
	    civ3::units::defence_strength(u) > 0 && carried() == 0) {
		civ3::units::ai_naval_power(u);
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
void ai_naval_power(Unit u) {
	constexpr const char* fn = "unit_ai_naval_power";
	const Map map = the_map();
	const int32_t sea = static_cast<int32_t>(u.adjacent_sea());
	const civ3::TradeNet net = civ3::the_trade_net();
	const IdList cities = the_city_list();
	civ3::storage_t<int32_t> attack_length_storage{};
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr(), attack_length = civ3::local_view<int32_t>(attack_length_storage).ptr();
	const auto tile_at = [&](int32_t x, int32_t y) { return map::tile(map, index_of(map, x, y)); };
	const auto land_of = [&](int32_t x, int32_t y) { return static_cast<int16_t>(tile_at(x, y).get_landmass()); };
	const auto ability = [&](int32_t a) { return has_ability(u, a); };
	const auto enemy0 = [&](int32_t p) { return static_cast<uint8_t>(u.is_enemy_of_player(p, false)) != 0; };
	const auto fortify = [&] {
		civ3::units::set_escortee(u, -1);
		set_state(u, 1);
	};
	// A state that its orders or go-to may carry on from: whether they did.
	const auto settle = [&](int32_t state) {
		civ3::units::set_escortee(u, -1);
		set_state(u, state);
		return static_cast<uint8_t>(u.carry_out_orders()) || u.state() != 0;
	};
	const auto wait = [&] {
		if (!settle(0x1d)) fortify();
	};
	// The neighbour n of (x, y) by neighbor_offset, wrapped and cut to 16
	// bits as the code keeps it, if it is on the map.
	const auto around = [&](int32_t n, int32_t x, int32_t y, int32_t& nx, int32_t& ny) {
		map::neighbor_offset(n, dx, dy);
		nx = map::wrap_x(map, plus(x, civ3::deref(dx))) & 0xFFFF;
		ny = map::wrap_y(map, plus(civ3::deref(dy), y)) & 0xFFFF;
		return nx < map.width() && ny < map.height();
	};
	const auto tiles_in = [&](int32_t range) {
		const int32_t side = plus(times(range, 2), 1);
		return times(side, side);
	};
	const auto bombard_range = [&] { return type_of(u.type()).bombard_range().get(); };
	const auto bombards = [&] { return type_of(u.type()).bombard_strength() > 0 && !ability(3); };
	const auto home_of = [&](int32_t k) {
		return City{cities.object(civ3::player(u32(u.owner())).unknown_1608()[u32(k)]).as<City>()};
	};
	const auto held_near = [&](City city) { return ai_holds_near_city(u, city); };
	// Whether a city at the tile is its owner's city of its landmass and the
	// owner holds a tile near it.
	const auto besieged_home = [&](int32_t x, int32_t y) {
		const City city = map::city_at(x, y);
		if (!city) return false;
		const int32_t id = city.id();
		return id == civ3::player(u32(u.owner())).unknown_1608()[u32(land_of(city.x(), city.y()))] &&
		       held_near(city);
	};
	const auto only = [&](int32_t filter) {
		return units::count_at(u, u32(filter), -1, 1, -1);
	};
	const auto here = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto path = [&](int32_t x, int32_t y, uint32_t flags, gaddr<int32_t> len) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), flags, len);
	};
	const auto landmasses = [&] {
		const uint16_t n = civ3::the_map().stored_continent_count();
		return n ? int32_t{n}
		         : static_cast<int32_t>(u32(civ3::the_map().landmasses().last()) -
		                                u32(civ3::the_map().landmasses().free_count()) + 1);
	};
	// The map's tiles by index, as the code finds a tile's coordinates.
	const auto each_tile = [&](auto&& visit) {
		for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t y = quotient(i & 0xFFFF, half, fn);
			const int32_t x = plus(y & 1, times((i & 0xFFFF) % half, 2));
			if (!visit(x, y)) return;
		}
	};
	const auto own_territory = [&](int32_t x, int32_t y) {
		const int32_t t = static_cast<uint8_t>(tile_at(x, y).get_territory());
		return t == 0 || t == u.owner() || enemy0(t);
	};

	if ((u.status() & 4) && !ability(2)) {
		if (static_cast<uint8_t>(tile_at(u.x(), u.y()).is_chokepoint())) return fortify();
		int32_t x, y;
		if (!ability(7))
			for (int32_t n = 1; n < 9; ++n)
				if (around(n, u.x(), u.y(), x, y) && besieged_home(x, y)) return fortify();
		if (bombards())
			for (int32_t n = 1; n < tiles_in(bombard_range()); ++n)
				if (around(n, u.x(), u.y(), x, y) && besieged_home(x, y)) return fortify();
		return wait();
	}
	if (can_heal_at(u, u.x(), u.y()) && u.damage() > 0) return fortify();
	// The end of a go-to: a step where it leads somewhere, a wander where it
	// leads nowhere.
	int32_t direction = static_cast<int8_t>(pop_next_move(u));
	if (direction > 0) {
		u.step(direction, false);
		return;
	}
	const auto decide = [&]() -> int32_t {
		// The escortees it seeks: loaded, away from a city and slower, then
		// with fewer of these.
		constexpr std::array<std::array<uint32_t, 3>, 4> escortees{{{1, 1, 1}, {0, 1, 1}, {0, 0, 1}, {0, 0, 0}}};
		for (const auto& [loaded, away, slower] : escortees)
			for (int32_t s : {10, 11})
				if (civ3::units::seek_escortee(u, s, slower, away, loaded)) return -2;
		// The attack.
		{
			int32_t best = 0, fewest = 9999, tx = -1, ty = -1;
			for (int32_t n = 1; n < 0x121; ++n) {
				int32_t x, y;
				if (!around(n, u.x(), u.y(), x, y) || land_of(x, y) != sea) continue;
				const int32_t holder = map::holder_at(x, y, u.owner(), true);
				if (holder == -1 || !enemy0(holder)) continue;
				int32_t value = fighter::eval_tile_vulnerability(the_fighter(), u, x, y);
				const bool held = flag_place(u, x, y);
				if (held) value = plus(value, 0x100);
				const biq::Civilization civ =
				    civ3::the_scenario().civilizations()[u32(civ3::player(u32(u.owner())).race())];
				const auto aggression = static_cast<int32_t>(civ.effective_aggression());
				if (value < plus(times(aggression, 8), 0x100)) continue;
				if (!held) value = unguarded(u, x, y, value);
				if (value <= best || path(x, y, 0x81u, attack_length) <= 0) continue;
				const int32_t len = civ3::deref(attack_length);
				int32_t turns = 0;
				if (len > 0) {
					turns = path_turns(u, len, fn);
					if (turns > 1 && !static_cast<uint8_t>(civ3::map::territory_near(civ3::the_map(), x, y, u.owner())))
						continue;
				}
				if (turns <= fewest) fewest = turns, best = value, tx = x, ty = y;
			}
			if (inside(map, tx, ty))
				if (const int32_t d = path(tx, ty, 0x181u, gaddr<int32_t>(nullptr)); d != 0) return d;
		}
		if (u.damage() > 0 && settle(0x1b)) return -2;
		if (bombards()) {
			int32_t best = 0, tx = -1, ty = -1;
			for (int32_t n = 1; n < tiles_in(bombard_range()); ++n) {
				int32_t x, y;
				if (!around(n, u.x(), u.y(), x, y)) continue;
				const int32_t value = ai_bombard_value(u, x, y, 1u);
				if (value > best) best = value, tx = x, ty = y;
			}
			if (inside(map, tx, ty)) {
				civ3::units::set_escortee(u, -1);
				units::bombard(u, tx, ty);
				return -2;
			}
		}
		if (static_cast<uint8_t>(tile_at(u.x(), u.y()).is_chokepoint()) && own_territory(u.x(), u.y()) && only(4) == 1) {
			fortify();
			return -2;
		}
		int32_t best = 9999, tx = -1, ty = -1;
		const auto consider = [&](int32_t x, int32_t y) {
			if (path(x, y, 1u, length) > 0 && civ3::deref(length) < best) best = civ3::deref(length), tx = x, ty = y;
		};
		const auto head = [&]() -> int32_t {
			if (!inside(map, tx, ty)) return 0;
			return path(tx, ty, 0x101u, gaddr<int32_t>(nullptr));
		};
		if (map.tile_count()) {
			each_tile([&](int32_t x, int32_t y) {
				if (land_of(x, y) != sea || !static_cast<uint8_t>(tile_at(x, y).is_chokepoint()) || !own_territory(x, y))
					return true;
				const int32_t mx = x & 0xFFFF, my = y & 0xFFFF;
				if (map::count_units_at(mx, my, 4, u.owner(), 1, -1) == 0) consider(mx, my);
				return true;
			});
			if (const int32_t d = head(); d != 0) return d;
		}
		bool stayed = false;
		if (!ability(7)) {
			best = 9999, tx = -1, ty = -1;
			for (int32_t k = 0; k < landmasses() && !stayed; ++k) {
				if (!(u32(civ3::player(u32(u.owner())).unknown_1600()[u32(k)]) & 2)) continue;
				const City home = home_of(k);
				if (!home || !held_near(home) || !enemy0(home.owner()) ||
				    !static_cast<uint8_t>(civ3::cities::on_sea(home, sea)) ||
				    !cities::can_trade_via_water(home))
					continue;
				bool blocked = false;
				for (int32_t n = 1; n < 9 && !blocked; ++n) {
					int32_t x, y;
					if (!around(n, home.x(), home.y(), x, y) || !static_cast<uint8_t>(tile_at(x, y).is_water())) continue;
					if (land_of(x, y) != sea) {
						blocked = true;
						break;
					}
					if (map::combat_occupier_at(x, y, u.owner(), true) == -1) continue;
					const int32_t occupier = map::combat_occupier_at(x, y, home.owner(), false);
					if (occupier != -1 && !civ3::player(u32(home.owner())).at_war()[u32(occupier)]) blocked = true;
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
					} else if (map::count_units_at(x, y, 4, u.owner(), 1, -1) == 0) {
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
				if (!(u32(civ3::player(u32(u.owner())).unknown_1600()[u32(k)]) & 2)) continue;
				const City home = home_of(k);
				if (!home || !held_near(home) || !enemy0(home.owner()) ||
				    !static_cast<uint8_t>(civ3::cities::on_sea(home, sea)))
					continue;
				for (int32_t n = 1; n < tiles_in(bombard_range()); ++n) {
					int32_t x, y;
					if (!around(n, home.x(), home.y(), x, y) || land_of(x, y) != sea) continue;
					if (here(x, y)) {
						if (only(7) < 3) {
							stayed = true;
							break;
						}
					} else if (map::count_units_at(x, y, 7, u.owner(), 1, -1) < 2) {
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
			if (map.tile_count()) {
				each_tile([&](int32_t x, int32_t y) {
					if (land_of(x, y) != sea || static_cast<int32_t>(tile_at(x, y).terrain_type()) != 0xb) return true;
					const int32_t mx = x & 0xFFFF, my = y & 0xFFFF;
					for (int32_t n = 1; n < tiles_in(bombard_range()); ++n) {
						int32_t bx, by;
						if (!around(n, mx, my, bx, by) || ai_bombard_value(u, bx, by, 0u) <= 0) continue;
						consider(mx, my);
						break;
					}
					return true;
				});
				if (const int32_t d = head(); d != 0) return d;
			}
		}
		const uint32_t sea_flags = u32(civ3::player(u32(u.owner())).unknown_1604()[u32(sea)]);
		const Player owner = player_at(u.owner());
		const bool unguarded_sea =
		    sea_flags == 0 ||
		    (!(sea_flags & 2) && (!ability(0xb) || players::knows_tech_with_flags(owner, 0x2000u) ||
		                          players::count_wonders_with_flag(owner, 1u, City{0}) != 0)) ||
		    (!(u32(civ3::player(u32(u.owner())).unknown_1604()[u32(sea)]) & 4) &&
		     (!ability(0xc) || players::knows_tech_with_flags(owner, 0x4000u)));
		if (unguarded_sea) {
			const auto guards = players::units_in_state_on(owner, 0x1a, sea);
			const int32_t wars = players::war_count(owner, true);
			if (guards < (wars != 0 ? 1 : 2) && settle(0x1a)) return -2;
		}
		int32_t most = 0;
		best = 9999, tx = -1, ty = -1;
		if (!map.tile_count()) return -1;
		each_tile([&](int32_t x, int32_t y) {
			if (land_of(x, y) != sea) return true;
			const int32_t mx = x & 0xFFFF, my = y & 0xFFFF;
			const int32_t holder = map::holder_at(mx, my, u.owner(), true);
			if (holder == -1 || !enemy0(holder)) return true;
			const int32_t odds = fighter::eval_tile_vulnerability(the_fighter(), u, mx, my);
			int32_t value = odds / 64;
			if (flag_place(u, mx, my)) {
				value = plus(value, 4);
			} else {
				if (holder == 0) value /= 2;
				value = unguarded(u, mx, my, value);
			}
			if (value <= 0 || value < most || path(mx, my, 0x81u, length) <= 0) return true;
			const int32_t len = civ3::deref(length);
			if (holder == 0 && len > 0) {
				const int32_t spare = minus(max_move_points(u), u.moves_used());
				const int32_t left = spare < 0 ? 0 : spare > 9999 ? 9999 : spare;
				const int32_t spent = minus(max_move_points(u), left);
				if (plus(quotient(plus(minus(len, 1), spent), max_move_points(u), fn), 1) > 4) return true;
			}
			if (len < best) best = len, most = value, tx = mx, ty = my;
			return true;
		});
		if (!inside(map, tx, ty)) return -1;
		return path(tx, ty, 0x181u, gaddr<int32_t>(nullptr));
	};
	if (direction == 0) {
		direction = decide();
		if (direction == -2) return;
	}
	if (direction > 0) {
		civ3::units::set_escortee(u, -1);
		u.step(direction, false);
		return;
	}
	int32_t best = 0, tx = -1, ty = -1;
	for (int32_t n = 1; n < 9; ++n) {
		int32_t x, y;
		if (!around(n, u.x(), u.y(), x, y) || land_of(x, y) != sea || (x == u.previous_x() && y == u.previous_y())) continue;
		civ3::map::nearest_city(x, y, u.owner(), -1, -1, -1, civ3::City(0));
		const int32_t draw =
		    civ3::map::nearest_city_steps() < 10 ? random::draw(the_game().random(), 0x100) & 0xFFFF : 0;
		if (draw > best && path(x, y, 0x81u, gaddr<int32_t>(nullptr)) > 0) best = draw, tx = x, ty = y;
	}
	if (inside(map, tx, ty)) {
		if (!the_game().ai_patrol() || !((u32(u.id()) ^ ~u32(the_game().turn())) & 1)) return fortify();
		if (const int32_t d = path(tx, ty, 0x81u, gaddr<int32_t>(nullptr)); d > 0) {
			civ3::units::set_escortee(u, -1);
			u.step(d, true);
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
void ai_naval_transport(Unit u) {
	civ3::storage_t<int32_t> direction_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> walk_next_storage{};
	civ3::storage_t<int32_t> next_storage{};
	civ3::storage_t<int32_t> next_value{};
	constexpr const char* fn = "unit_ai_naval_transport";
	const Map map = the_map();
	const civ3::TradeNet net = civ3::the_trade_net();
	const IdList units = the_unit_list();
	const IdList cities = the_city_list();
	const TileUnits list = the_tile_units();
	const Player owner = player_at(u.owner());
	civ3::storage_t<int32_t> ndy_storage{};
	civ3::storage_t<int32_t> ndx_storage{};
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> sea_of_storage{};
	civ3::storage_t<int32_t> dir_storage{};
	const gaddr<int32_t> dir(civ3::local_view<int32_t>(dir_storage).ptr()), sea_of(civ3::local_view<int32_t>(sea_of_storage).ptr()),
	    length(civ3::local_view<int32_t>(length_storage).ptr()), ndx(civ3::local_view<int32_t>(ndx_storage).ptr()), ndy(civ3::local_view<int32_t>(ndy_storage).ptr());
	const auto F = [&](gaddr<int32_t> a) { return civ3::deref(a); };
	const int32_t sea = static_cast<int32_t>(u.adjacent_sea());
	// From below the path's length, which the port search reads after asking
	// the capital's landmass.
	const auto land_of = [&](int32_t x, int32_t y) {
		return landmass_of(map::tile(map, index_of(map, x, y)));
	};
	const auto here = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto path = [&](int32_t x, int32_t y, uint32_t flags, gaddr<int32_t> len) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), flags, len);
	};
	const auto clear_target = [&] { u.target_x() = -1, u.target_y() = -1; };
	const auto fortify = [&] {
		civ3::units::set_escortee(u, -1);
		set_state(u, 1);
	};
	const auto set_down = [&](int32_t x, int32_t y) {
		clear_target();
		civ3::units::set_escortee(u, -1);
		disembark_passengers(u, x, y);
	};
	const auto count_with = [&](int32_t filter, int32_t a, int32_t b, int32_t d) {
		return units::count_at(u, u32(filter), a, b, d);
	};
	const auto turns = [&](int32_t len) { return path_turns(u, len, fn); };
	// The walk of a tile's units by tile_units_get, `next` in the frame.
	const auto walk = [&](int32_t first, gaddr<int32_t> next, auto&& visit) {
		for (int32_t id = first; id != -1;) {
			if (const Unit k = find_unit(units, id); k && !visit(k)) return;
			const int32_t slot = F(next);
			if (list.slots().get() && slot >= 0 && slot <= list.last()) {
				civ3::deref(next) = list.slots()[u32(slot)].next();
				id = list.slots()[u32(slot)].unit();
			} else {
				civ3::deref(next) = -1;
				id = list.no_unit();
			}
		}
	};
	// The tile's unit from below the path's length too, which the port
	// search reads after its walk.
	const auto first_unit = [&](Tile t, gaddr<int32_t> next) {
		return tile_units::get(list, static_cast<int32_t>(t.get_unit()), next);
	};
	const auto tile_count = [&] { return int32_t{map.tile_count()}; };
	// The last tile a search of the map visited this turn, which the port
	// search asks after (none where no search ran).
	bool scanned = false;
	int32_t last_x = 0, last_y = 0;
	// The map's tiles by index, cut to 16 bits as the code keeps them.
	const auto each_tile = [&](auto&& visit) {
		for (int32_t i = 0; i < tile_count(); ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t y = quotient(i & 0xFFFF, half, fn);
			const int32_t x = plus(y & 1, times((i & 0xFFFF) % half, 2));
			scanned = true, last_x = x & 0xFFFF, last_y = y;
			visit(x & 0xFFFF, y & 0xFFFF);
		}
	};
	// Whether (x, y) is a coast of its sea where it may drop its passengers.
	const auto coast = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(civ3::map::sea_direction(civ3::the_map(), x, y, u.owner(), dir, sea_of)) &&
		       F(dir) != 0 && F(sea_of) == sea &&
		       ai_can_drop_at(u, x, y, true);
	};
	// The tile of the sea next to a coast in its direction.
	const auto offshore = [&](int32_t d, int32_t x, int32_t y, int32_t& nx, int32_t& ny) {
		map::neighbor_offset(d, ndx, ndy);
		nx = map::wrap_x(map, plus(F(ndx), x));
		ny = map::wrap_y(map, plus(F(ndy), y));
	};

	if (can_heal_at(u, u.x(), u.y()) && u.damage() > 0) {
		clear_target();
		return fortify();
	}
	if (ai_wait_for_ready_escorts(u)) return;
	civ3::local_view<int32_t>(direction_storage) = static_cast<int8_t>(pop_next_move(u));
	int32_t direction = civ3::local_view<int32_t>(direction_storage);
	const auto alive_after = [&] {
		const int32_t left = civ3::clamp_int(minus(max_hit_points(u), u.damage()), 0, 9999);
		return left != 0;
	};
	if (direction > 0) {
		civ3::units::set_escortee(u, -1);
		u.step(direction, false);
		if (!alive_after() || !map::in_bounds(map, u.target_x(), u.target_y())) return;
		if (civ3::map::distance_sum(civ3::the_map(), u.x(), u.y(), u.target_x(), u.target_y()) != 1)
			return;
		const int32_t tx = u.target_x(), ty = u.target_y();
		clear_target();
		disembark_passengers(u, tx, ty);
		return;
	}
	// The searches for its passengers: the direction they give, or 0 to go
	// on, or -2 where they ended its turn.
	const auto loaded = [&]() -> int32_t {
		if (ai_wait_for_escorts(u)) {
			clear_target();
			return -2;
		}
		if (the_game().flags() & 0x24000) {
			if (count_with(0x14, u.id(), -1, -1) > 0 || count_with(0x16, u.id(), -1, -1) > 0) {
				civ3::MapBuilding home{0};
				if (the_game().flags() & 0x20000) home = ai_captive_home(u);
				int32_t hx = 0, hy = 0;
				bool found = false;
				if ((the_game().flags() & 0x20000) && home) {
					hx = home.x(), hy = home.y(), found = true;
				} else if (const City capital{cities.object(civ3::player(u32(u.owner())).capital()).as<City>()}; capital) {
					hx = capital.x(), hy = capital.y(), found = true;
				} else if (home) {
					hx = home.x(), hy = home.y(), found = true;
				}
				if (found) {
					const int16_t land = map::tile_at(hx, hy).get_landmass();
					int32_t nearest = 9999, way = 0, tx = -1, ty = -1;
					if (tile_count())
						each_tile([&](int32_t x, int32_t y) {
							if (map::tile_at(x, y).get_landmass() != land || !coast(x, y)) return;
							const int32_t holder = map::holder_at(x, y, -1, true);
							bool allowed = false;
							if ((the_game().flags() & 0x20000) && civ3::player(u32(u.owner())).race() != 0) {
								const biq::GameSetup setup = civ3::the_scenario().game_setup();
								const int32_t theirs = biq::game_setup::civ_alliance(setup, civ3::player(u32(holder)).race());
								allowed = biq::game_setup::civ_alliance(setup, civ3::player(u32(u.owner())).race()) == theirs;
							}
							if (!allowed && holder != -1 && holder != u.owner()) return;
							const int32_t d = map::distance(map, x, y, hx, hy);
							civ3::deref(length) = d;
							if (d < nearest) nearest = d, way = F(dir), tx = x, ty = y;
						});
					if (map::in_bounds(map, tx, ty)) {
						int32_t nx, ny;
						offshore(way, tx, ty, nx, ny);
						if (here(nx, ny)) {
							set_down(tx, ty);
							return -2;
						}
						if (path(nx, ny, 1u, length) > 0) {
							u.target_x() = tx, u.target_y() = ty;
							if (const int32_t d = path(nx, ny, 0x101u, gaddr<int32_t>(nullptr)); d != 0) return d;
						}
					}
				}
			} else if (minus(civ3::units::capacity(u), civ3::units::carried_count(u)) >= 0 &&
			           minus(civ3::units::capacity(u), civ3::units::carried_count(u)) > 0) {
				int32_t nearest = 7, tx = -1, ty = -1;
				const City capital{cities.object(civ3::player(u32(u.owner())).capital()).as<City>()};
				const int16_t land = land_of(capital.x(), capital.y());
				if (count_with(0x15, u.owner(), -1, -1) > 0 && land_of(u.x(), u.y()) != land) {
					clear_target();
					fortify();
					return -2;
				}
				const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), walk_next = civ3::local_view<int32_t>(walk_next_storage).ptr();
				for (int32_t n = 0; n < 0xa9; ++n) {
					map::neighbor_offset(n, dx, dy);
					const int32_t x = map::wrap_x(map, plus(F(dx), u.x()));
					const int32_t y = map::wrap_y(map, plus(F(dy), u.y()));
					if (land_of(x, y) != land && map::in_bounds(map, x, y))
						walk(first_unit(map::tile(map, index_of(map, x, y)), walk_next), walk_next, [&](Unit k) {
							if (type_of(k.type()).unit_class() != 0 || k.owner() != u.owner() || k.captive_race() == -1 || k.container() != -1 ||
							    !map::city_at(k.x(), k.y()) || path(k.x(), k.y(), 1u, length) == 0)
								return true;
							const int32_t d = map::distance(map, u.x(), u.y(), k.x(), k.y());
							civ3::deref(length) = d;
							if (d < nearest) nearest = d, tx = k.x(), ty = k.y();
							return true;
						});
					if (nearest <= 0) break;
				}
				if (inside(map, tx, ty))
					if (const int32_t d = path(tx, ty, 0x101u, gaddr<int32_t>(nullptr)); d != 0) return d;
			}
		}
		if (count_with(0xb, 0xd, u.id(), -1) > 0) {
			const int32_t defenders = count_with(0xb, 1, u.id(), -1);
			if (plus(defenders, count_with(0xb, 0, u.id(), -1)) > 0) {
				// The passes keep what the earlier ones found.
				int32_t most = 0, fewest = 0, site_x = -1, site_y = -1, tx = -1, ty = -1;
				for (int32_t pass = 0; pass < 3; ++pass) {
					if (tile_count())
						each_tile([&](int32_t x, int32_t y) {
							if (y == 0 || y >= map.height() - 1 || !coast(x, y)) return;
							const int32_t holder = map::holder_at(x, y, -1, true);
							if ((holder != -1 && holder != u.owner()) || !site_unclaimed(u, x, y)) return;
							const int32_t value = ai::city_site_value(the_game(), x, y, u.owner(), false, gaddr<int32_t>(nullptr));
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
						if (const int32_t d = path(tx, ty, 0x101u, gaddr<int32_t>(nullptr)); d != 0) return d;
					}
				}
			}
		}
		if (tile::has_city(map::tile(map, index_of(map, u.x(), u.y())))) {
			const gaddr<int32_t> next = civ3::local_view<int32_t>(next_storage).ptr();
			walk(civ3::map::first_unit_at(u.x(), u.y(), next), next, [&](Unit k) {
				if (k.container() == u.id() && strategy(k.type(), 13)) disembark(k, -1, -1);
				return true;
			});
		}
		if (civ3::units::carried_count(u) <= 0 || count_with(0xb, 0xd, u.id(), -1) != 0 ||
		    players::war_count(owner, true) <= 0)
			return 0;
		const bool attackers = count_with(0xd, u.id(), -1, -1) > 0;
		int32_t fewest = 9999, site_x = -1, site_y = -1, tx = -1, ty = -1;
		const auto landmasses = [&] {
			const uint16_t n = civ3::the_map().stored_continent_count();
			return n ? int32_t{n}
			         : static_cast<int32_t>(u32(civ3::the_map().landmasses().last()) -
			                                u32(civ3::the_map().landmasses().free_count()) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			const City goal{cities.object(owner.unknown_160c()[u32(k)]).as<City>()};
			if (!goal) continue;
			int32_t nearest = 9999, way = 0, cx = -1, cy = -1;
			if (tile_count())
				each_tile([&](int32_t x, int32_t y) {
					if (land_of(x, y) != k || !coast(x, y)) return;
					const int32_t holder = map::holder_at(x, y, -1, true);
					if (holder != -1 && holder != u.owner() &&
					    (!attackers || (!owner.at_war()[u32(holder)] && !(owner.contact()[u32(holder)] & 0x20))))
						return;
					const int32_t d = map::distance(map, x, y, goal.x(), goal.y());
					civ3::deref(length) = d;
					if (d >= nearest || !can_disembark_anything(u, x, y)) return;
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
			const Continent continent = civ3::the_map().continents()[u32(k)];
			if (continent.tile_count() < 0x15) civ3::deref(length) = times(F(length), 2);
			if (F(length) < fewest) fewest = F(length), site_x = cx, site_y = cy, tx = nx, ty = ny;
		}
		if (!inside(map, tx, ty) || !inside(map, site_x, site_y)) return 0;
		if (here(tx, ty)) {
			set_down(site_x, site_y);
			return -2;
		}
		if (u.damage() != 0 && fewest > 0 && turns(fewest) > 1) return 0;
		u.target_x() = site_x, u.target_y() = site_y;
		return path(tx, ty, 0x101u, gaddr<int32_t>(nullptr));
	};
	if (direction == 0) {
		direction = loaded();
		if (direction == -2) return;
	}
	const auto wait = [&] {
		civ3::units::set_escortee(u, -1);
		set_state(u, 0x1d);
		const bool carried_on = static_cast<uint8_t>(u.carry_out_orders()) || u.state() != 0;
		clear_target();
		if (!carried_on) fortify();
	};
	const auto go = [&](int32_t d) {
		if (d <= 0) return wait();
		civ3::units::set_escortee(u, -1);
		u.step(d, false);
		const int32_t left = minus(max_hit_points(u), u.damage());
		if (left < 0 || (left <= 9999 && left == 0)) return;
		const int32_t tx = u.target_x(), ty = u.target_y();
		if (!inside(map, tx, ty)) return;
		if (plus(map::distance_x(map, u.x(), tx), map::distance_y(map, u.y(), ty)) / 2 != 1) return;
		clear_target();
		disembark_passengers(u, tx, ty);
	};
	if (direction != 0) return go(direction);
	// With nothing else to do.
	if (tile::has_city(map::tile(map, index_of(map, u.x(), u.y())))) {
		const gaddr<int32_t> next = civ3::local_view<int32_t>(next_storage).ptr();
		const int32_t first =
		    map::in_bounds(map, u.x(), u.y()) ? first_unit(map::tile_at(u.x(), u.y()), next) : -1;
		walk(first, next, [&](Unit k) {
			if (k.container() == u.id()) disembark(k, -1, -1);
			return true;
		});
	}
	if (u.damage() > 0) {
		civ3::units::set_escortee(u, -1);
		set_state(u, 0x1b);
		if (static_cast<uint8_t>(u.carry_out_orders()) || u.state() != 0) return clear_target();
	}
	bool captives = false;
	for (int32_t id = 0; id <= units.last() && !captives; ++id) {
		const Unit k = find_unit(units, id);
		captives = k && k.owner() == u.owner() && k.captive_race() != -1 && map::city_at(k.x(), k.y());
	}
	const auto landmasses = [&] {
		const uint16_t n = civ3::the_map().stored_continent_count();
		return n ? int32_t{n}
		         : static_cast<int32_t>(u32(civ3::the_map().landmasses().last()) -
		                                u32(civ3::the_map().landmasses().free_count()) + 1);
	};
	// The search of a port, with the count of transports and the captive by
	// `first`: the city, or none.
	const auto port = [&](bool first) {
		const City capital{cities.object(civ3::player(u32(u.owner())).capital()).as<City>()};
		const City at = map::city_at(u.x(), u.y());
		int32_t fewest = 9999;
		City found{0};
		for (int32_t k = 0; k < landmasses(); ++k) {
			if (first) {
				const int16_t mine = land_of(u.x(), u.y());
				if (civ3::players::strategy_units_on(owner, 0xa, k) > (mine == k ? 1 : 0)) continue;
			}
			for (int32_t id = 0; id <= cities.last(); ++id) {
				const City city = find_city(cities, id);
				if (!city || city.owner() != u.owner() || land_of(city.x(), city.y()) != k ||
				    !static_cast<uint8_t>(civ3::cities::on_sea(city, sea)) ||
				    map::count_units_at(city.x(), city.y(), 2, 0xa, -1, -1) > (city == at ? 1 : 0))
					continue;
				if (city == at) {
					fewest = 0, found = at;
					break;
				}
				if (path(city.x(), city.y(), 1u, length) <= 0) continue;
				const int32_t count = civ3::player(u32(u.owner())).cities_on_landmass()[u32(k)];
				civ3::deref(length) = plus(F(length), 100 / (count < 1 ? 1 : count));
				// The game's: the tile asked after is the last search's, not the
				// city's.
				if (first && captives && scanned && map::in_bounds(map, last_x, last_y)) {
					const gaddr<int32_t> next = civ3::local_view<int32_t>(next_value).ptr();
					walk(first_unit(map::tile(map, index_of(map, last_x, last_y)), next), next, [&](Unit k2) {
						if (k2.captive_race() == -1) return true;
						civ3::deref(length) = F(length) / 4;
						return false;
					});
				}
				if (capital) {
					const auto connected = [&](City place) {
						return map::tile(map, index_of(map, place.x(), place.y())).connected_city()[u32(u.owner())];
					};
					if (connected(city) != connected(capital)) civ3::deref(length) = times(F(length), 2);
					if (land_of(capital.x(), capital.y()) != k) civ3::deref(length) = times(F(length), 2);
				}
				if (F(length) < fewest) fewest = F(length), found = city;
			}
		}
		return std::pair{found, at};
	};
	const auto head_for = [&](City city, City at) {
		if (city == at) {
			clear_target();
			fortify();
			return;
		}
		clear_target();
		go(path(city.x(), city.y(), 0x101u, gaddr<int32_t>(nullptr)));
	};
	if (const auto [city, at] = port(true); city) {
		if (city == at) return head_for(city, at);
		clear_target();
		if (const int32_t d = path(city.x(), city.y(), 0x101u, gaddr<int32_t>(nullptr)); d != 0) return go(d);
	}
	if (civ3::player(u32(u.owner())).units_by_strategy()[8] == 0 && owner.units_in_production()[8] == 0 &&
	    civ3::units::attack_strength(u) > 0 &&
	    civ3::units::defence_strength(u) > 0 &&
	    static_cast<uint32_t>(civ3::units::carried_count(u)) == 0) {
		clear_target();
		civ3::units::ai_naval_power(u);
		return;
	}
	if (const auto [city, at] = port(false); city) return head_for(city, at);
	wait();
}

} // namespace civ3::units


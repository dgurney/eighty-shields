#include "civ3/game/ai.h"

#include "ai_movement.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/clamp.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/game/map_queries.h"
#include "civ3/crt/runtime.h"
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
#include "civ3/game/state.h"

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

using namespace civ3::units::ai_movement;

// The turns a path of `length` takes the unit, as the AI's searches count
// them: none for none, else by its moves left this turn.
int32_t path_turns(Unit u, int32_t length, const char* fn) {
	if (length < 1) return 0;
	const int32_t used = u.moves_used();
	const int32_t left = civ3::clamp_int(civ3::units::max_move_points(u) - used, 0, 9999);
	const int32_t spent = civ3::units::max_move_points(u) - left;
	return civ3::checked_div(spent - 1 + length, civ3::units::max_move_points(u), fn) + 1;
}

// Whether (x, y) is a flags' place the unit's owner guards: a unit of
// filter 0x12 in a regicide game (0x1800), a victory location (0x2000),
// filter 0x13 in a flag game.
bool flag_place(Unit u, int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	if ((civ3::the_game().flags() & 0x1800) && civ3::map::count_units_at(x, y, 0x12u, u.owner(), -1, -1) > 0)
		return true;
	if ((civ3::the_game().flags() & 0x2000) &&
	    static_cast<uint8_t>(civ3::map::tile_at(map, x, y).has_victory_location()))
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

} // namespace

namespace civ3::units {

// The shortest bomber range determines how close the carrier must get.
void ai_carrier(Unit u) {
	const Map map = the_map();
	const int32_t sea = static_cast<int32_t>(u.adjacent_sea());
	const Player owner = civ3::player(u.owner());
	int32_t range = 0x16a;
	for (int32_t t = 0; t < civ3::the_scenario().unit_type_count(); ++t)
		if (strategy(t, 6) && owner.unit_type_counts()[t] > 0 && civ3::scenario::unit_type(t).operational_range() <= range)
			range = civ3::scenario::unit_type(t).operational_range();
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
	const auto bombers = [&] { return civ3::player(u.owner()).units_by_strategy()[6] > 0; };
	int32_t best = 9999, tx = -1, ty = -1;
	// The nearest empty tile of its sea within the range of (x, y) by the
	// path's length.
	const auto near = [&](int32_t x, int32_t y) {
		const int32_t side = range * 2 + 1;
		const int32_t tiles = side * side;
		for (int32_t n = 1; n < tiles; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t nx = map::wrap_x(map, x + civ3::deref(dx));
			const int32_t ny = map::wrap_y(map, y + civ3::deref(dy));
			if (!civ3::map::in_bounds(map, nx, ny)) continue;
			if (static_cast<int16_t>(civ3::map::tile_at(map, nx, ny).get_landmass()) != sea ||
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
			         : static_cast<int32_t>(static_cast<uint32_t>(civ3::the_map().landmasses().last()) -
			                                static_cast<uint32_t>(civ3::the_map().landmasses().free_count()) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			if (!(static_cast<uint32_t>(civ3::player(u.owner()).unknown_1600()[k]) & 2)) continue;
			const City home{cities.object(civ3::player(u.owner()).unknown_1608()[k]).as<City>()};
			if (!home || !ai_holds_near_city(u, home)) continue;
			const int32_t far_y = map::distance_y(map, u.y(), home.y());
			const int32_t far_x = map::distance_x(map, u.x(), home.x());
			if ((far_x + far_y) / 2 <= range) return fortify();
			near(home.x(), home.y());
		}
		if (civ3::map::in_bounds(map, tx, ty)) {
			if (const int32_t d = head(); d != 0) return go(d);
		}
	}
	if (bombers()) {
		const IdList cities = the_city_list();
		best = 9999;
		City target{0};
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city = find_city(cities, id);
			if (!city || (!civ3::player(u.owner()).at_war()[city.owner()] && !(owner.contact()[city.owner()] & 0x20)) ||
			    !static_cast<uint8_t>(civ3::cities::on_sea(city, sea)))
				continue;
			const int32_t ax = map::distance_x(map, u.x(), city.x());
			const int32_t far_x = ax < 0 ? 0 - ax : ax;
			const int32_t ay = map::distance_y(map, u.y(), city.y());
			const int32_t far_y = ay < 0 ? 0 - ay : ay;
			const int32_t larger = far_x > far_y ? far_x : far_y, smaller = far_x < far_y ? far_x : far_y;
			const int32_t d = larger - ((far_y + far_x) / 2 - smaller + 1) / 2;
			civ3::deref(length) = d;
			if (d < best) best = d, target = city;
		}
		if (target) {
			const int32_t far_x = map::distance_x(map, u.x(), target.x());
			const int32_t far_y = map::distance_y(map, u.y(), target.y());
			if ((far_y + far_x) / 2 <= range) return fortify();
			best = 9999, tx = -1, ty = -1;
			near(target.x(), target.y());
			if (civ3::map::in_bounds(map, tx, ty)) {
				if (const int32_t d = head(); d != 0) return go(d);
			}
		}
	}
	if (civ3::player(u.owner()).units_by_strategy()[8] == 0 && owner.units_in_production()[8] == 0 &&
	    civ3::units::attack_strength(u) > 0 &&
	    civ3::units::defence_strength(u) > 0 &&
	    static_cast<uint32_t>(civ3::units::carried_count(u)) == 0) {
		civ3::units::ai_naval_power(u);
		return;
	}
	wait();
}

// Use the shortest range among the loaded missiles when positioning for a launch.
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
		if (const Unit m = find_unit(units, id); m && m.container() == u.id() && civ3::scenario::unit_type(m.type()).bombard_range() <= range)
			range = civ3::scenario::unit_type(m.type()).bombard_range();
		const int32_t slot = civ3::deref(next_slot);
		if (list.slots().get() && slot >= 0 && slot <= list.last()) {
			civ3::deref(next_slot) = list.slots()[slot].next();
			id = list.slots()[slot].unit();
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
			const int32_t x = map::wrap_x(map, civ3::deref(dx) + u.x());
			const int32_t y = map::wrap_y(map, u.y() + civ3::deref(dy));
			if (!civ3::map::in_bounds(map, x, y) ||
			    static_cast<int16_t>(civ3::map::tile_at(map, x, y).get_landmass()) != sea)
				continue;
			const int32_t holder = map::holder_at(x, y, u.owner(), true);
			if (holder != -1 && holder != u.owner()) continue;
			const int32_t draw = random::draw(the_game().random(), 0x100) & 0xFFFF;
			if (draw > best) best = draw, tx = x, ty = y;
		}
		if (!civ3::map::in_bounds(map, tx, ty)) return wait();
		if (!the_game().ai_patrol() || !((static_cast<uint32_t>(u.id()) ^ ~static_cast<uint32_t>(the_game().turn())) & 1)) return stay();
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
			         : static_cast<int32_t>(static_cast<uint32_t>(civ3::the_map().landmasses().last()) -
			                                static_cast<uint32_t>(civ3::the_map().landmasses().free_count()) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			for (int32_t id = 0; id <= cities.last(); ++id) {
				const City city = find_city(cities, id);
				if (!city || city.owner() != u.owner()) continue;
				if (static_cast<int16_t>(civ3::map::tile_at(map, city.x(), city.y()).get_landmass()) != k ||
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
				if ((far_x + far_y) / 2 <= range) {
					most = value, best = 0, tx = u.x(), ty = u.y();
					continue;
				}
				const int32_t side = range * 2 + 1;
				const int32_t tiles = side * side;
				for (int32_t n = 1; n < tiles; ++n) {
					map::neighbor_offset(n, dx, dy);
					const int32_t x = map::wrap_x(map, city.x() + civ3::deref(dx));
					const int32_t y = map::wrap_y(map, city.y() + civ3::deref(dy));
					if (!civ3::map::in_bounds(map, x, y) ||
					    static_cast<int16_t>(civ3::map::tile_at(map, x, y).get_landmass()) != sea ||
					    map::count_units_at(x, y, 2, 0x11, -1, -1) != 0)
						continue;
					if (trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), 1u, length) > 0 &&
					    civ3::deref(length) < best)
						best = civ3::deref(length), most = value, tx = x, ty = y;
				}
			}
			if (!civ3::map::in_bounds(map, tx, ty)) continue;
			if (u.x() == tx && u.y() == ty) {
				wake_passengers(u);
				return stay();
			}
			if (const int32_t d = head(tx, ty); d != 0) return go(d);
			break;
		}
	}
	if (civ3::player(u.owner()).units_by_strategy()[8] == 0 && civ3::player(u.owner()).units_in_production()[8] == 0 &&
	    civ3::units::attack_strength(u) > 0 &&
	    civ3::units::defence_strength(u) > 0 && carried() == 0) {
		civ3::units::ai_naval_power(u);
		return;
	}
	wander();
}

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
	const auto tile_at = [&](int32_t x, int32_t y) { return civ3::map::tile_at(map, x, y); };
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
		nx = map::wrap_x(map, x + civ3::deref(dx)) & 0xFFFF;
		ny = map::wrap_y(map, civ3::deref(dy) + y) & 0xFFFF;
		return nx < map.width() && ny < map.height();
	};
	const auto tiles_in = [&](int32_t range) {
		const int32_t side = range * 2 + 1;
		return side * side;
	};
	const auto bombard_range = [&] { return civ3::scenario::unit_type(u.type()).bombard_range().get(); };
	const auto bombards = [&] { return civ3::scenario::unit_type(u.type()).bombard_strength() > 0 && !ability(3); };
	const auto home_of = [&](int32_t k) {
		return City{cities.object(civ3::player(u.owner()).unknown_1608()[k]).as<City>()};
	};
	const auto held_near = [&](City city) { return ai_holds_near_city(u, city); };
	// Whether a city at the tile is its owner's city of its landmass and the
	// owner holds a tile near it.
	const auto besieged_home = [&](int32_t x, int32_t y) {
		const City city = map::city_at(x, y);
		if (!city) return false;
		const int32_t id = city.id();
		return id == civ3::player(u.owner()).unknown_1608()[land_of(city.x(), city.y())] &&
		       held_near(city);
	};
	const auto only = [&](int32_t filter) {
		return units::count_at(u, static_cast<uint32_t>(filter), -1, 1, -1);
	};
	const auto here = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto path = [&](int32_t x, int32_t y, uint32_t flags, gaddr<int32_t> len) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), flags, len);
	};
	const auto landmasses = [&] {
		const uint16_t n = civ3::the_map().stored_continent_count();
		return n ? int32_t{n}
		         : static_cast<int32_t>(static_cast<uint32_t>(civ3::the_map().landmasses().last()) -
		                                static_cast<uint32_t>(civ3::the_map().landmasses().free_count()) + 1);
	};
	// The map's tiles by index, as the code finds a tile's coordinates.
	const auto each_tile = [&](auto&& visit) {
		for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t y = civ3::checked_div(i & 0xFFFF, half, fn);
			const int32_t x = (y & 1) + (i & 0xFFFF) % half * 2;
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
				if (held) value = value + 0x100;
				const biq::Civilization civ =
				    civ3::the_scenario().civilizations()[civ3::player(u.owner()).race()];
				const auto aggression = static_cast<int32_t>(civ.effective_aggression());
				if (value < aggression * 8 + 0x100) continue;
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
			if (civ3::map::in_bounds(map, tx, ty))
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
			if (civ3::map::in_bounds(map, tx, ty)) {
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
			if (!civ3::map::in_bounds(map, tx, ty)) return 0;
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
				if (!(static_cast<uint32_t>(civ3::player(u.owner()).unknown_1600()[k]) & 2)) continue;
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
					if (occupier != -1 && !civ3::player(home.owner()).at_war()[occupier]) blocked = true;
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
				if (!(static_cast<uint32_t>(civ3::player(u.owner()).unknown_1600()[k]) & 2)) continue;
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
		const uint32_t sea_flags = static_cast<uint32_t>(civ3::player(u.owner()).unknown_1604()[sea]);
		const Player owner = civ3::player(u.owner());
		const bool unguarded_sea =
		    sea_flags == 0 ||
		    (!(sea_flags & 2) && (!ability(0xb) || players::knows_tech_with_flags(owner, 0x2000u) ||
		                          players::count_wonders_with_flag(owner, 1u, City{0}) != 0)) ||
		    (!(static_cast<uint32_t>(civ3::player(u.owner()).unknown_1604()[sea]) & 4) &&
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
				value = value + 4;
			} else {
				if (holder == 0) value /= 2;
				value = unguarded(u, mx, my, value);
			}
			if (value <= 0 || value < most || path(mx, my, 0x81u, length) <= 0) return true;
			const int32_t len = civ3::deref(length);
			if (holder == 0 && len > 0) {
				const int32_t spare = max_move_points(u) - u.moves_used();
				const int32_t left = spare < 0 ? 0 : spare > 9999 ? 9999 : spare;
				const int32_t spent = max_move_points(u) - left;
				if (civ3::checked_div(len - 1 + spent, max_move_points(u), fn) + 1 > 4) return true;
			}
			if (len < best) best = len, most = value, tx = mx, ty = my;
			return true;
		});
		if (!civ3::map::in_bounds(map, tx, ty)) return -1;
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
	if (civ3::map::in_bounds(map, tx, ty)) {
		if (!the_game().ai_patrol() || !((static_cast<uint32_t>(u.id()) ^ ~static_cast<uint32_t>(the_game().turn())) & 1)) return fortify();
		if (const int32_t d = path(tx, ty, 0x81u, gaddr<int32_t>(nullptr)); d > 0) {
			civ3::units::set_escortee(u, -1);
			u.step(d, true);
			return;
		}
	}
	wait();
}

// 0x0045a170 weights candidate ports using the last tile scanned this turn.
// Without a scan, the original reads unset coordinates. Use no tile in that case.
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
	const Player owner = civ3::player(u.owner());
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
		return civ3::map::tile_at(map, x, y).get_landmass();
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
		return units::count_at(u, static_cast<uint32_t>(filter), a, b, d);
	};
	const auto turns = [&](int32_t len) { return path_turns(u, len, fn); };
	// The walk of a tile's units by tile_units_get, `next` in the frame.
	const auto walk = [&](int32_t first, gaddr<int32_t> next, auto&& visit) {
		for (int32_t id = first; id != -1;) {
			if (const Unit k = find_unit(units, id); k && !visit(k)) return;
			const int32_t slot = F(next);
			if (list.slots().get() && slot >= 0 && slot <= list.last()) {
				civ3::deref(next) = list.slots()[slot].next();
				id = list.slots()[slot].unit();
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
			const int32_t y = civ3::checked_div(i & 0xFFFF, half, fn);
			const int32_t x = (y & 1) + (i & 0xFFFF) % half * 2;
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
		nx = map::wrap_x(map, F(ndx) + x);
		ny = map::wrap_y(map, F(ndy) + y);
	};

	if (can_heal_at(u, u.x(), u.y()) && u.damage() > 0) {
		clear_target();
		return fortify();
	}
	if (ai_wait_for_ready_escorts(u)) return;
	civ3::local_view<int32_t>(direction_storage) = static_cast<int8_t>(pop_next_move(u));
	int32_t direction = civ3::local_view<int32_t>(direction_storage);
	const auto alive_after = [&] {
		const int32_t left = civ3::clamp_int(max_hit_points(u) - u.damage(), 0, 9999);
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
				} else if (const City capital{cities.object(civ3::player(u.owner()).capital()).as<City>()}; capital) {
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
							if ((the_game().flags() & 0x20000) && civ3::player(u.owner()).race() != 0) {
								const biq::GameSetup setup = civ3::the_scenario().game_setup();
								const int32_t theirs = biq::game_setup::civ_alliance(setup, civ3::player(holder).race());
								allowed = biq::game_setup::civ_alliance(setup, civ3::player(u.owner()).race()) == theirs;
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
			} else if (civ3::units::capacity(u) - civ3::units::carried_count(u) >= 0 &&
			           civ3::units::capacity(u) - civ3::units::carried_count(u) > 0) {
				int32_t nearest = 7, tx = -1, ty = -1;
				const City capital{cities.object(civ3::player(u.owner()).capital()).as<City>()};
				const int16_t land = land_of(capital.x(), capital.y());
				if (count_with(0x15, u.owner(), -1, -1) > 0 && land_of(u.x(), u.y()) != land) {
					clear_target();
					fortify();
					return -2;
				}
				const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), walk_next = civ3::local_view<int32_t>(walk_next_storage).ptr();
				for (int32_t n = 0; n < 0xa9; ++n) {
					map::neighbor_offset(n, dx, dy);
					const int32_t x = map::wrap_x(map, F(dx) + u.x());
					const int32_t y = map::wrap_y(map, F(dy) + u.y());
					if (land_of(x, y) != land && map::in_bounds(map, x, y))
						walk(first_unit(civ3::map::tile_at(map, x, y), walk_next), walk_next, [&](Unit k) {
							if (civ3::scenario::unit_type(k.type()).unit_class() != 0 || k.owner() != u.owner() || k.captive_race() == -1 || k.container() != -1 ||
							    !map::city_at(k.x(), k.y()) || path(k.x(), k.y(), 1u, length) == 0)
								return true;
							const int32_t d = map::distance(map, u.x(), u.y(), k.x(), k.y());
							civ3::deref(length) = d;
							if (d < nearest) nearest = d, tx = k.x(), ty = k.y();
							return true;
						});
					if (nearest <= 0) break;
				}
				if (civ3::map::in_bounds(map, tx, ty))
					if (const int32_t d = path(tx, ty, 0x101u, gaddr<int32_t>(nullptr)); d != 0) return d;
			}
		}
		if (count_with(0xb, 0xd, u.id(), -1) > 0) {
			const int32_t defenders = count_with(0xb, 1, u.id(), -1);
			if (defenders + count_with(0xb, 0, u.id(), -1) > 0) {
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
					if (civ3::map::in_bounds(map, tx, ty) && civ3::map::in_bounds(map, site_x, site_y)) break;
				}
				if (civ3::map::in_bounds(map, tx, ty) && civ3::map::in_bounds(map, site_x, site_y)) {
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
		if (tile::has_city(civ3::map::tile_at(map, u.x(), u.y()))) {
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
			         : static_cast<int32_t>(static_cast<uint32_t>(civ3::the_map().landmasses().last()) -
			                                static_cast<uint32_t>(civ3::the_map().landmasses().free_count()) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			const City goal{cities.object(owner.unknown_160c()[k]).as<City>()};
			if (!goal) continue;
			int32_t nearest = 9999, way = 0, cx = -1, cy = -1;
			if (tile_count())
				each_tile([&](int32_t x, int32_t y) {
					if (land_of(x, y) != k || !coast(x, y)) return;
					const int32_t holder = map::holder_at(x, y, -1, true);
					if (holder != -1 && holder != u.owner() &&
					    (!attackers || (!owner.at_war()[holder] && !(owner.contact()[holder] & 0x20))))
						return;
					const int32_t d = map::distance(map, x, y, goal.x(), goal.y());
					civ3::deref(length) = d;
					if (d >= nearest || !can_disembark_anything(u, x, y)) return;
					nearest = d, way = F(dir), cx = x, cy = y;
				});
			if (!civ3::map::in_bounds(map, cx, cy)) continue;
			int32_t nx, ny;
			offshore(way, cx, cy, nx, ny);
			if (here(nx, ny)) {
				fewest = 0, site_x = cx, site_y = cy, tx = nx, ty = ny;
				continue;
			}
			if (path(nx, ny, 1u, length) <= 0) continue;
			const Continent continent = civ3::the_map().continents()[k];
			if (continent.tile_count() < 0x15) civ3::deref(length) = F(length) * 2;
			if (F(length) < fewest) fewest = F(length), site_x = cx, site_y = cy, tx = nx, ty = ny;
		}
		if (!civ3::map::in_bounds(map, tx, ty) || !civ3::map::in_bounds(map, site_x, site_y)) return 0;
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
		const int32_t left = max_hit_points(u) - u.damage();
		if (left < 0 || (left <= 9999 && left == 0)) return;
		const int32_t tx = u.target_x(), ty = u.target_y();
		if (!civ3::map::in_bounds(map, tx, ty)) return;
		if ((map::distance_x(map, u.x(), tx) + map::distance_y(map, u.y(), ty)) / 2 != 1) return;
		clear_target();
		disembark_passengers(u, tx, ty);
	};
	if (direction != 0) return go(direction);
	// With nothing else to do.
	if (tile::has_city(civ3::map::tile_at(map, u.x(), u.y()))) {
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
		         : static_cast<int32_t>(static_cast<uint32_t>(civ3::the_map().landmasses().last()) -
		                                static_cast<uint32_t>(civ3::the_map().landmasses().free_count()) + 1);
	};
	// The search of a port, with the count of transports and the captive by
	// `first`: the city, or none.
	const auto port = [&](bool first) {
		const City capital{cities.object(civ3::player(u.owner()).capital()).as<City>()};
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
				const int32_t count = civ3::player(u.owner()).cities_on_landmass()[k];
				civ3::deref(length) = F(length) + 100 / (count < 1 ? 1 : count);
				// The game's: the tile asked after is the last search's, not the
				// city's.
				if (first && captives && scanned && map::in_bounds(map, last_x, last_y)) {
					const gaddr<int32_t> next = civ3::local_view<int32_t>(next_value).ptr();
					walk(first_unit(civ3::map::tile_at(map, last_x, last_y), next), next, [&](Unit k2) {
						if (k2.captive_race() == -1) return true;
						civ3::deref(length) = F(length) / 4;
						return false;
					});
				}
				if (capital) {
					const auto connected = [&](City place) {
						return civ3::map::tile_at(map, place.x(), place.y()).connected_city()[u.owner()];
					};
					if (connected(city) != connected(capital)) civ3::deref(length) = F(length) * 2;
					if (land_of(capital.x(), capital.y()) != k) civ3::deref(length) = F(length) * 2;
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
	if (civ3::player(u.owner()).units_by_strategy()[8] == 0 && owner.units_in_production()[8] == 0 &&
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

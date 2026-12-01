#include "civ3/game/ai.h"

#include "ai_movement.h"
#include "civ3/game/clamp.h"
#include "civ3/globals.h"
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
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

#include <climits>
#include <array>
#include <utility>

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
namespace biq = civ3::biq;

using namespace civ3::units::ai_movement;

// The turns a path of `length` takes the unit, as the AI's searches count
// them: none for none, else by its moves left this turn.
int32_t path_turns(civ3::GameState& rules_state, Unit* u, int32_t length, const char* fn) {
	if (length < 1) return 0;
	const int32_t used = u->moves_used;
	const int32_t left = civ3::clamp_int(u->max_move_points(rules_state) - used, 0, 9999);
	const int32_t spent = u->max_move_points(rules_state) - left;
	return civ3::checked_div(spent - 1 + length, u->max_move_points(rules_state), fn) + 1;
}

// Whether (x, y) is a flags' place the unit's owner guards: a unit of
// filter 0x12 in a regicide game (0x1800), a victory location (0x2000),
// filter 0x13 in a flag game.
bool flag_place(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	if ((rules_state.game.flags & 0x1800) && civ3::map::count_units_at(rules_state, x, y, 0x12u, u->owner, -1, -1) > 0)
		return true;
	if ((rules_state.game.flags & 0x2000) &&
	    static_cast<uint8_t>(map->tile_at(rules_state, x, y)->has_victory_location()))
		return true;
	return (rules_state.game.flags & 0x24000) && civ3::map::count_units_at(rules_state, x, y, 0x13u, u->owner, -1, -1) > 0;
}

// An unguarded tile's worth for an attack: a quarter, a half where a
// military unit holds it, as it is where a unit of combat stands.
int32_t unguarded(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y, int32_t value) {
	if (civ3::map::combat_occupier_at(rules_state, x, y, u->owner, true) != -1) return value;
	return civ3::map::military_owner_at(rules_state, x, y, u->owner, true) == -1 ? value / 4
	                                                                                                                             : value / 2;
}

} // namespace

// The shortest bomber range determines how close the carrier must get.
void civ3::Unit::ai_carrier(civ3::GameState& rules_state) {
	Unit* u = this;
	Map* map = &rules_state.scenario.map;
	const int32_t sea = static_cast<int32_t>(u->adjacent_sea(rules_state));
	Player* owner = civ3::player(rules_state, u->owner);
	int32_t range = 0x16a;
	for (int32_t t = 0; t < rules_state.scenario.unit_type_count; ++t)
		if (strategy(rules_state, t, 6) && owner->unit_type_counts[t] > 0 && civ3::scenario::unit_type(rules_state, t)->operational_range <= range)
			range = civ3::scenario::unit_type(rules_state, t)->operational_range;
	const auto fortify = [&] {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 1);
	};
	// Its wait (state 0x1d): whether its orders or state carried it on.
	const auto wait = [&] {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 0x1d);
		if (static_cast<uint8_t>(u->carry_out_orders(rules_state)) || u->state != 0) return;
		fortify();
	};
	const auto go = [&](int32_t direction) {
		if (direction <= 0) return wait();
		u->set_escortee(rules_state, -1);
		u->step(rules_state, direction, false);
	};
	if (u->ai_wait_for_ready_escorts(rules_state)) return;
	const int32_t next = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (next > 0) {
		u->step(rules_state, next, false);
		return;
	}
	if (next < 0) return wait();
	if (u->damage > 0) {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 0x1b);
		if (static_cast<uint8_t>(u->carry_out_orders(rules_state)) || u->state != 0) return;
	}
	if (u->ai_wait_for_escorts(rules_state)) return;
	civ3::TradeNet* net = &rules_state.trade_net;
	int32_t length_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage, *length = &length_storage;
	const auto bombers = [&] { return civ3::player(rules_state, u->owner)->units_by_strategy[6] > 0; };
	int32_t best = 9999, tx = -1, ty = -1;
	// The nearest empty tile of its sea within the range of (x, y) by the
	// path's length.
	const auto near = [&](int32_t x, int32_t y) {
		const int32_t side = range * 2 + 1;
		const int32_t tiles = side * side;
		for (int32_t n = 1; n < tiles; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t nx = map->wrap_x(x + (*dx));
			const int32_t ny = map->wrap_y(y + (*dy));
			if (!map->in_bounds(nx, ny)) continue;
			if (static_cast<int16_t>(map->tile_at(rules_state, nx, ny)->get_landmass()) != sea ||
			    map::count_units_at(rules_state, nx, ny, 2, 0xb, -1, -1) != 0)
				continue;
			if (net->set_unit_path(rules_state, u->x, u->y, nx, ny, u, u->owner, 1u, length) > 0 &&
			    (*length) < best)
				best = (*length), tx = nx, ty = ny;
		}
	};
	const auto head = [&] {
		return net->set_unit_path(rules_state, u->x, u->y, tx, ty, u, u->owner, 0x101u, static_cast<int32_t*>(nullptr));
	};
	if (bombers()) {
		IdList* cities = &rules_state.city_list;
		const auto landmasses = [&] {
			const uint16_t n = rules_state.scenario.map.stored_continent_count;
			return n ? int32_t{n}
			         : static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.map.landmasses.last) -
			                                static_cast<uint32_t>(rules_state.scenario.map.landmasses.free_count) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			if (!(static_cast<uint32_t>(civ3::player(rules_state, u->owner)->unknown_1600[k]) & 2)) continue;
			City* home{static_cast<City*>(cities->object(civ3::player(rules_state, u->owner)->unknown_1608[k]))};
			if (!home || !u->ai_holds_near_city(rules_state, home)) continue;
			const int32_t far_y = map->distance_y(u->y, home->y);
			const int32_t far_x = map->distance_x(u->x, home->x);
			if ((far_x + far_y) / 2 <= range) return fortify();
			near(home->x, home->y);
		}
		if (map->in_bounds(tx, ty)) {
			if (const int32_t d = head(); d != 0) return go(d);
		}
	}
	if (bombers()) {
		IdList* cities = &rules_state.city_list;
		best = 9999;
		City* target = nullptr;
		for (int32_t id = 0; id <= cities->last; ++id) {
			City* city = find_city(cities, id);
			if (!city || (!civ3::player(rules_state, u->owner)->at_war[city->owner] && !(owner->contact[city->owner] & 0x20)) ||
			    !static_cast<uint8_t>(city->on_sea(rules_state, sea)))
				continue;
			const int32_t ax = map->distance_x(u->x, city->x);
			const int32_t far_x = ax < 0 ? 0 - ax : ax;
			const int32_t ay = map->distance_y(u->y, city->y);
			const int32_t far_y = ay < 0 ? 0 - ay : ay;
			const int32_t larger = far_x > far_y ? far_x : far_y, smaller = far_x < far_y ? far_x : far_y;
			const int32_t d = larger - ((far_y + far_x) / 2 - smaller + 1) / 2;
			(*length) = d;
			if (d < best) best = d, target = city;
		}
		if (target) {
			const int32_t far_x = map->distance_x(u->x, target->x);
			const int32_t far_y = map->distance_y(u->y, target->y);
			if ((far_y + far_x) / 2 <= range) return fortify();
			best = 9999, tx = -1, ty = -1;
			near(target->x, target->y);
			if (map->in_bounds(tx, ty)) {
				if (const int32_t d = head(); d != 0) return go(d);
			}
		}
	}
	if (civ3::player(rules_state, u->owner)->units_by_strategy[8] == 0 && owner->units_in_production[8] == 0 &&
	    u->attack_strength(rules_state) > 0 &&
	    u->defence_strength(rules_state) > 0 &&
	    static_cast<uint32_t>(u->carried_count(rules_state)) == 0) {
		u->ai_naval_power(rules_state);
		return;
	}
	wait();
}

// Use the shortest range among the loaded missiles when positioning for a launch.
void civ3::Unit::ai_naval_missile(civ3::GameState& rules_state) {
	Unit* u = this;
	Map* map = &rules_state.scenario.map;
	const int32_t sea = static_cast<int32_t>(u->adjacent_sea(rules_state));
	IdList* units = &rules_state.unit_list;
	TileUnits* list = &rules_state.tile_units;
	int32_t length_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t next_slot_storage{};
	int32_t* const next_slot = &next_slot_storage, *dx = &dx_storage, *dy = &dy_storage, *length = &length_storage;
	int32_t range = 0x16a;
	for (auto id = civ3::map::first_unit_at(rules_state, u->x, u->y, next_slot);
	     id != -1;) {
		if (Unit* m = find_unit(units, id); m && m->container == u->id && civ3::scenario::unit_type(rules_state, m->type)->bombard_range <= range)
			range = civ3::scenario::unit_type(rules_state, m->type)->bombard_range;
		const int32_t slot = (*next_slot);
		if (list->slots && slot >= 0 && slot <= list->last) {
			(*next_slot) = list->slots[slot].next;
			id = list->slots[slot].unit;
		} else {
			(*next_slot) = -1;
			id = list->no_unit;
		}
	}
	const auto carried = [&] { return u->carried_count(rules_state); };
	const auto stay = [&] {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 1);
	};
	const auto wait = [&] {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 0x1d);
		if (static_cast<uint8_t>(u->carry_out_orders(rules_state)) || u->state != 0) return;
		stay();
	};
	const auto wander = [&] {
		if (carried() <= 0) return wait();
		int32_t best = 0, tx = -1, ty = -1;
		for (int32_t n = 1; n < 9; ++n) {
			map::neighbor_offset(n, dx, dy);
			const int32_t x = map->wrap_x((*dx) + u->x);
			const int32_t y = map->wrap_y(u->y + (*dy));
			if (!map->in_bounds(x, y) ||
			    static_cast<int16_t>(map->tile_at(rules_state, x, y)->get_landmass()) != sea)
				continue;
			const int32_t holder = map::holder_at(rules_state, x, y, u->owner, true);
			if (holder != -1 && holder != u->owner) continue;
			const int32_t draw = rules_state.game.random.draw(0x100) & 0xFFFF;
			if (draw > best) best = draw, tx = x, ty = y;
		}
		if (!map->in_bounds(tx, ty)) return wait();
		if (!rules_state.game.ai_patrol || !((static_cast<uint32_t>(u->id) ^ ~static_cast<uint32_t>(rules_state.game.turn)) & 1)) return stay();
		const int32_t d = rules_state.trade_net.set_unit_path(rules_state, u->x, u->y, tx, ty, u, u->owner, 0x81u, static_cast<int32_t*>(nullptr));
		if (d <= 0) return wait();
		u->set_escortee(rules_state, -1);
		u->step(rules_state, d, true);
	};
	// The end of a go-to that leads somewhere or nowhere.
	const auto go = [&](int32_t d) {
		if (d <= 0) return wander();
		u->set_escortee(rules_state, -1);
		u->step(rules_state, d, false);
	};
	if (u->ai_wait_for_ready_escorts(rules_state)) return;
	const int32_t next = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (next > 0) {
		u->step(rules_state, next, false);
		return;
	}
	if (next < 0) return wander();
	if (u->damage > 0) {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 0x1b);
		if (static_cast<uint8_t>(u->carry_out_orders(rules_state)) || u->state != 0) return;
	}
	if (u->ai_wait_for_escorts(rules_state)) return;
	civ3::TradeNet* net = &rules_state.trade_net;
	IdList* cities = &rules_state.city_list;
	const auto head = [&](int32_t x, int32_t y) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, 0x101u, static_cast<int32_t*>(nullptr));
	};
	if (carried() == 0) {
		City* here = map::city_at(rules_state, u->x, u->y);
		int32_t best = 9999;
		City* found = nullptr;
		const auto landmasses = [&] {
			const uint16_t n = rules_state.scenario.map.stored_continent_count;
			return n ? int32_t{n}
			         : static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.map.landmasses.last) -
			                                static_cast<uint32_t>(rules_state.scenario.map.landmasses.free_count) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			for (int32_t id = 0; id <= cities->last; ++id) {
				City* city = find_city(cities, id);
				if (!city || city->owner != u->owner) continue;
				if (static_cast<int16_t>(map->tile_at(rules_state, city->x, city->y)->get_landmass()) != k ||
				    !static_cast<uint8_t>(city->on_sea(rules_state, sea)) ||
				    map::count_units_at(rules_state, city->x, city->y, 2, 0xf, -1, -1) <= 0 ||
				    map::count_units_at(rules_state, city->x, city->y, 2, 0x11, -1, -1) != (city == here ? 1 : 0))
					continue;
				if (city == here) {
					found = here;
					break;
				}
				if (net->set_unit_path(rules_state, u->x, u->y, city->x, city->y, u, u->owner, 1u, length) > 0 &&
				    (*length) < best)
					best = (*length), found = city;
			}
		}
		if (found) {
			if (found == here) return stay();
			if (const int32_t d = head(found->x, found->y); d != 0) return go(d);
		}
	}
	if (carried() > 0) {
		for (int32_t pass = 0; pass < 2; ++pass) {
			int32_t most = 0, best = 9999, tx = -1, ty = -1;
			for (int32_t id = 0; id <= cities->last; ++id) {
				City* city = find_city(cities, id);
				if (!city) continue;
				const int32_t value = u->ai_nuke_value(rules_state, city, pass == 0 ? 1u : 0u);
				if (value <= most) continue;
				const int32_t far_y = map->distance_y(u->y, city->y);
				const int32_t far_x = map->distance_x(u->x, city->x);
				if ((far_x + far_y) / 2 <= range) {
					most = value, best = 0, tx = u->x, ty = u->y;
					continue;
				}
				const int32_t side = range * 2 + 1;
				const int32_t tiles = side * side;
				for (int32_t n = 1; n < tiles; ++n) {
					map::neighbor_offset(n, dx, dy);
					const int32_t x = map->wrap_x(city->x + (*dx));
					const int32_t y = map->wrap_y(city->y + (*dy));
					if (!map->in_bounds(x, y) ||
					    static_cast<int16_t>(map->tile_at(rules_state, x, y)->get_landmass()) != sea ||
					    map::count_units_at(rules_state, x, y, 2, 0x11, -1, -1) != 0)
						continue;
					if (net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, 1u, length) > 0 &&
					    (*length) < best)
						best = (*length), most = value, tx = x, ty = y;
				}
			}
			if (!map->in_bounds(tx, ty)) continue;
			if (u->x == tx && u->y == ty) {
				u->wake_passengers(rules_state);
				return stay();
			}
			if (const int32_t d = head(tx, ty); d != 0) return go(d);
			break;
		}
	}
	if (civ3::player(rules_state, u->owner)->units_by_strategy[8] == 0 && civ3::player(rules_state, u->owner)->units_in_production[8] == 0 &&
	    u->attack_strength(rules_state) > 0 &&
	    u->defence_strength(rules_state) > 0 && carried() == 0) {
		u->ai_naval_power(rules_state);
		return;
	}
	wander();
}

void civ3::Unit::ai_naval_power(civ3::GameState& rules_state) {
	Unit* u = this;
	constexpr const char* fn = "unit_ai_naval_power";
	Map* map = &rules_state.scenario.map;
	const int32_t sea = static_cast<int32_t>(u->adjacent_sea(rules_state));
	civ3::TradeNet* net = &rules_state.trade_net;
	IdList* cities = &rules_state.city_list;
	int32_t attack_length_storage{};
	int32_t length_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage, *length = &length_storage, *attack_length = &attack_length_storage;
	const auto tile_at = [&](int32_t x, int32_t y) { return map->tile_at(rules_state, x, y); };
	const auto land_of = [&](int32_t x, int32_t y) { return static_cast<int16_t>(tile_at(x, y)->get_landmass()); };
	const auto ability = [&](int32_t a) { return u->has_ability(rules_state, a); };
	const auto enemy0 = [&](int32_t p) { return static_cast<uint8_t>(u->is_enemy_of_player(rules_state, p, false)) != 0; };
	const auto fortify = [&] {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 1);
	};
	// A state that its orders or go-to may carry on from: whether they did.
	const auto settle = [&](int32_t state) {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, state);
		return static_cast<uint8_t>(u->carry_out_orders(rules_state)) || u->state != 0;
	};
	const auto wait = [&] {
		if (!settle(0x1d)) fortify();
	};
	// The neighbour n of (x, y) by neighbor_offset, wrapped and cut to 16
	// bits as the code keeps it, if it is on the map.
	const auto around = [&](int32_t n, int32_t x, int32_t y, int32_t& nx, int32_t& ny) {
		map::neighbor_offset(n, dx, dy);
		nx = map->wrap_x(x + (*dx)) & 0xFFFF;
		ny = map->wrap_y((*dy) + y) & 0xFFFF;
		return nx < map->width && ny < map->height;
	};
	const auto tiles_in = [&](int32_t range) {
		const int32_t side = range * 2 + 1;
		return side * side;
	};
	const auto bombard_range = [&] { return civ3::scenario::unit_type(rules_state, u->type)->bombard_range; };
	const auto bombards = [&] { return civ3::scenario::unit_type(rules_state, u->type)->bombard_strength > 0 && !ability(3); };
	const auto home_of = [&](int32_t k) {
		return static_cast<City*>(cities->object(civ3::player(rules_state, u->owner)->unknown_1608[k]));
	};
	const auto held_near = [&](City* city) { return u->ai_holds_near_city(rules_state, city); };
	// Whether a city at the tile is its owner's city of its landmass and the
	// owner holds a tile near it.
	const auto besieged_home = [&](int32_t x, int32_t y) {
		City* city = map::city_at(rules_state, x, y);
		if (!city) return false;
		const int32_t id = city->id;
		return id == civ3::player(rules_state, u->owner)->unknown_1608[land_of(city->x, city->y)] &&
		       held_near(city);
	};
	const auto only = [&](int32_t filter) {
		return units::count_at(rules_state, u, static_cast<uint32_t>(filter), -1, 1, -1);
	};
	const auto here = [&](int32_t x, int32_t y) { return u->x == x && u->y == y; };
	const auto path = [&](int32_t x, int32_t y, uint32_t flags, int32_t* len) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, flags, len);
	};
	const auto landmasses = [&] {
		const uint16_t n = rules_state.scenario.map.stored_continent_count;
		return n ? int32_t{n}
		         : static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.map.landmasses.last) -
		                                static_cast<uint32_t>(rules_state.scenario.map.landmasses.free_count) + 1);
	};
	// The map's tiles by index, as the code finds a tile's coordinates.
	const auto each_tile = [&](auto&& visit) {
		for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
			const int32_t half = map->width >> 1;
			const int32_t y = civ3::checked_div(i & 0xFFFF, half, fn);
			const int32_t x = (y & 1) + (i & 0xFFFF) % half * 2;
			if (!visit(x, y)) return;
		}
	};
	const auto own_territory = [&](int32_t x, int32_t y) {
		const int32_t t = static_cast<uint8_t>(tile_at(x, y)->get_territory());
		return t == 0 || t == u->owner || enemy0(t);
	};

	if ((u->status & 4) && !ability(2)) {
		if (static_cast<uint8_t>(tile_at(u->x, u->y)->is_chokepoint())) return fortify();
		int32_t x, y;
		if (!ability(7))
			for (int32_t n = 1; n < 9; ++n)
				if (around(n, u->x, u->y, x, y) && besieged_home(x, y)) return fortify();
		if (bombards())
			for (int32_t n = 1; n < tiles_in(bombard_range()); ++n)
				if (around(n, u->x, u->y, x, y) && besieged_home(x, y)) return fortify();
		return wait();
	}
	if (u->can_heal_at(rules_state, u->x, u->y) && u->damage > 0) return fortify();
	// The end of a go-to: a step where it leads somewhere, a wander where it
	// leads nowhere.
	int32_t direction = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (direction > 0) {
		u->step(rules_state, direction, false);
		return;
	}
	const auto decide = [&]() -> int32_t {
		// The escortees it seeks: loaded, away from a city and slower, then
		// with fewer of these.
		constexpr std::array<std::array<uint32_t, 3>, 4> escortees{{{1, 1, 1}, {0, 1, 1}, {0, 0, 1}, {0, 0, 0}}};
		for (const auto& [loaded, away, slower] : escortees)
			for (int32_t s : {10, 11})
				if (u->seek_escortee(rules_state, s, slower, away, loaded)) return -2;
		// The attack.
		{
			int32_t best = 0, fewest = 9999, tx = -1, ty = -1;
			for (int32_t n = 1; n < 0x121; ++n) {
				int32_t x, y;
				if (!around(n, u->x, u->y, x, y) || land_of(x, y) != sea) continue;
				const int32_t holder = map::holder_at(rules_state, x, y, u->owner, true);
				if (holder == -1 || !enemy0(holder)) continue;
				int32_t value = rules_state.scenario.fighter.eval_tile_vulnerability(rules_state, u, x, y);
				const bool held = flag_place(rules_state, u, x, y);
				if (held) value = value + 0x100;
				biq::Civilization* civ =
				    &rules_state.scenario.civilizations[civ3::player(rules_state, u->owner)->race];
				const auto aggression = static_cast<int32_t>(civ->effective_aggression(rules_state));
				if (value < aggression * 8 + 0x100) continue;
				if (!held) value = unguarded(rules_state, u, x, y, value);
				if (value <= best || path(x, y, 0x81u, attack_length) <= 0) continue;
				const int32_t len = (*attack_length);
				int32_t turns = 0;
				if (len > 0) {
					turns = path_turns(rules_state, u, len, fn);
					if (turns > 1 && !static_cast<uint8_t>(rules_state.scenario.map.territory_near(rules_state, x, y, u->owner)))
						continue;
				}
				if (turns <= fewest) fewest = turns, best = value, tx = x, ty = y;
			}
			if (map->in_bounds(tx, ty))
				if (const int32_t d = path(tx, ty, 0x181u, static_cast<int32_t*>(nullptr)); d != 0) return d;
		}
		if (u->damage > 0 && settle(0x1b)) return -2;
		if (bombards()) {
			int32_t best = 0, tx = -1, ty = -1;
			for (int32_t n = 1; n < tiles_in(bombard_range()); ++n) {
				int32_t x, y;
				if (!around(n, u->x, u->y, x, y)) continue;
				const int32_t value = u->ai_bombard_value(rules_state, x, y, 1u);
				if (value > best) best = value, tx = x, ty = y;
			}
			if (map->in_bounds(tx, ty)) {
				u->set_escortee(rules_state, -1);
				u->bombard(rules_state, tx, ty);
				return -2;
			}
		}
		if (static_cast<uint8_t>(tile_at(u->x, u->y)->is_chokepoint()) && own_territory(u->x, u->y) && only(4) == 1) {
			fortify();
			return -2;
		}
		int32_t best = 9999, tx = -1, ty = -1;
		const auto consider = [&](int32_t x, int32_t y) {
			if (path(x, y, 1u, length) > 0 && (*length) < best) best = (*length), tx = x, ty = y;
		};
		const auto head = [&]() -> int32_t {
			if (!map->in_bounds(tx, ty)) return 0;
			return path(tx, ty, 0x101u, static_cast<int32_t*>(nullptr));
		};
		if (map->tile_count) {
			each_tile([&](int32_t x, int32_t y) {
				if (land_of(x, y) != sea || !static_cast<uint8_t>(tile_at(x, y)->is_chokepoint()) || !own_territory(x, y))
					return true;
				const int32_t mx = x & 0xFFFF, my = y & 0xFFFF;
				if (map::count_units_at(rules_state, mx, my, 4, u->owner, 1, -1) == 0) consider(mx, my);
				return true;
			});
			if (const int32_t d = head(); d != 0) return d;
		}
		bool stayed = false;
		if (!ability(7)) {
			best = 9999, tx = -1, ty = -1;
			for (int32_t k = 0; k < landmasses() && !stayed; ++k) {
				if (!(static_cast<uint32_t>(civ3::player(rules_state, u->owner)->unknown_1600[k]) & 2)) continue;
				City* home = home_of(k);
				if (!home || !held_near(home) || !enemy0(home->owner) ||
				    !static_cast<uint8_t>(home->on_sea(rules_state, sea)) ||
				    !home->can_trade_via_water(rules_state))
					continue;
				bool blocked = false;
				for (int32_t n = 1; n < 9 && !blocked; ++n) {
					int32_t x, y;
					if (!around(n, home->x, home->y, x, y) || !static_cast<uint8_t>(tile_at(x, y)->is_water())) continue;
					if (land_of(x, y) != sea) {
						blocked = true;
						break;
					}
					if (map::combat_occupier_at(rules_state, x, y, u->owner, true) == -1) continue;
					const int32_t occupier = map::combat_occupier_at(rules_state, x, y, home->owner, false);
					if (occupier != -1 && !civ3::player(rules_state, home->owner)->at_war[occupier]) blocked = true;
				}
				if (blocked) continue;
				for (int32_t n = 1; n < 9; ++n) {
					int32_t x, y;
					if (!around(n, home->x, home->y, x, y) || land_of(x, y) != sea) continue;
					if (here(x, y)) {
						if (only(4) == 1) {
							stayed = true;
							break;
						}
					} else if (map::count_units_at(rules_state, x, y, 4, u->owner, 1, -1) == 0) {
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
				if (!(static_cast<uint32_t>(civ3::player(rules_state, u->owner)->unknown_1600[k]) & 2)) continue;
				City* home = home_of(k);
				if (!home || !held_near(home) || !enemy0(home->owner) ||
				    !static_cast<uint8_t>(home->on_sea(rules_state, sea)))
					continue;
				for (int32_t n = 1; n < tiles_in(bombard_range()); ++n) {
					int32_t x, y;
					if (!around(n, home->x, home->y, x, y) || land_of(x, y) != sea) continue;
					if (here(x, y)) {
						if (only(7) < 3) {
							stayed = true;
							break;
						}
					} else if (map::count_units_at(rules_state, x, y, 7, u->owner, 1, -1) < 2) {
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
			if (map->tile_count) {
				each_tile([&](int32_t x, int32_t y) {
					if (land_of(x, y) != sea || static_cast<int32_t>(tile_at(x, y)->terrain_type()) != 0xb) return true;
					const int32_t mx = x & 0xFFFF, my = y & 0xFFFF;
					for (int32_t n = 1; n < tiles_in(bombard_range()); ++n) {
						int32_t bx, by;
						if (!around(n, mx, my, bx, by) || u->ai_bombard_value(rules_state, bx, by, 0u) <= 0) continue;
						consider(mx, my);
						break;
					}
					return true;
				});
				if (const int32_t d = head(); d != 0) return d;
			}
		}
		const uint32_t sea_flags = static_cast<uint32_t>(civ3::player(rules_state, u->owner)->unknown_1604[sea]);
		Player* owner = civ3::player(rules_state, u->owner);
		const bool unguarded_sea =
		    sea_flags == 0 ||
		    (!(sea_flags & 2) && (!ability(0xb) || owner->knows_tech_with_flags(rules_state, 0x2000u) ||
		                          owner->count_wonders_with_flag(rules_state, 1u, nullptr) != 0)) ||
		    (!(static_cast<uint32_t>(civ3::player(rules_state, u->owner)->unknown_1604[sea]) & 4) &&
		     (!ability(0xc) || owner->knows_tech_with_flags(rules_state, 0x4000u)));
		if (unguarded_sea) {
			const auto guards = owner->units_in_state_on(rules_state, 0x1a, sea);
			const int32_t wars = owner->war_count(rules_state, true);
			if (guards < (wars != 0 ? 1 : 2) && settle(0x1a)) return -2;
		}
		int32_t most = 0;
		best = 9999, tx = -1, ty = -1;
		if (!map->tile_count) return -1;
		each_tile([&](int32_t x, int32_t y) {
			if (land_of(x, y) != sea) return true;
			const int32_t mx = x & 0xFFFF, my = y & 0xFFFF;
			const int32_t holder = map::holder_at(rules_state, mx, my, u->owner, true);
			if (holder == -1 || !enemy0(holder)) return true;
			const int32_t odds = rules_state.scenario.fighter.eval_tile_vulnerability(rules_state, u, mx, my);
			int32_t value = odds / 64;
			if (flag_place(rules_state, u, mx, my)) {
				value = value + 4;
			} else {
				if (holder == 0) value /= 2;
				value = unguarded(rules_state, u, mx, my, value);
			}
			if (value <= 0 || value < most || path(mx, my, 0x81u, length) <= 0) return true;
			const int32_t len = (*length);
			if (holder == 0 && len > 0) {
				const int32_t spare = u->max_move_points(rules_state) - u->moves_used;
				const int32_t left = spare < 0 ? 0 : spare > 9999 ? 9999 : spare;
				const int32_t spent = u->max_move_points(rules_state) - left;
				if (civ3::checked_div(len - 1 + spent, u->max_move_points(rules_state), fn) + 1 > 4) return true;
			}
			if (len < best) best = len, most = value, tx = mx, ty = my;
			return true;
		});
		if (!map->in_bounds(tx, ty)) return -1;
		return path(tx, ty, 0x181u, static_cast<int32_t*>(nullptr));
	};
	if (direction == 0) {
		direction = decide();
		if (direction == -2) return;
	}
	if (direction > 0) {
		u->set_escortee(rules_state, -1);
		u->step(rules_state, direction, false);
		return;
	}
	int32_t best = 0, tx = -1, ty = -1;
	for (int32_t n = 1; n < 9; ++n) {
		int32_t x, y;
		if (!around(n, u->x, u->y, x, y) || land_of(x, y) != sea || (x == u->previous_x && y == u->previous_y)) continue;
		civ3::map::nearest_city(rules_state, x, y, u->owner, -1, -1, -1, nullptr);
		const int32_t draw =
		    rules_state.nearest_city_steps < 10 ? rules_state.game.random.draw(0x100) & 0xFFFF : 0;
		if (draw > best && path(x, y, 0x81u, static_cast<int32_t*>(nullptr)) > 0) best = draw, tx = x, ty = y;
	}
	if (map->in_bounds(tx, ty)) {
		if (!rules_state.game.ai_patrol || !((static_cast<uint32_t>(u->id) ^ ~static_cast<uint32_t>(rules_state.game.turn)) & 1)) return fortify();
		if (const int32_t d = path(tx, ty, 0x81u, static_cast<int32_t*>(nullptr)); d > 0) {
			u->set_escortee(rules_state, -1);
			u->step(rules_state, d, true);
			return;
		}
	}
	wait();
}

// 0x0045a170 weights candidate ports using the last tile scanned this turn.
// Without a scan, the original reads unset coordinates. Use no tile in that case.
void civ3::Unit::ai_naval_transport(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t direction_storage{};
	int32_t dx_storage{};
	int32_t dy_storage{};
	int32_t walk_next_storage{};
	int32_t next_storage{};
	int32_t next_value{};
	constexpr const char* fn = "unit_ai_naval_transport";
	Map* map = &rules_state.scenario.map;
	civ3::TradeNet* net = &rules_state.trade_net;
	IdList* units = &rules_state.unit_list;
	IdList* cities = &rules_state.city_list;
	TileUnits* list = &rules_state.tile_units;
	Player* owner = civ3::player(rules_state, u->owner);
	int32_t ndy_storage{};
	int32_t ndx_storage{};
	int32_t length_storage{};
	int32_t sea_of_storage{};
	int32_t dir_storage{};
	int32_t* const dir(&dir_storage), *sea_of(&sea_of_storage),
	    *length(&length_storage), *ndx(&ndx_storage), *ndy(&ndy_storage);
	const auto F = [&](int32_t* a) -> decltype(auto) { return (*a); };
	const int32_t sea = static_cast<int32_t>(u->adjacent_sea(rules_state));
	// From below the path's length, which the port search reads after asking
	// the capital's landmass.
	const auto land_of = [&](int32_t x, int32_t y) {
		return map->tile_at(rules_state, x, y)->get_landmass();
	};
	const auto here = [&](int32_t x, int32_t y) { return u->x == x && u->y == y; };
	const auto path = [&](int32_t x, int32_t y, uint32_t flags, int32_t* len) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, flags, len);
	};
	const auto clear_target = [&] { u->target_x = -1, u->target_y = -1; };
	const auto fortify = [&] {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 1);
	};
	const auto set_down = [&](int32_t x, int32_t y) {
		clear_target();
		u->set_escortee(rules_state, -1);
		u->disembark_passengers(rules_state, x, y);
	};
	const auto count_with = [&](int32_t filter, int32_t a, int32_t b, int32_t d) {
		return units::count_at(rules_state, u, static_cast<uint32_t>(filter), a, b, d);
	};
	const auto turns = [&](int32_t len) { return path_turns(rules_state, u, len, fn); };
	// The walk of a tile's units by tile_units_get, `next` in the frame.
	const auto walk = [&](int32_t first, int32_t* next, auto&& visit) {
		for (int32_t id = first; id != -1;) {
			if (Unit* k = find_unit(units, id); k && !visit(k)) return;
			const int32_t slot = F(next);
			if (list->slots && slot >= 0 && slot <= list->last) {
				(*next) = list->slots[slot].next;
				id = list->slots[slot].unit;
			} else {
				(*next) = -1;
				id = list->no_unit;
			}
		}
	};
	// The tile's unit from below the path's length too, which the port
	// search reads after its walk.
	const auto first_unit = [&](Tile* t, int32_t* next) {
		return list->get(static_cast<int32_t>(t->get_unit()), next);
	};
	const auto tile_count = [&] { return int32_t{map->tile_count}; };
	// The last tile a search of the map visited this turn, which the port
	// search asks after (none where no search ran).
	bool scanned = false;
	int32_t last_x = 0, last_y = 0;
	// The map's tiles by index, cut to 16 bits as the code keeps them.
	const auto each_tile = [&](auto&& visit) {
		for (int32_t i = 0; i < tile_count(); ++i) {
			const int32_t half = map->width >> 1;
			const int32_t y = civ3::checked_div(i & 0xFFFF, half, fn);
			const int32_t x = (y & 1) + (i & 0xFFFF) % half * 2;
			scanned = true, last_x = x & 0xFFFF, last_y = y;
			visit(x & 0xFFFF, y & 0xFFFF);
		}
	};
	// Whether (x, y) is a coast of its sea where it may drop its passengers.
	const auto coast = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(rules_state.scenario.map.sea_direction(rules_state, x, y, u->owner, dir, sea_of)) &&
		       F(dir) != 0 && F(sea_of) == sea &&
		       u->ai_can_drop_at(rules_state, x, y, true);
	};
	// The tile of the sea next to a coast in its direction.
	const auto offshore = [&](int32_t d, int32_t x, int32_t y, int32_t& nx, int32_t& ny) {
		map::neighbor_offset(d, ndx, ndy);
		nx = map->wrap_x(F(ndx) + x);
		ny = map->wrap_y(F(ndy) + y);
	};

	if (u->can_heal_at(rules_state, u->x, u->y) && u->damage > 0) {
		clear_target();
		return fortify();
	}
	if (u->ai_wait_for_ready_escorts(rules_state)) return;
	direction_storage = static_cast<int8_t>(u->pop_next_move(rules_state));
	int32_t direction = direction_storage;
	const auto alive_after = [&] {
		const int32_t left = civ3::clamp_int(u->max_hit_points(rules_state) - u->damage, 0, 9999);
		return left != 0;
	};
	if (direction > 0) {
		u->set_escortee(rules_state, -1);
		u->step(rules_state, direction, false);
		if (!alive_after() || !map->in_bounds(u->target_x, u->target_y)) return;
		if (rules_state.scenario.map.distance_sum(u->x, u->y, u->target_x, u->target_y) != 1)
			return;
		const int32_t tx = u->target_x, ty = u->target_y;
		clear_target();
		u->disembark_passengers(rules_state, tx, ty);
		return;
	}
	// The searches for its passengers: the direction they give, or 0 to go
	// on, or -2 where they ended its turn.
	const auto loaded = [&]() -> int32_t {
		if (u->ai_wait_for_escorts(rules_state)) {
			clear_target();
			return -2;
		}
		if (rules_state.game.flags & 0x24000) {
			if (count_with(0x14, u->id, -1, -1) > 0 || count_with(0x16, u->id, -1, -1) > 0) {
				civ3::MapBuilding* home = nullptr;
				if (rules_state.game.flags & 0x20000) home = u->ai_captive_home(rules_state);
				int32_t hx = 0, hy = 0;
				bool found = false;
				if ((rules_state.game.flags & 0x20000) && home) {
					hx = home->x, hy = home->y, found = true;
				} else if (City* capital{static_cast<City*>(cities->object(civ3::player(rules_state, u->owner)->capital))}; capital) {
					hx = capital->x, hy = capital->y, found = true;
				} else if (home) {
					hx = home->x, hy = home->y, found = true;
				}
				if (found) {
					const int16_t land = map::tile_at(rules_state, hx, hy)->get_landmass();
					int32_t nearest = 9999, way = 0, tx = -1, ty = -1;
					if (tile_count())
						each_tile([&](int32_t x, int32_t y) {
							if (map::tile_at(rules_state, x, y)->get_landmass() != land || !coast(x, y)) return;
							const int32_t holder = map::holder_at(rules_state, x, y, -1, true);
							bool allowed = false;
							// The original reads the holder's race before it tests for
							// none (-1), from the record before the players array; for
							// an unheld tile the test below never reads `allowed`.
							if (holder != -1 && (rules_state.game.flags & 0x20000) && civ3::player(rules_state, u->owner)->race != 0) {
								biq::GameSetup* setup = &rules_state.scenario.game_setup;
								const int32_t theirs = setup->civ_alliance(civ3::player(rules_state, holder)->race);
								allowed = setup->civ_alliance(civ3::player(rules_state, u->owner)->race) == theirs;
							}
							if (!allowed && holder != -1 && holder != u->owner) return;
							const int32_t d = map->distance(x, y, hx, hy);
							(*length) = d;
							if (d < nearest) nearest = d, way = F(dir), tx = x, ty = y;
						});
					if (map->in_bounds(tx, ty)) {
						int32_t nx, ny;
						offshore(way, tx, ty, nx, ny);
						if (here(nx, ny)) {
							set_down(tx, ty);
							return -2;
						}
						if (path(nx, ny, 1u, length) > 0) {
							u->target_x = tx, u->target_y = ty;
							if (const int32_t d = path(nx, ny, 0x101u, static_cast<int32_t*>(nullptr)); d != 0) return d;
						}
					}
				}
			} else if (u->capacity(rules_state) - u->carried_count(rules_state) >= 0 &&
			           u->capacity(rules_state) - u->carried_count(rules_state) > 0) {
				int32_t nearest = 7, tx = -1, ty = -1;
				City* capital{static_cast<City*>(cities->object(civ3::player(rules_state, u->owner)->capital))};
				const int16_t land = land_of(capital->x, capital->y);
				if (count_with(0x15, u->owner, -1, -1) > 0 && land_of(u->x, u->y) != land) {
					clear_target();
					fortify();
					return -2;
				}
				int32_t* const dx = &dx_storage, *dy = &dy_storage, *walk_next = &walk_next_storage;
				for (int32_t n = 0; n < 0xa9; ++n) {
					map::neighbor_offset(n, dx, dy);
					const int32_t x = map->wrap_x(F(dx) + u->x);
					const int32_t y = map->wrap_y(F(dy) + u->y);
					if (land_of(x, y) != land && map->in_bounds(x, y))
						walk(first_unit(map->tile_at(rules_state, x, y), walk_next), walk_next, [&](Unit* k) {
							if (civ3::scenario::unit_type(rules_state, k->type)->unit_class != 0 || k->owner != u->owner || k->captive_race == -1 || k->container != -1 ||
							    !map::city_at(rules_state, k->x, k->y) || path(k->x, k->y, 1u, length) == 0)
								return true;
							const int32_t d = map->distance(u->x, u->y, k->x, k->y);
							(*length) = d;
							if (d < nearest) nearest = d, tx = k->x, ty = k->y;
							return true;
						});
					if (nearest <= 0) break;
				}
				if (map->in_bounds(tx, ty))
					if (const int32_t d = path(tx, ty, 0x101u, static_cast<int32_t*>(nullptr)); d != 0) return d;
			}
		}
		if (count_with(0xb, 0xd, u->id, -1) > 0) {
			const int32_t defenders = count_with(0xb, 1, u->id, -1);
			if (defenders + count_with(0xb, 0, u->id, -1) > 0) {
				// The passes keep what the earlier ones found.
				int32_t most = 0, fewest = 0, site_x = -1, site_y = -1, tx = -1, ty = -1;
				for (int32_t pass = 0; pass < 3; ++pass) {
					if (tile_count())
						each_tile([&](int32_t x, int32_t y) {
							if (y == 0 || y >= map->height - 1 || !coast(x, y)) return;
							const int32_t holder = map::holder_at(rules_state, x, y, -1, true);
							if ((holder != -1 && holder != u->owner) || !u->site_unclaimed(rules_state, x, y)) return;
							const int32_t value = rules_state.game.city_site_value(rules_state, x, y, u->owner, false, static_cast<int32_t*>(nullptr));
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
					if (map->in_bounds(tx, ty) && map->in_bounds(site_x, site_y)) break;
				}
				if (map->in_bounds(tx, ty) && map->in_bounds(site_x, site_y)) {
					if (here(tx, ty)) {
						set_down(site_x, site_y);
						return -2;
					}
					if (!(u->damage != 0 && fewest > 0 && turns(fewest) > 1)) {
						u->target_x = site_x, u->target_y = site_y;
						if (const int32_t d = path(tx, ty, 0x101u, static_cast<int32_t*>(nullptr)); d != 0) return d;
					}
				}
			}
		}
		if (map->tile_at(rules_state, u->x, u->y)->has_city()) {
			int32_t* const next = &next_storage;
			walk(civ3::map::first_unit_at(rules_state, u->x, u->y, next), next, [&](Unit* k) {
				if (k->container == u->id && strategy(rules_state, k->type, 13)) k->disembark(rules_state, -1, -1);
				return true;
			});
		}
		if (u->carried_count(rules_state) <= 0 || count_with(0xb, 0xd, u->id, -1) != 0 ||
		    owner->war_count(rules_state, true) <= 0)
			return 0;
		const bool attackers = count_with(0xd, u->id, -1, -1) > 0;
		int32_t fewest = 9999, site_x = -1, site_y = -1, tx = -1, ty = -1;
		const auto landmasses = [&] {
			const uint16_t n = rules_state.scenario.map.stored_continent_count;
			return n ? int32_t{n}
			         : static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.map.landmasses.last) -
			                                static_cast<uint32_t>(rules_state.scenario.map.landmasses.free_count) + 1);
		};
		for (int32_t k = 0; k < landmasses(); ++k) {
			City* goal{static_cast<City*>(cities->object(owner->unknown_160c[k]))};
			if (!goal) continue;
			int32_t nearest = 9999, way = 0, cx = -1, cy = -1;
			if (tile_count())
				each_tile([&](int32_t x, int32_t y) {
					if (land_of(x, y) != k || !coast(x, y)) return;
					const int32_t holder = map::holder_at(rules_state, x, y, -1, true);
					if (holder != -1 && holder != u->owner &&
					    (!attackers || (!owner->at_war[holder] && !(owner->contact[holder] & 0x20))))
						return;
					const int32_t d = map->distance(x, y, goal->x, goal->y);
					(*length) = d;
					if (d >= nearest || !u->can_disembark_anything(rules_state, x, y)) return;
					nearest = d, way = F(dir), cx = x, cy = y;
				});
			if (!map->in_bounds(cx, cy)) continue;
			int32_t nx, ny;
			offshore(way, cx, cy, nx, ny);
			if (here(nx, ny)) {
				fewest = 0, site_x = cx, site_y = cy, tx = nx, ty = ny;
				continue;
			}
			if (path(nx, ny, 1u, length) <= 0) continue;
			Continent* continent = &rules_state.scenario.map.continents[k];
			if (continent->tile_count < 0x15) (*length) = F(length) * 2;
			if (F(length) < fewest) fewest = F(length), site_x = cx, site_y = cy, tx = nx, ty = ny;
		}
		if (!map->in_bounds(tx, ty) || !map->in_bounds(site_x, site_y)) return 0;
		if (here(tx, ty)) {
			set_down(site_x, site_y);
			return -2;
		}
		if (u->damage != 0 && fewest > 0 && turns(fewest) > 1) return 0;
		u->target_x = site_x, u->target_y = site_y;
		return path(tx, ty, 0x101u, static_cast<int32_t*>(nullptr));
	};
	if (direction == 0) {
		direction = loaded();
		if (direction == -2) return;
	}
	const auto wait = [&] {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 0x1d);
		const bool carried_on = static_cast<uint8_t>(u->carry_out_orders(rules_state)) || u->state != 0;
		clear_target();
		if (!carried_on) fortify();
	};
	const auto go = [&](int32_t d) {
		if (d <= 0) return wait();
		u->set_escortee(rules_state, -1);
		u->step(rules_state, d, false);
		const int32_t left = u->max_hit_points(rules_state) - u->damage;
		if (left < 0 || (left <= 9999 && left == 0)) return;
		const int32_t tx = u->target_x, ty = u->target_y;
		if (!map->in_bounds(tx, ty)) return;
		if ((map->distance_x(u->x, tx) + map->distance_y(u->y, ty)) / 2 != 1) return;
		clear_target();
		u->disembark_passengers(rules_state, tx, ty);
	};
	if (direction != 0) return go(direction);
	// With nothing else to do.
	if (map->tile_at(rules_state, u->x, u->y)->has_city()) {
		int32_t* const next = &next_storage;
		const int32_t first =
		    map->in_bounds(u->x, u->y) ? first_unit(map::tile_at(rules_state, u->x, u->y), next) : -1;
		walk(first, next, [&](Unit* k) {
			if (k->container == u->id) k->disembark(rules_state, -1, -1);
			return true;
		});
	}
	if (u->damage > 0) {
		u->set_escortee(rules_state, -1);
		u->set_state(rules_state, 0x1b);
		if (static_cast<uint8_t>(u->carry_out_orders(rules_state)) || u->state != 0) return clear_target();
	}
	bool captives = false;
	for (int32_t id = 0; id <= units->last && !captives; ++id) {
		Unit* k = find_unit(units, id);
		captives = k && k->owner == u->owner && k->captive_race != -1 && map::city_at(rules_state, k->x, k->y);
	}
	const auto landmasses = [&] {
		const uint16_t n = rules_state.scenario.map.stored_continent_count;
		return n ? int32_t{n}
		         : static_cast<int32_t>(static_cast<uint32_t>(rules_state.scenario.map.landmasses.last) -
		                                static_cast<uint32_t>(rules_state.scenario.map.landmasses.free_count) + 1);
	};
	// The search of a port, with the count of transports and the captive by
	// `first`: the city, or none.
	const auto port = [&](bool first) {
		City* capital{static_cast<City*>(cities->object(civ3::player(rules_state, u->owner)->capital))};
		City* at = map::city_at(rules_state, u->x, u->y);
		int32_t fewest = 9999;
		City* found = nullptr;
		for (int32_t k = 0; k < landmasses(); ++k) {
			if (first) {
				const int16_t mine = land_of(u->x, u->y);
				if (owner->strategy_units_on(rules_state, 0xa, k) > (mine == k ? 1 : 0)) continue;
			}
			for (int32_t id = 0; id <= cities->last; ++id) {
				City* city = find_city(cities, id);
				if (!city || city->owner != u->owner || land_of(city->x, city->y) != k ||
				    !static_cast<uint8_t>(city->on_sea(rules_state, sea)) ||
				    map::count_units_at(rules_state, city->x, city->y, 2, 0xa, -1, -1) > (city == at ? 1 : 0))
					continue;
				if (city == at) {
					fewest = 0, found = at;
					break;
				}
				if (path(city->x, city->y, 1u, length) <= 0) continue;
				const int32_t count = civ3::player(rules_state, u->owner)->cities_on_landmass[k];
				(*length) = F(length) + 100 / (count < 1 ? 1 : count);
				// The game's: the tile asked after is the last search's, not the
				// city's.
				if (first && captives && scanned && map->in_bounds(last_x, last_y)) {
					int32_t* const next = &next_value;
					walk(first_unit(map->tile_at(rules_state, last_x, last_y), next), next, [&](Unit* k2) {
						if (k2->captive_race == -1) return true;
						(*length) = F(length) / 4;
						return false;
					});
				}
				if (capital) {
					const auto connected = [&](City* place) {
						return map->tile_at(rules_state, place->x, place->y)->connected_city[u->owner];
					};
					if (connected(city) != connected(capital)) (*length) = F(length) * 2;
					if (land_of(capital->x, capital->y) != k) (*length) = F(length) * 2;
				}
				if (F(length) < fewest) fewest = F(length), found = city;
			}
		}
		return std::pair{found, at};
	};
	const auto head_for = [&](City* city, City* at) {
		if (city == at) {
			clear_target();
			fortify();
			return;
		}
		clear_target();
		go(path(city->x, city->y, 0x101u, static_cast<int32_t*>(nullptr)));
	};
	if (const auto [city, at] = port(true); city) {
		if (city == at) return head_for(city, at);
		clear_target();
		if (const int32_t d = path(city->x, city->y, 0x101u, static_cast<int32_t*>(nullptr)); d != 0) return go(d);
	}
	if (civ3::player(rules_state, u->owner)->units_by_strategy[8] == 0 && owner->units_in_production[8] == 0 &&
	    u->attack_strength(rules_state) > 0 &&
	    u->defence_strength(rules_state) > 0 &&
	    static_cast<uint32_t>(u->carried_count(rules_state)) == 0) {
		clear_target();
		u->ai_naval_power(rules_state);
		return;
	}
	if (const auto [city, at] = port(false); city) return head_for(city, at);
	wait();
}


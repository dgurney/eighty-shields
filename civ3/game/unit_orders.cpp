// A unit's orders (civ3/include/civ3/game/unit.h): the vtable's turn (slot
// 0x54), its standing orders (0x58) and the carrying out of its orders
// (0x5c), the handlers of the orders only that dispatch calls (the go-to,
// a group's go-to, the roads and railroads to a tile, the workers'
// automations, the heal, the exploration, the flight and the raid), and
// slot 0x48, has_strong_escorts, which an escort's AI asks.
//
// The original inlines tile_at's index of a unit's tile in 16-bit
// arithmetic, which the mask to 16 bits makes the same as tile_at's; the
// escorters' walks keep their cursors where the original's frames have
// them, the calls below them.

#include "civ3/game/ai.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/tile.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(unit_set_state);
CIV3_HAND_WRITTEN(player_can_do_worker_job);
CIV3_HAND_WRITTEN(map_colony_blocked);
CIV3_HAND_WRITTEN(map_near_fresh_water);
CIV3_HAND_WRITTEN(unit_build_colony);
CIV3_HAND_WRITTEN(player_add_colony);
CIV3_HAND_WRITTEN(main_screen_unit_on_screen);
CIV3_HAND_WRITTEN(unit_despawn);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(trade_net_tile_connected);
CIV3_HAND_WRITTEN(tile_resource_visible_to);
CIV3_HAND_WRITTEN(resource_is_tradable);
CIV3_HAND_WRITTEN(resource_is_luxury);
CIV3_HAND_WRITTEN(map_sea_direction);
CIV3_HAND_WRITTEN(player_find_enemy_near);

namespace {

using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TradeNet;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t M32 = 0xFFFFFFFFu;
// The orders (Unit::State).
constexpr int32_t no_orders = Unit::no_orders, fortified = Unit::fortified, sentry = Unit::sentry, road_to = Unit::road_to,
                  railroad_to = Unit::railroad_to, fleeing_1d = Unit::fleeing_1d;
// The worker jobs (the TFRM records, biq::WorkerJob::Job).
constexpr int32_t irrigation_job = civ3::biq::WorkerJob::irrigation, fortress_job = civ3::biq::WorkerJob::fortress,
                  road_job = civ3::biq::WorkerJob::road, railroad_job = civ3::biq::WorkerJob::railroad,
                  clear_forest_job = civ3::biq::WorkerJob::clear_forest,
                  clear_swamp_job = civ3::biq::WorkerJob::clear_wetlands,
                  clear_pollution_job = civ3::biq::WorkerJob::clear_damage;
// The terrains (Tile::terrain_type_slot) of a forest, a jungle and a marsh.
constexpr int32_t forest = 7, jungle = 8, marsh = 9;
// The clearings' search of a tile.
constexpr uint32_t clear_flags = 0x21;
// The path searches' flags of a go-to (a person's adds 0x2000) and of a
// road to a tile.
constexpr uint32_t go_to_flags = 0x101, by_hand_flag = 0x2000, road_flags = 0x143;
// The irrigation's searches: of a site from the city, from the unit to the
// site and back to the city.
constexpr uint32_t site_flags = 0x31, to_site_flags = 0x121, to_city_flags = 0x133;
// The trade routes' searches: of a tile or city from the nearest city, from
// the unit to a target the city reaches, to the city, and to the
// destination in its owner's territory or out of it.
constexpr uint32_t route_flags = 0x23, to_target_flags = 0x123, to_nearest_flags = 0x101, home_flags = 0x123,
                   abroad_flags = 0x143;
// The heal's searches of a place, and the enemy's of player_find_enemy_near.
constexpr uint32_t heal_flags = 1, enemy_near_flags = 0x31;
// The raid's search of a target (with 0x100, its path), and the type's
// special action of pillaging.
constexpr uint32_t raid_flags = 0x81, pillage_action = 1u << 3;
// The game's flag of victory locations, and the AI's strategies of offence
// and defence.
constexpr uint32_t victory_locations = 0x2000, offence_strategy = 0, defence_strategy = 1;
// The exploration's searches of a land unit's and another's target (with
// 0x100, its path), and of a barbarian camp to attack.
constexpr uint32_t explore_land_flags = 0x21, explore_flags = 1, camp_flags = 0xa1;
// The tech flags that let a unit that sinks at sea and in the ocean there,
// and the wonder's flag that lets it on the sea.
constexpr uint32_t sea_tech = 0x2000, ocean_tech = 0x4000, sea_wonder = 1;
// The terrains of hills, mountains, the sea and the ocean.
constexpr int32_t hills = 5, mountains = 6, sea_terrain = 12, ocean_terrain = 13;
// The tech flag of irrigation without fresh water.
constexpr uint32_t irrigates_anywhere = 2;
// The air class, whose fortified units wake in a transport.
constexpr int32_t air = UnitType::air;
// The AI's strategy the turn counts (terraform [guess: C3X's names]).
constexpr uint32_t terraform = 12;
// A turn's steps at most, and of the terraformers' moves.
constexpr int32_t most_steps = 0x100, most_terraform = 4;
// Moves and hit points are clamped to this.
constexpr int32_t most_points = 9999;
// What a network game's message of a unit's move adds to its id.
constexpr int32_t moved_id_mark = 0x7a120;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

UnitType type_of(const Cpu& c, int32_t type) { return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(type)]; }
Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
bool human(const Cpu& c, int32_t p) {
	return (civ3::the_game(c).human_players() &
	        bit(Field<int32_t>(c.mem, civ3::globals::players_id + u32(p) * player_size))) != 0;
}
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
// Whether a person moves it by hand: a person's, not automated.
bool by_hand(const Cpu& c, const Unit& u) { return human(c, u.owner()) && !u.automated(); }
// Its moves and hit points left as clamp_int gives them, and as the
// original's inlined tests read them unclamped: none only at 0 or below.
int32_t moves_left_now(Cpu& c, uint32_t depth, const Unit& u) {
	const int32_t v = minus(civ3::direct_at<civ3::units::max_move_points>(c, depth, u), u.moves_used());
	return v < 0 ? 0 : v > most_points ? most_points : v;
}
bool alive_now(Cpu& c, uint32_t depth, const Unit& u) {
	const int32_t v = minus(civ3::direct_at<civ3::units::max_hit_points>(c, depth, u), u.damage());
	return v > 0;
}
void give_orders(Cpu& c, uint32_t depth, const Unit& u, int32_t state) {
	civ3::method_at(c, depth, civ3_unit_set_state, u.addr, {u32(state)});
}
// A place across an edge of the map that wraps, once, as the original
// inlines it.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return v + size;
	return v >= size ? v - size : v;
}
// The tile's index of the unit's place, as the original inlines it.
int32_t tile_index(const Cpu& c, const Unit& u) {
	const Map map = civ3::the_map(c);
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there_unchecked(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, index);
}
// The trade network's key of its last search forgotten, so that the next
// starts afresh.
void forget_search(const Cpu& c) {
	const TradeNet net(c, civ3::globals::trade_net);
	net.key_unit() = 0;
	net.key_flags() = 0;
	net.key_x() = -1;
	net.key_y() = -1;
	net.key_player() = -1;
}
// Its visits of each tile this turn cleared, but one of its own.
void clear_visits(Cpu& c, int32_t at) {
	const TradeNet net(c, civ3::globals::trade_net);
	const uint32_t bytes = u32(int32_t{civ3::the_map(c).tile_count()}) * 4;
	civ3::guest_fill(c, net.per_tile().get(), 0, bytes);
	net.per_tile()[u32(at)] += 1;
}
// Its next step of the go-to's path, else the path searched anew (of a
// person's unit moved by hand with flag 0x2000).
int32_t go_to_step(Cpu& c, uint32_t depth, const Unit& u, uint32_t flags) {
	const auto step = static_cast<int8_t>(civ3::direct_at<civ3::units::pop_next_move>(c, depth, u));
	if (step) return step;
	return civ3::direct_at<civ3::trade_net::set_unit_path>(c, depth, TradeNet(c, civ3::globals::trade_net), u.x(), u.y(),
	                                                      u.goto_x(), u.goto_y(), u, u.owner(), flags,
	                                                      civ3::gaddr<int32_t>(0));
}
uint32_t go_to_search(const Cpu& c, const Unit& u) { return go_to_flags | (by_hand(c, u) ? by_hand_flag : 0); }
bool can_do_job(Cpu& c, uint32_t depth, const Unit& u, int32_t job, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::players::can_do_worker_job>(c, depth, player_of(c, u.owner()), job, x, y, false);
}
// The step its path or a search gave it (0 or less for none) taken; its
// orders cleared where there is none, or where it cannot take it and lives.
void step_on(Cpu& c, uint32_t depth, const Unit& u, int32_t step) {
	if (step > 0) {
		if (static_cast<int32_t>(civ3::virtual_at(c, depth, u.addr, Unit::step_slot, {u32(step), 0})) == 0) return;
		if (!alive_now(c, depth, u)) return;
	}
	give_orders(c, depth, u, no_orders);
}
// The turns of a path of `length` moves, as the original inlines it: none
// for none, else those past its moves left this turn, rounded up, and one.
int32_t turns_for(Cpu& c, uint32_t depth, const Unit& u, int32_t length) {
	if (length <= 0) return 0;
	const int32_t left = moves_left_now(c, depth, u);
	const int32_t past = length - left + civ3::direct_at<civ3::units::max_move_points>(c, depth, u) - 1;
	return past / civ3::direct_at<civ3::units::max_move_points>(c, depth, u) + 1;
}
// Whether it holds a city, or in a game of victory locations one of them,
// with few units there: for a defender at most one defender, else at most
// two of defenders twice, artillery and attackers (count_at's filter 3 of
// 1, 4 and 0).
bool holding_place(Cpu& c, uint32_t depth, const Unit& u, bool places) {
	using namespace civ3;
	if (!direct_at<tile::has_city>(c, depth, tile_there_unchecked(c, depth, u.x(), u.y())) &&
	    !(places && static_cast<uint8_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, u.x(), u.y()).addr, Tile::has_victory_location_slot))))
		return false;
	if (type_of(c, u.type()).ai_strategies() & (1u << defence_strategy)) return direct_at<units::count_at>(c, depth, u, 3, 1, -1, -1) <= 1;
	const int32_t defenders = direct_at<units::count_at>(c, depth, u, 3, 1, -1, -1);
	const int32_t artillery = direct_at<units::count_at>(c, depth, u, 3, 4, -1, -1);
	return static_cast<int32_t>(u32(artillery) + u32(defenders) * 2 + u32(direct_at<units::count_at>(c, depth, u, 3, 0, -1, -1))) <= 2;
}
int32_t path_to(Cpu& c, uint32_t depth, const Unit& u, int32_t x, int32_t y, uint32_t flags) {
	return civ3::direct_at<civ3::trade_net::set_unit_path>(c, depth, TradeNet(c, civ3::globals::trade_net), u.x(), u.y(), x, y,
	                                                      u, u.owner(), flags, civ3::gaddr<int32_t>(0));
}

} // namespace

namespace civ3::units {

// Its go-to's next step (Unit::step_slot), its orders cleared at the
// destination, or where it cannot step and lives.
void go_to(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	const int32_t step = go_to_step(c, depth, u, go_to_search(c, u));
	if (step > 0) {
		if (static_cast<int32_t>(virtual_at(c, depth, u.addr, Unit::step_slot, {u32(step), 0})) == 0) {
			if (u.x() == u.goto_x() && u.y() == u.goto_y()) give_orders(c, depth, u, no_orders);
			return;
		}
		if (!alive_now(c, depth, u)) return;
	}
	give_orders(c, depth, u, no_orders);
}

// The frame: the escorters' walk's cursor 4 below the entry esp. The group's
// go-to: its escorters (each the first of the one before) step after it
// while all of them have moves left, else spend their moves; one that
// cannot step leaves the group. It goes on until the group cannot move, or
// comes back to a tile it has already been on this turn; its orders are
// cleared at the destination or where it stops, but for a death.
void group_turn(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x24;
	const uint32_t cursor = c.esp - 4;
	const IdList units = the_unit_list(c);
	int32_t last = tile_index(c, u);
	clear_visits(c, last);
	u.path_length() = 0;
	bool any, again;
	for (;;) {
		forget_search(c);
		// Whether it and its escorters' chain all have moves left.
		bool moving = moves_left_now(c, depth, u) > 0;
		any = moving;
		if (moving) {
			for (Unit e = u; direct_at<has_escorters>(c, depth, e);) {
				e = find_unit(units, direct_at<next_escorter>(c, depth, e, gaddr<int32_t>(cursor), true));
				moving = moves_left_now(c, depth, e) > 0;
				if (!moving) break;
			}
			any = moving;
		}
		again = moving;
		int32_t step = go_to_step(c, depth, u, go_to_search(c, u));
		if (step == 0) break;
		any = true;
		for (Unit e = u; e;) {
			Unit leaving{c, 0};
			if (moving) {
				if (static_cast<int32_t>(virtual_at(c, depth, e.addr, Unit::step_slot, {u32(step), 0})) != 0) leaving = e;
			} else {
				e.moves_used() = direct_at<max_move_points>(c, depth, e);
			}
			if (multiplayer(c, depth) && !moving)
				direct_at<net::send_unit_moved>(c, depth, the_mp_object(c), e,
				                                e.addr == u.addr ? e.id() + moved_id_mark : 0);
			e = direct_at<has_escorters>(c, depth, e) ? find_unit(units, direct_at<next_escorter>(c, depth, e, gaddr<int32_t>(cursor), true)) : Unit{c, 0};
			if (leaving) direct_at<leave_group>(c, depth, leaving);
		}
		const int32_t at = tile_index(c, u);
		if (at != last) {
			const TradeNet net(c, globals::trade_net);
			if (net.per_tile()[u32(at)] == 1) {
				any = false;
				again = false;
			}
			net.per_tile()[u32(at)] += 1;
			last = at;
		}
		if (!again) {
			if (any && (u.goto_x() != u.x() || u.goto_y() != u.y())) return;
			break;
		}
	}
	if (alive_now(c, depth, u)) give_orders(c, depth, u, no_orders);
}

// The roads and railroads to a tile: the road's job where its owner can
// build one there or it is its job, and for a railroad the railroad's; else
// a step toward the destination, its orders cleared where there is none or
// it cannot step and lives.
void road_to_tile(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	const auto can = [&](int32_t job) {
		return direct_at<players::can_do_worker_job>(c, depth, player_of(c, u.owner()), job, u.x(), u.y(), false) ||
		       u.job() == job;
	};
	const int32_t state = u.state();
	if (state == road_to || state == railroad_to) {
		if (can(road_job)) return direct_at<work_simple_job>(c, depth, u, road_job);
		if (state == railroad_to && can(railroad_job)) return direct_at<work_simple_job>(c, depth, u, railroad_job);
	}
	const int32_t step = go_to_step(c, depth, u, road_flags);
	if (step > 0) {
		if (static_cast<int32_t>(virtual_at(c, depth, u.addr, Unit::step_slot, {u32(step), 0})) == 0) return;
		if (!alive_now(c, depth, u)) return;
	}
	give_orders(c, depth, u, no_orders);
}

// (0x005b36e0) A colony of its owner's at its place (recomputed), the map
// redrawn where the unit shows on the main screen and the screen's player
// has explored its tile, and the unit gone.
void build_colony(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 4;
	method_at(c, depth, civ3_player_add_colony, player(c, u32(u.owner())).addr, {u32(u.x()), u32(u.y()), ~0u, 1});
	if (static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_unit_on_screen, globals::main_screen, {u.addr, 0, 0}))) {
		const Map map = the_map(c);
		const uint32_t index = (u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff;
		const Tile tile = direct_at<map::tile>(c, depth + 4, map, static_cast<int32_t>(index));
		const Player viewer = player(c, u32(Field<int32_t>(c.mem, globals::screen_player)));
		if (tile.explored() & (1u << (u32(viewer.id()) & 0x1f))) rc::wr8(c.mem, globals::map_redraw, 1);
	}
	method_at(c, depth, civ3_unit_despawn, u.addr, {0, 1, 0, 0, 0, 0, 0});
}

// A colony's site: its orders cleared where the map blocks a colony there;
// at the site, a computer's fortress where it may build one or it is its
// job, else the colony; on the way, a road or railroad where it may build
// one or it is its job, else a step. The original also tests the site for
// a barricade's job, behind a test of the place that its way there never
// passes (0x00462180, reached only where y is not the site's, asks that it
// is).
void colony_turn(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x0c;
	if (static_cast<int32_t>(method_at(c, depth, civ3_map_colony_blocked, globals::map,
	                                   {u32(u.goto_x()), u32(u.goto_y()), u32(u.owner())})) != 0)
		return give_orders(c, depth, u, no_orders);
	if (u.x() == u.goto_x() && u.y() == u.goto_y()) {
		if (!human(c, u.owner()) && (can_do_job(c, depth, u, fortress_job, u.x(), u.y()) || u.job() == fortress_job))
			return direct_at<work_simple_job>(c, depth, u, fortress_job);
		direct_at<build_colony>(c, depth, u);
		return;
	}
	if (can_do_job(c, depth, u, road_job, u.x(), u.y()) || u.job() == road_job)
		return direct_at<work_simple_job>(c, depth, u, road_job);
	if (can_do_job(c, depth, u, railroad_job, u.x(), u.y()) || u.job() == railroad_job)
		return direct_at<work_simple_job>(c, depth, u, railroad_job);
	step_on(c, depth, u, go_to_step(c, depth, u, road_flags));
}

// The frame: a site's path length 4 below the entry esp. The irrigation of
// its city's tiles: none for a unit without a city, of a city that must
// build an improvement to grow, or without the tech of irrigating anywhere
// away from fresh water. Without a site on the map, the one of its landmass
// it may irrigate whose path from the city is the shortest, else none. Its
// irrigation where it may or it is its job, else a step: from the city to
// the site, from an irrigated tile or a city by fresh water to the city,
// else to the site.
void auto_irrigate(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x2c;
	const uint32_t length = c.esp - 4;
	const auto landmass = int32_t{static_cast<int16_t>(virtual_at(c, depth, direct_at<map::tile_at>(c, depth, u.x(), u.y()).addr,
	                                                              Tile::get_landmass_slot))};
	const City city = find_city(the_city_list(c), u.ai_city());
	if (!city || direct_at<cities::requires_improvement_to_grow>(c, depth, city) != -1) return give_orders(c, depth, u, no_orders);
	const int32_t cx = city.x(), cy = city.y();
	if (!direct_at<players::knows_tech_with_flags>(c, depth, player_of(c, u.owner()), irrigates_anywhere) &&
	    !static_cast<uint8_t>(method_at(c, depth, civ3_map_near_fresh_water, globals::map, {u32(cx), u32(cy), 1})))
		return give_orders(c, depth, u, no_orders);
	const Map map = the_map(c);
	if (!direct_at<map::in_bounds>(c, depth, map, u.goto_x(), u.goto_y())) {
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
			const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
			if (int32_t{static_cast<int16_t>(virtual_at(c, depth, direct_at<map::tile_at>(c, depth, x, y).addr,
			                                            Tile::get_landmass_slot))} != landmass)
				continue;
			if (!can_do_job(c, depth, u, irrigation_job, x, y)) continue;
			if (direct_at<trade_net::set_unit_path>(c, depth, TradeNet(c, globals::trade_net), cx, cy, x, y, u, u.owner(),
			                                        site_flags, gaddr<int32_t>(length)) <= 0)
				continue;
			const auto got = static_cast<int32_t>(rc::rd32(c.mem, length));
			if (got >= best) continue;
			best = got;
			bx = x;
			by = y;
		}
		if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return give_orders(c, depth, u, no_orders);
		u.goto_x() = bx;
		u.goto_y() = by;
	}
	if (can_do_job(c, depth, u, irrigation_job, u.x(), u.y()) || u.job() == irrigation_job)
		return direct_at<work_simple_job>(c, depth, u, irrigation_job);
	auto step = static_cast<int32_t>(static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u)));
	if (step == 0) {
		bool to_city = false;
		if (u.x() != cx || u.y() != cy) {
			const Tile here = tile_there_unchecked(c, depth, u.x(), u.y());
			to_city = static_cast<uint8_t>(virtual_at(c, depth, here.addr, Tile::has_irrigation_slot, {0})) ||
			          (direct_at<tile::has_city>(c, depth, tile_there_unchecked(c, depth, u.x(), u.y())) &&
			           static_cast<uint8_t>(method_at(c, depth, civ3_map_near_fresh_water, globals::map,
			                                         {u32(u.x()), u32(u.y()), 1})));
		}
		step = to_city ? path_to(c, depth, u, cx, cy, to_city_flags) : path_to(c, depth, u, u.goto_x(), u.goto_y(), to_site_flags);
	}
	step_on(c, depth, u, step);
}

// The frame: a path's length 0x28 below the entry esp. The trade routes:
// with a destination, a road or railroad where it may build one or it is
// its job; else, from the nearest city of its owner on its landmass (its
// orders cleared without one), its path's next step, the destination's
// path anew (in its owner's territory or not), or a target the city's
// path reaches, by its length: a tile of its owner's territory on its
// landmass with a tradable resource the owner sees, not connected to the
// city, the length halved for a resource the city lacks; else another of
// its owner's cities on its landmass on another network. These first
// searches skip a target that a worker of its owner builds a route to
// (0x0046298f, 0x00462bec); where both find nothing, the original runs the
// two again without that test (0x00462e2b to 0x00462e5f, 0x0046306b to
// 0x004630a6). The unit goes to the target where it stands on the city's
// network, else to the city.
void auto_trade_routes(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x38;
	const uint32_t length = c.esp - 0x28;
	const Map map = the_map(c);
	const TradeNet net(c, globals::trade_net);
	const auto landmass = int32_t{static_cast<int16_t>(virtual_at(c, depth, direct_at<map::tile_at>(c, depth, u.x(), u.y()).addr,
	                                                              Tile::get_landmass_slot))};
	if (direct_at<map::in_bounds>(c, depth, map, u.goto_x(), u.goto_y())) {
		if (can_do_job(c, depth, u, road_job, u.x(), u.y()) || u.job() == road_job)
			return direct_at<work_simple_job>(c, depth, u, road_job);
		if (can_do_job(c, depth, u, railroad_job, u.x(), u.y()) || u.job() == railroad_job)
			return direct_at<work_simple_job>(c, depth, u, railroad_job);
	}
	const City city{c.mem, call_at(c, depth, civ3_find_nearest_city,
	                               {u32(u.x()), u32(u.y()), u32(u.owner()), u32(landmass), M32, M32, 0})};
	if (!city) return give_orders(c, depth, u, no_orders);
	const int32_t cx = city.x(), cy = city.y();
	const auto connected = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_trade_net_tile_connected, net.addr, {city.addr, u32(x), u32(y)})) != 0;
	};
	const auto search = [&](int32_t x, int32_t y, int32_t tx, int32_t ty, uint32_t flags, uint32_t out) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, x, y, tx, ty, u, u.owner(), flags, gaddr<int32_t>(out));
	};
	// The unit's path to a target the city reaches: to it on the city's
	// network, else to the city.
	const auto go = [&](int32_t tx, int32_t ty) {
		if (connected(u.x(), u.y())) {
			u.goto_x() = tx;
			u.goto_y() = ty;
			return search(u.x(), u.y(), tx, ty, to_target_flags, 0);
		}
		u.goto_x() = -1;
		u.goto_y() = -1;
		return search(u.x(), u.y(), cx, cy, to_nearest_flags, 0);
	};
	const auto no_worker_goes = [&](int32_t x, int32_t y) {
		return direct_at<players::route_workers_to>(c, depth, player_of(c, u.owner()), x, y) == 0;
	};
	const auto resource_target = [&](bool unrouted) -> int32_t {
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
			const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
			if (int32_t{static_cast<int16_t>(virtual_at(c, depth, direct_at<map::tile_at>(c, depth, x, y).addr,
			                                            Tile::get_landmass_slot))} != landmass)
				continue;
			if (static_cast<uint8_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, x, y).addr, Tile::get_territory_slot)) !=
			    u.owner())
				continue;
			if (connected(x, y)) continue;
			const auto resource = static_cast<int32_t>(method_at(c, depth, civ3_tile_resource_visible_to,
			                                                     tile_there_unchecked(c, depth, x, y).addr, {u32(u.owner())}));
			if (resource == -1) continue;
			const uint32_t good = rc::rd32(c.mem, globals::scenario_goods) + u32(resource) * 0x5c;
			if (!static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_tradable, good))) continue;
			if (unrouted && !no_worker_goes(x, y)) continue;
			if (search(cx, cy, x, y, route_flags, length) <= 0) continue;
			auto got = static_cast<int32_t>(rc::rd32(c.mem, length));
			if (!direct_at<cities::has_resource>(c, depth, city, resource)) {
				got /= 2;
				rc::wr32(c.mem, length, u32(got));
			}
			if (got >= best) continue;
			best = got;
			bx = x;
			by = y;
		}
		if (!direct_at<map::in_bounds>(c, depth, map, bx, by)) return 0;
		return go(bx, by);
	};
	const auto city_target = [&](bool unrouted) -> int32_t {
		const IdList cities = the_city_list(c);
		int32_t best = most_points;
		City found{c, 0};
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City other = find_city(cities, id);
			if (!other) continue;
			if (int32_t{static_cast<int16_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, other.x(), other.y()).addr,
			                                            Tile::get_landmass_slot))} != landmass)
				continue;
			if (other.addr == city.addr || int32_t{other.owner()} != u.owner()) continue;
			const int16_t here = tile_there_unchecked(c, depth, cx, cy).connected_city()[u32(u.owner())];
			if (here == tile_there_unchecked(c, depth, other.x(), other.y()).connected_city()[u32(u.owner())]) continue;
			if (unrouted && !no_worker_goes(other.x(), other.y())) continue;
			if (search(cx, cy, other.x(), other.y(), route_flags, length) <= 0) continue;
			const auto got = static_cast<int32_t>(rc::rd32(c.mem, length));
			if (got >= best) continue;
			best = got;
			found = other;
		}
		if (!found) return 0;
		return go(found.x(), found.y());
	};
	int32_t step = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (step == 0 && direct_at<map::in_bounds>(c, depth, map, u.goto_x(), u.goto_y())) {
		const bool home = static_cast<uint8_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, u.goto_x(), u.goto_y()).addr,
		                                                  Tile::get_territory_slot)) == u.owner();
		step = search(u.x(), u.y(), u.goto_x(), u.goto_y(), home ? home_flags : abroad_flags, 0);
	}
	if (step == 0) step = resource_target(true);
	if (step == 0) step = city_target(true);
	if (step == 0) step = resource_target(false);
	if (step == 0) step = city_target(false);
	step_on(c, depth, u, step);
}

// The frame: a path's length 0x20 below the entry esp. The clearing of a
// kind of tile (`kind`) of its owner's territory by a job: its own tile's
// where it is one, else its path's next step, else a path to the best such
// tile of its landmass it can reach, the shortest by its length and one
// more times one more than the units there (count_units_at's filter 2 of
// 0xc): first of those no more than one worker goes to but its own place
// and its destination, then of all. Its orders are cleared where it finds
// none.
template <class Kind>
void auto_clear(rc::Cpu& c, Unit u, Kind kind, int32_t job) {
	constexpr uint32_t depth = 0x30;
	const uint32_t length = c.esp - 0x20;
	const Map map = the_map(c);
	const auto tile_of = [&](int32_t x, int32_t y) { return tile_there_unchecked(c, depth, x, y); };
	const auto landmass = int32_t{static_cast<int16_t>(virtual_at(c, depth, tile_of(u.x(), u.y()).addr, Tile::get_landmass_slot))};
	const auto owned = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(virtual_at(c, depth, tile_of(x, y).addr, Tile::get_territory_slot)) == u.owner();
	};
	if (kind(c, depth, tile_of(u.x(), u.y())) && owned(u.x(), u.y())) {
		u.goto_x() = -1;
		u.goto_y() = -1;
		return direct_at<work_simple_job>(c, depth, u, job);
	}
	if (const int32_t step = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u))) return step_on(c, depth, u, step);
	const TradeNet net(c, globals::trade_net);
	for (const bool few_workers : {true, false}) {
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
			const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
			if (int32_t{static_cast<int16_t>(virtual_at(c, depth, tile_of(x, y).addr, Tile::get_landmass_slot))} != landmass) continue;
			if (!owned(x, y)) continue;
			if (few_workers && !(u.x() == x && u.y() == y) && !(u.goto_x() == x && u.goto_y() == y) &&
			    direct_at<players::workers_at>(c, depth, player_of(c, u.owner()), x, y) > 1)
				continue;
			if (!kind(c, depth, tile_of(x, y))) continue;
			if (direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), clear_flags,
			                                        gaddr<int32_t>(length)) <= 0)
				continue;
			const auto got = static_cast<int32_t>(rc::rd32(c.mem, length)) + 1;
			const int32_t units = direct_at<map::count_units_at>(c, depth, x, y, 2, 0xc, -1, -1);
			const auto score = static_cast<int32_t>(u32(units + 1) * u32(got));
			rc::wr32(c.mem, length, u32(score));
			if (score >= best) continue;
			best = score;
			bx = x;
			by = y;
		}
		if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) continue;
		u.goto_x() = bx;
		u.goto_y() = by;
		const int32_t step = path_to(c, depth, u, bx, by, to_site_flags);
		if (step != 0) return step_on(c, depth, u, step);
	}
	give_orders(c, depth, u, no_orders);
}

// The clearing of a forest (terrain 7), a jungle or marsh (8 or 9) and
// pollution (the tile's has_pollution_or_craters of player 0), by the
// jobs 6, 7 and 8.
void auto_clear_forest(rc::Cpu& c, Unit u) {
	auto_clear(c, u, [](Cpu& c, uint32_t, const Tile& t) { return t.terrain_of(c) == forest; }, clear_forest_job);
}
void auto_clear_swamp(rc::Cpu& c, Unit u) {
	auto_clear(c, u, [](Cpu& c, uint32_t, const Tile& t) { return t.terrain_of(c) == jungle || t.terrain_of(c) == marsh; },
	           clear_swamp_job);
}
void auto_clear_pollution(rc::Cpu& c, Unit u) {
	auto_clear(c, u,
	           [](Cpu& c, uint32_t depth, const Tile& t) {
		           return static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::has_pollution_or_craters_slot, {0})) != 0;
	           },
	           clear_pollution_job);
}

// The frame: the offsets 8 and 4 below the entry esp. The work of the tile
// of its city's area its city's AI wants worked (City::best_worker_tile_slot,
// exactly unless status bit 4 is set): there, the job of the state the
// city's AI gives (instruct_worker); else a step toward it. Its orders are
// cleared without a city or a tile on the map. The original passes the
// bool as its byte with the status's bits above it.
void auto_city_tiles(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x18;
	const uint32_t dx = c.esp - 8, dy = c.esp - 4;
	const City city = find_city(the_city_list(c), u.ai_city());
	if (!city) return give_orders(c, depth, u, no_orders);
	const auto exact = [&] {
		const uint32_t shifted = u.status() >> 4;
		return (shifted & ~0xffu) | (~shifted & 1);
	};
	const auto slot = static_cast<int32_t>(virtual_at(c, depth, city.addr, City::best_worker_tile_slot, {u.addr, exact()}));
	if (slot == 0) return give_orders(c, depth, u, no_orders);
	direct_at<map::neighbor_offset>(c, depth, slot, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
	const Map map = the_map(c);
	const int32_t x = direct_at<map::wrap_x>(c, depth, map, int32_t{city.x()} + static_cast<int32_t>(rc::rd32(c.mem, dx)));
	const int32_t y = direct_at<map::wrap_y>(c, depth, map, int32_t{city.y()} + static_cast<int32_t>(rc::rd32(c.mem, dy)));
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return give_orders(c, depth, u, no_orders);
	if (u.x() == x && u.y() == y) {
		u.goto_x() = -1;
		u.goto_y() = -1;
		const auto state = static_cast<int32_t>(virtual_at(c, depth, city.addr, City::instruct_worker_slot,
		                                                   {u32(u.x()), u32(u.y()), exact(), 0}));
		return direct_at<work_simple_job>(c, depth, u, state - 2);
	}
	int32_t step = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	if (step == 0) {
		u.goto_x() = x;
		u.goto_y() = y;
		step = path_to(c, depth, u, x, y, to_site_flags);
	}
	step_on(c, depth, u, step);
}

// The frame: a path's length 0x18 below the entry esp, the neighbours'
// offsets 8 and 4. To heal (C3X's 0x1b): fortified where it can heal in a
// city; else its path's next step, else a path to a city of its owner it
// reaches in no more turns than its damage where an enemy is near or it
// has lost more than a hit point (else none), the shortest; else fortified
// where it can heal; else a path to the nearest place it can heal within
// 80 tiles, else on the map. Its orders are cleared where there is none.
void go_heal(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x30;
	const uint32_t length = c.esp - 0x18, dx = c.esp - 8, dy = c.esp - 4;
	const Map map = the_map(c);
	const TradeNet net(c, globals::trade_net);
	virtual_at(c, depth, tile_there_unchecked(c, depth, u.x(), u.y()).addr, Tile::get_landmass_slot);
	const auto heals = [&](int32_t x, int32_t y) { return direct_at<can_heal_at>(c, depth, u, x, y); };
	if (heals(u.x(), u.y()) && direct_at<tile::has_city>(c, depth, tile_there_unchecked(c, depth, u.x(), u.y())))
		return give_orders(c, depth, u, fortified);
	if (const int32_t step = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u))) return step_on(c, depth, u, step);
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, uint32_t out) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), flags, gaddr<int32_t>(out));
	};
	const bool urgent = u.damage() > 1 ||
	                    static_cast<uint8_t>(method_at(c, depth, civ3_player_find_enemy_near, player_of(c, u.owner()).addr,
	                                                   {u32(u.x()), u32(u.y()), 1, 1, 0, 1, 1, enemy_near_flags, 0}));
	{
		const IdList cities = the_city_list(c);
		int32_t best = most_points;
		City found{c, 0};
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city = find_city(cities, id);
			if (!city || int32_t{city.owner()} != u.owner()) continue;
			if (search(city.x(), city.y(), heal_flags, length) <= 0) continue;
			const int32_t limit = urgent ? u.damage() : 0;
			const auto got = static_cast<int32_t>(rc::rd32(c.mem, length));
			if (turns_for(c, depth, u, got) > limit || got >= best) continue;
			best = got;
			found = city;
		}
		if (found) {
			if (const int32_t step = search(found.x(), found.y(), to_nearest_flags, 0)) return step_on(c, depth, u, step);
		}
	}
	if (heals(u.x(), u.y())) return give_orders(c, depth, u, fortified);
	// The nearest place it heals: around it, then anywhere.
	const auto go_best = [&](auto each) {
		int32_t best = most_points, bx = -1, by = -1;
		each([&](int32_t x, int32_t y) {
			if (!heals(x, y) || search(x, y, heal_flags, length) <= 0) return;
			const auto got = static_cast<int32_t>(rc::rd32(c.mem, length));
			if (got >= best) return;
			best = got;
			bx = x;
			by = y;
		});
		if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return 0;
		return search(bx, by, to_nearest_flags, 0);
	};
	int32_t step = go_best([&](auto visit) {
		for (int32_t k = 1; k < 0x51; ++k) {
			direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
			const int32_t x = wrapped(u.x() + static_cast<int32_t>(rc::rd32(c.mem, dx)), map.width(), map.wrap_flags() & Map::wraps_x) & 0xFFFF;
			const int32_t y = wrapped(u.y() + static_cast<int32_t>(rc::rd32(c.mem, dy)), map.height(), map.wrap_flags() & Map::wraps_y) & 0xFFFF;
			if (x < map.width() && y < map.height()) visit(x, y);
		}
	});
	if (step == 0)
		step = go_best([&](auto visit) {
			for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
				const int32_t half = map.width() >> 1;
				const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
				visit((column * 2 + (row & 1)) & 0xFFFF, row & 0xFFFF);
			}
		});
	step_on(c, depth, u, step);
}

// The frame: a path's length 4 below the entry esp. To flee (C3X's 0x1c and
// 0x1d) to its owner's cities: fortified in a city where it defends or a
// defender is there (count_units_at's filter 6); else its path's next step;
// else the shortest path to a city where it defends or a defender is there,
// first of those it reaches within a turn by the search 0x201, then by
// 0x801, then by 0x201 again; else fortified in a city; else the shortest
// to any of its owner's cities, by 0x801, then by 0x201. Each found city's
// path is searched again with 0x100 more. Its orders are cleared where
// there is none.
void flee(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x24;
	const uint32_t length = c.esp - 4;
	const Map map = the_map(c);
	const TradeNet net(c, globals::trade_net);
	const auto in_city = [&] { return direct_at<tile::has_city>(c, depth, tile_there_unchecked(c, depth, u.x(), u.y())); };
	if (in_city() && (direct_at<defence_strength>(c, depth, u) > 0 || direct_at<count_at>(c, depth, u, 6, -1, 0, -1) > 0))
		return give_orders(c, depth, u, fortified);
	if (const int32_t step = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u))) return step_on(c, depth, u, step);
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, uint32_t out) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), flags, gaddr<int32_t>(out));
	};
	// The shortest path to one of its owner's cities (defended, where asked;
	// within a turn, where asked), and the step of its path searched again.
	const auto go_city = [&](bool defended, uint32_t flags, bool within_turn) -> int32_t {
		const IdList cities = the_city_list(c);
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city = find_city(cities, id);
			if (!city || int32_t{city.owner()} != u.owner()) continue;
			if (defended && direct_at<defence_strength>(c, depth, u) == 0 &&
			    direct_at<map::count_units_at>(c, depth, city.x(), city.y(), 6, -1, 0, -1) == 0)
				continue;
			if (search(city.x(), city.y(), flags, length) <= 0) continue;
			const auto got = static_cast<int32_t>(rc::rd32(c.mem, length));
			if (within_turn && turns_for(c, depth, u, got) > 1) continue;
			if (got >= best) continue;
			best = got;
			bx = city.x();
			by = city.y();
		}
		// The first search asks map::in_bounds, the others inline its test.
		if (within_turn ? !direct_at<map::in_bounds>(c, depth, map, bx, by)
		                : bx < 0 || bx >= map.width() || by < 0 || by >= map.height())
			return 0;
		return search(bx, by, flags | 0x100, 0);
	};
	int32_t step = go_city(true, 0x201, true);
	if (step == 0) step = go_city(true, 0x801, false);
	if (step == 0) step = go_city(true, 0x201, false);
	if (step == 0) {
		if (in_city()) return give_orders(c, depth, u, fortified);
		step = go_city(false, 0x801, false);
		if (step == 0) step = go_city(false, 0x201, false);
	}
	step_on(c, depth, u, step);
}

// The frame: a path's length 0x2c below the entry esp, the neighbours'
// offsets 0xc and 8. The AI's raid (C3X's 0x1e) [guess]: its path's next
// step; its orders cleared in a city or, in a game of victory locations
// (flag 0x2000), on one, where its units are few (for a defender, at most
// one defender; else at most two of defenders twice, artillery and
// attackers: count_at's filter 3 of 1, 4 and 0); else the AI's searches of
// a city, a victory location (in such a game) and a colony; else the first
// of the 80 tiles around it, of its landmass, held by an enemy that a
// fight there would win (eval_tile_vulnerability's 0x400), that it reaches
// within a turn; else the tile of its landmass nearest by path (four times
// for a luxury) where an enemy's territory or colony has a tradable
// resource that both see, on the enemy's trade network, with no other
// player's unit there, its own tile at once. At its own tile it pillages
// where its type may and the AI values it, letting go of its escortee; it
// goes elsewhere only with more than a hit point left. Its orders are
// cleared where there is none.
void raid(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x3c;
	const uint32_t length = c.esp - 0x2c, dx = c.esp - 0xc, dy = c.esp - 8;
	const Map map = the_map(c);
	const TradeNet net(c, globals::trade_net);
	const auto landmass_of = [&](int32_t x, int32_t y) {
		return int32_t{static_cast<int16_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, x, y).addr, Tile::get_landmass_slot))};
	};
	const int32_t landmass = landmass_of(u.x(), u.y());
	if (const int32_t step = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u))) return step_on(c, depth, u, step);
	const bool places = (the_game(c).flags() & victory_locations) != 0;
	if (holding_place(c, depth, u, places)) return give_orders(c, depth, u, no_orders);
	if (const int32_t step = direct_at<ai_seek_city>(c, depth, u, 0u, 1)) return step_on(c, depth, u, step);
	if (places) {
		if (const int32_t step = direct_at<ai_seek_victory_location>(c, depth, u, 0u, 1)) return step_on(c, depth, u, step);
	}
	if (const int32_t step = direct_at<seek_colony>(c, depth, u, 0u, 1)) return step_on(c, depth, u, step);
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, uint32_t out) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), flags, gaddr<int32_t>(out));
	};
	const auto enemy = [&](int32_t player, bool by_contact) {
		return static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::is_enemy_of_player_slot, {u32(player), by_contact ? 1u : 0u})) != 0;
	};
	for (int32_t k = 1; k < 0x51; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, u.x() + static_cast<int32_t>(rc::rd32(c.mem, dx))) & 0xFFFF;
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, u.y() + static_cast<int32_t>(rc::rd32(c.mem, dy))) & 0xFFFF;
		if (x >= map.width() || y >= map.height()) continue;
		if (landmass_of(x, y) != landmass) continue;
		const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
		if (holder == -1 || !enemy(holder, false)) continue;
		if (direct_at<fighter::eval_tile_vulnerability>(c, depth, the_fighter(c), u, x, y) != 0x400) continue;
		if (search(x, y, raid_flags, length) <= 0) continue;
		if (turns_for(c, depth, u, static_cast<int32_t>(rc::rd32(c.mem, length))) > 1) continue;
		if (const int32_t step = search(x, y, raid_flags | 0x100, 0)) return step_on(c, depth, u, step);
		break;
	}
	int32_t best = most_points, bx = -1, by = -1;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
		const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
		if (landmass_of(x, y) != landmass) continue;
		const Tile tile = tile_there_unchecked(c, depth, x, y);
		int32_t holder = static_cast<uint8_t>(virtual_at(c, depth, tile.addr, Tile::get_territory_slot));
		if (holder == 0) {
			if (!direct_at<tile::has_colony>(c, depth, tile_there_unchecked(c, depth, x, y))) continue;
			holder = direct_at<map::building_owner_at>(c, depth, x, y);
		}
		if (holder == -1 || !enemy(holder, true)) continue;
		const auto resource = static_cast<int32_t>(method_at(c, depth, civ3_tile_resource_visible_to,
		                                                     tile_there_unchecked(c, depth, x, y).addr, {u32(holder)}));
		if (resource == -1) continue;
		if (resource != static_cast<int32_t>(method_at(c, depth, civ3_tile_resource_visible_to,
		                                               tile_there_unchecked(c, depth, x, y).addr, {u32(u.owner())})))
			continue;
		const uint32_t good = rc::rd32(c.mem, globals::scenario_goods) + u32(resource) * 0x5c;
		if (!static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_tradable, good))) continue;
		if (tile_there_unchecked(c, depth, x, y).connected_city()[u32(holder)] == -1) continue;
		const int32_t occupier = direct_at<map::combat_occupier_at>(c, depth, x, y, u.owner(), true);
		if (occupier != -1 && occupier != u.owner()) continue;
		if (u.x() == x && u.y() == y) {
			bx = x;
			by = y;
			break;
		}
		if (search(x, y, raid_flags, length) <= 0) continue;
		auto got = static_cast<int32_t>(rc::rd32(c.mem, length));
		if (static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_luxury, rc::rd32(c.mem, globals::scenario_goods) + u32(resource) * 0x5c))) {
			got = static_cast<int32_t>(u32(got) * 4);
			rc::wr32(c.mem, length, u32(got));
		}
		if (got >= best) continue;
		best = got;
		bx = x;
		by = y;
	}
	if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return give_orders(c, depth, u, no_orders);
	if (u.x() == bx && u.y() == by) {
		if ((type_of(c, u.type()).actions()[UnitType::special_actions] & pillage_action) &&
		    direct_at<can_pillage>(c, depth, u, u.x(), u.y()) && direct_at<ai_pillage_value>(c, depth, u, u.x(), u.y()) > 0) {
			direct_at<set_escortee>(c, depth, u, -1);
			return direct_at<attack_tile>(c, depth, u, u.x(), u.y(), false);
		}
		return give_orders(c, depth, u, no_orders);
	}
	const int32_t hp = minus(direct_at<max_hit_points>(c, depth, u), u.damage());
	if (hp <= 1) return give_orders(c, depth, u, no_orders);
	step_on(c, depth, u, search(bx, by, raid_flags | 0x100, 0));
}

// The frame: the neighbours' offsets 0x24 and 0x20 below the entry esp, a
// path's length 0x10. The exploration (C3X's 0x1a) of its landmass (a
// ship's, or its city's largest sea): its orders cleared for a computer's
// attacker or defender on a landmass its owner's AI marks (0x1600's bits 0
// and 1), or where an enemy is near; a damaged unit skips its turn where it
// heals, a computer's ends its orders where it cannot. Then its path's
// next step; for a computer's land attacker the AI's way to a city or
// victory location to hold (as the raid's), its searches of a victory
// location, a city, a colony and a unit to escort, an attack within a turn
// of the 80 tiles around it, and of those a barbarian camp it would win
// against by its civilization's aggression, the likeliest within four
// turns. Else the best explored tile of the 48 around it with nobody
// there, in its owner's territory or none's, that its type may enter
// (abilities 0xb and 0xc keep it off the sea and the ocean without their
// techs and wonder), by its neighbours unexplored and goody huts, with a
// draw, within a turn; else the nearest such tile on the map with an
// unexplored neighbour it would see. Without one, its owner marks the
// landmass explored (0x1604's bit 0; for a ship's sea, bits 1 and 2 where
// the sea and the ocean are open to it) and its orders are cleared.
void explore(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x4c;
	const uint32_t dx = c.esp - 0x24, dy = c.esp - 0x20, length = c.esp - 0x10;
	const Map map = the_map(c);
	const TradeNet net(c, globals::trade_net);
	const UnitType type = type_of(c, u.type());
	const Player owner = player_of(c, u.owner());
	const auto landmass_of = [&](int32_t x, int32_t y) {
		return int32_t{static_cast<int16_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, x, y).addr, Tile::get_landmass_slot))};
	};
	int32_t landmass;
	const City port = type.unit_class() == UnitType::sea ? direct_at<map::city_at>(c, depth, u.x(), u.y()) : City{c, 0};
	if (port) landmass = direct_at<cities::largest_adjacent_sea>(c, depth, port);
	else landmass = landmass_of(u.x(), u.y());
	const bool person = human(c, u.owner());
	const uint32_t s = type.ai_strategies();
	if (!person && (s & (1u << offence_strategy | 1u << defence_strategy)) && (owner.unknown_1600()[u32(landmass)] & 3))
		return give_orders(c, depth, u, no_orders);
	const bool fearless = direct_at<has_ability>(c, depth, u, 0x11);
	if (static_cast<uint8_t>(method_at(c, depth, civ3_player_find_enemy_near, owner.addr,
	                                   {u32(u.x()), u32(u.y()), 0, fearless ? 0u : 1u, 0, 0, person ? 1u : 0u, 9, 0})))
		return give_orders(c, depth, u, no_orders);
	if (u.damage() > 0) {
		if (direct_at<can_heal_at>(c, depth, u, u.x(), u.y())) return direct_at<skip_turn>(c, depth, u);
		if (!person) return give_orders(c, depth, u, no_orders);
	}
	int32_t step = static_cast<int8_t>(direct_at<pop_next_move>(c, depth, u));
	const bool attacker = !person && direct_at<attack_strength>(c, depth, u) > 0 && type.unit_class() == UnitType::land;
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, uint32_t out) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, u.x(), u.y(), x, y, u, u.owner(), flags, gaddr<int32_t>(out));
	};
	const auto explored = [&](int32_t x, int32_t y) {
		return (tile_there_unchecked(c, depth, x, y).explored() & bit(owner.id())) != 0;
	};
	const auto around = [&](int32_t k, int32_t from_x, int32_t from_y, int32_t& x, int32_t& y) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		x = direct_at<map::wrap_x>(c, depth, map, from_x + static_cast<int32_t>(rc::rd32(c.mem, dx)));
		y = direct_at<map::wrap_y>(c, depth, map, from_y + static_cast<int32_t>(rc::rd32(c.mem, dy)));
	};
	if (attacker && step == 0) {
		const bool places = (the_game(c).flags() & victory_locations) != 0;
		if (direct_at<defence_strength>(c, depth, u) > 0 && holding_place(c, depth, u, places)) return give_orders(c, depth, u, no_orders);
		if (places) step = direct_at<ai_seek_victory_location>(c, depth, u, 0u, 0x12);
		if (step == 0) step = direct_at<ai_seek_city>(c, depth, u, 0u, 0xc);
		if (step == 0) step = direct_at<seek_colony>(c, depth, u, 0u, 6);
		if (step == 0 && (s & (1u << offence_strategy | 1u << defence_strategy)) && direct_at<seek_escortee>(c, depth, u, 0xd, 0u, 0u, 0u))
			return;
		// An attack within a turn.
		for (int32_t k = 1; step == 0 && k < 0x51; ++k) {
			int32_t x, y;
			around(k, u.x(), u.y(), x, y);
			x &= 0xFFFF;
			y &= 0xFFFF;
			if (x >= map.width() || y >= map.height() || landmass_of(x, y) != landmass) continue;
			const int32_t holder = direct_at<map::holder_at>(c, depth, x, y, u.owner(), true);
			if (holder == -1 || !static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::is_enemy_of_player_slot, {u32(holder), 0})))
				continue;
			if (direct_at<fighter::eval_tile_vulnerability>(c, depth, the_fighter(c), u, x, y) != 0x400) continue;
			if (search(x, y, raid_flags, length) <= 0) continue;
			if (turns_for(c, depth, u, static_cast<int32_t>(rc::rd32(c.mem, length))) > 1) continue;
			step = search(x, y, raid_flags | 0x100, 0);
			break;
		}
		// A barbarian camp, the likeliest win within four turns.
		if (step == 0) {
			int32_t best = 0, bx = -1, by = -1;
			for (int32_t k = 1; k < 0x51; ++k) {
				int32_t x, y;
				around(k, u.x(), u.y(), x, y);
				x &= 0xFFFF;
				y &= 0xFFFF;
				if (x >= map.width() || y >= map.height() || landmass_of(x, y) != landmass) continue;
				if (!static_cast<uint8_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, x, y).addr, Tile::has_camp_slot, {0}))) continue;
				const int32_t value = direct_at<fighter::eval_tile_vulnerability>(c, depth, the_fighter(c), u, x, y);
				const biq::Civilization civ =
				    Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(owner.race())];
				const auto aggression = static_cast<int32_t>(virtual_at(c, depth, civ.addr, biq::Civilization::effective_aggression_slot));
				if (value < static_cast<int32_t>(u32(aggression) * 8 + 0x100) || value <= best) continue;
				if (search(x, y, camp_flags, length) <= 0) continue;
				if (turns_for(c, depth, u, static_cast<int32_t>(rc::rd32(c.mem, length))) > 4) continue;
				best = value;
				bx = x;
				by = y;
			}
			if (bx >= 0 && bx < map.width() && by >= 0 && by < map.height()) step = search(bx, by, camp_flags | 0x100, 0);
		}
	}
	if (step != 0) return step_on(c, depth, u, step);
	const bool land = type.unit_class() == UnitType::land;
	const uint32_t flags = land ? explore_land_flags : explore_flags;
	// A tile it may explore from: explored, of nobody, its type may enter
	// it, in its owner's territory or none's.
	const auto may_explore = [&](int32_t x, int32_t y) {
		if (direct_at<map::holder_at>(c, depth, x, y, -1, true) != -1 || !explored(x, y)) return false;
		const auto terrain = [&] {
			return static_cast<int32_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, x, y).addr, Tile::terrain_type_slot));
		};
		if (direct_at<has_ability>(c, depth, u, UnitType::sinks_at_sea) && !direct_at<players::knows_tech_with_flags>(c, depth, owner, sea_tech) &&
		    direct_at<players::count_wonders_with_flag>(c, depth, owner, sea_wonder, City{c, 0}) == 0 && terrain() == sea_terrain)
			return false;
		if (direct_at<has_ability>(c, depth, u, UnitType::sinks_in_ocean) &&
		    !direct_at<players::knows_tech_with_flags>(c, depth, owner, ocean_tech) && terrain() == ocean_terrain)
			return false;
		const int32_t territory = static_cast<uint8_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, x, y).addr, Tile::get_territory_slot));
		return territory <= 0 || territory == u.owner();
	};
	{
		int32_t best = 0, bx = -1, by = -1;
		for (int32_t k = 1; k < 0x31; ++k) {
			int32_t x, y;
			around(k, u.x(), u.y(), x, y);
			x &= 0xFFFF;
			y &= 0xFFFF;
			if (x >= map.width() || y >= map.height() || landmass_of(x, y) != landmass || !may_explore(x, y)) continue;
			int32_t score = 0;
			if (land && static_cast<uint8_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, x, y).addr, Tile::has_goody_hut_slot, {0})))
				score = 0x100;
			for (int32_t j = 1; j < 9; ++j) {
				int32_t nx, ny;
				around(j, x, y, nx, ny);
				if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
				if (land && static_cast<uint8_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, nx, ny).addr, Tile::has_goody_hut_slot, {0})))
					score += 0x20;
				if (!explored(nx, ny)) ++score;
			}
			if (score > 0) {
				score += direct_at<random::draw>(c, depth, the_game(c).random(), 4) & 0xFFFF;
				const auto terrain = [&] {
					return static_cast<int32_t>(virtual_at(c, depth, tile_there_unchecked(c, depth, x, y).addr, Tile::terrain_type_slot));
				};
				if (terrain() == hills) score += 1;
				if (terrain() == mountains) score += 2;
				if (static_cast<uint8_t>(method_at(c, depth, civ3_map_sea_direction, globals::map, {u32(x), u32(y), M32, 0, 0}))) score += 4;
				if (k < 9) score += 0x10;
				else if (k < 0x19) score += 8;
			}
			if (score <= best) continue;
			if (search(x, y, flags, length) <= 0) continue;
			if (turns_for(c, depth, u, static_cast<int32_t>(rc::rd32(c.mem, length))) > 1) continue;
			best = score;
			bx = x;
			by = y;
		}
		if (bx >= 0 && bx < map.width() && by >= 0 && by < map.height()) {
			if (const int32_t next = search(bx, by, flags | 0x100, 0)) return step_on(c, depth, u, next);
		}
	}
	int32_t best = most_points, bx = -1, by = -1;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
		const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
		if (landmass_of(x, y) != landmass || !may_explore(x, y)) continue;
		// An unexplored neighbour that a unit there would see.
		bool frontier = false;
		for (int32_t j = 1; j < 0x19; ++j) {
			direct_at<map::neighbor_offset>(c, depth, j, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
			const int32_t nx = wrapped(x + static_cast<int32_t>(rc::rd32(c.mem, dx)), map.width(), map.wrap_flags() & Map::wraps_x);
			const int32_t ny = wrapped(y + static_cast<int32_t>(rc::rd32(c.mem, dy)), map.height(), map.wrap_flags() & Map::wraps_y);
			if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height() || explored(nx, ny)) continue;
			if (tile_there_unchecked(c, depth, x, y).sight_mask() & (1u << j)) frontier = true;
		}
		if (!frontier) continue;
		if (search(x, y, flags, length) <= 0) continue;
		const auto got = static_cast<int32_t>(rc::rd32(c.mem, length));
		if (got >= best) continue;
		best = got;
		bx = x;
		by = y;
	}
	if (bx >= 0 && bx < map.width() && by >= 0 && by < map.height()) return step_on(c, depth, u, search(bx, by, flags | 0x100, 0));
	owner.unknown_1604()[u32(landmass)] |= 1;
	if (!land) {
		if (!direct_at<has_ability>(c, depth, u, UnitType::sinks_at_sea) || direct_at<players::knows_tech_with_flags>(c, depth, owner, sea_tech) ||
		    direct_at<players::count_wonders_with_flag>(c, depth, owner, sea_wonder, City{c, 0}) != 0)
			owner.unknown_1604()[u32(landmass)] |= 2;
		if (direct_at<has_ability>(c, depth, u, UnitType::sinks_in_ocean) && !direct_at<players::knows_tech_with_flags>(c, depth, owner, ocean_tech))
			return give_orders(c, depth, u, no_orders);
		owner.unknown_1604()[u32(landmass)] |= 4;
	}
	give_orders(c, depth, u, no_orders);
}

// The frame: the escorters' walk's cursor 4 below the entry esp. Slot 0x48:
// whether more than the escorts it wants (Unit::escorts_needed_slot) of its
// escorters but `other`, no farther from it than `other`, defend no worse
// than it (fighter::prefer_defender takes none of them for it), each by its
// defence, fortification bonus and hit points. The original inlines
// fortification_bonus but for an army's, and map_distance_x for the
// escorters.
bool has_strong_escorts(rc::Cpu& c, Unit u, Unit other) {
	constexpr uint32_t depth = 0x28;
	const uint32_t cursor = c.esp - 4;
	const Map map = the_map(c);
	const IdList units = the_unit_list(c);
	const auto wanted = static_cast<int32_t>(virtual_at(c, depth, u.addr, Unit::escorts_needed_slot));
	const auto spread = [](int32_t dx, int32_t dy) {
		const int32_t longer = dx > dy ? dx : dy, shorter = dx > dy ? dy : dx;
		return longer - ((dx + dy) / 2 - shorter + 1) / 2;
	};
	const auto magnitude = [](int32_t v) { return v < 0 ? -v : v; };
	const int32_t across = magnitude(direct_at<map::distance_x>(c, depth, map, u.x(), other.x()));
	const int32_t reach = spread(across, magnitude(direct_at<map::distance_y>(c, depth, map, u.y(), other.y())));
	const auto hit_points = [&](const Unit& e) {
		const int32_t v = minus(direct_at<max_hit_points>(c, depth, e), e.damage());
		return v < 0 ? 0 : v > most_points ? most_points : v;
	};
	const auto bonus_of = [&](const Unit& e) -> int32_t {
		if (const Unit army = direct_at<containing_army>(c, depth, e)) return direct_at<fortification_bonus>(c, depth, army);
		if (type_of(c, e.type()).unit_class() != UnitType::land) return 0;
		if (static_cast<uint8_t>(virtual_at(c, depth, direct_at<map::tile_at>(c, depth, e.x(), e.y()).addr, Tile::is_water_slot))) return 0;
		if (e.state() != fortified || direct_at<moves_left>(c, depth, e) <= 0) return 0;
		return Field<int32_t>(c.mem, globals::scenario_fortification_defence_bonus);
	};
	const auto strength = [&](const Unit& e, int32_t hp, int32_t bonus) {
		return static_cast<int32_t>(u32(direct_at<defence_strength>(c, depth, e)) * u32(bonus + 100) * u32(hp)) / 100;
	};
	int32_t strong = 0;
	for (int32_t id = direct_at<next_escorter>(c, depth, u, gaddr<int32_t>(cursor), true); id != -1;
	     id = direct_at<next_escorter>(c, depth, u, gaddr<int32_t>(cursor), false)) {
		const Unit e = find_unit(units, id);
		if (!e || e.addr == other.addr) continue;
		int32_t dx = magnitude(u.x() - e.x());
		if ((map.wrap_flags() & Map::wraps_x) && dx > map.width() / 2) dx = map.width() - dx;
		if (spread(magnitude(dx), magnitude(direct_at<map::distance_y>(c, depth, map, u.y(), e.y()))) > reach) continue;
		const int32_t their_hp = hit_points(e);
		const int32_t their_bonus = bonus_of(e);
		const int32_t own_hp = hit_points(u);
		const int32_t own = strength(u, own_hp, bonus_of(u));
		if (direct_at<fighter::prefer_defender>(c, depth, the_fighter(c), u, own, e, strength(e, their_hp, their_bonus), true)) continue;
		if (++strong > wanted) return true;
	}
	return false;
}

// The vtable's carrying out of its orders (slot 0x5c), by its state: a
// worker's job; the go-to (a person's in a network game until its moves
// run out or its orders change, its moves spent after 0x100 steps); the
// roads and railroads to a tile, a colony, the automations, the
// exploration (a person's in a network game as the go-to's, without the
// limit), the heal; the flight from an enemy near (C3X's 0x1c, else it
// fortifies, as it does with an escorter of its there) or 0x1d; the raid,
// the automatic bombardment, and the bombardment and the precision strike
// of their target where it still is one of a player at war or of nobody,
// else no orders; and none for 0x22. Whether it has no hit points left.
bool carry_out_orders(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x0c;
	const auto person_online = [&] { return multiplayer(c, depth) && human(c, u.owner()); };
	const int32_t state = u.state();
	if (state >= Unit::first_job && state <= Unit::last_job) {
		direct_at<work_simple_job>(c, depth, u, state - Unit::first_job);
	} else if (state == Unit::go_to) {
		if (person_online()) {
			if (moves_left_now(c, depth, u) != 0) {
				int32_t steps = 0;
				while (u.state() == Unit::go_to && steps < most_steps) {
					direct_at<units::go_to>(c, depth, u);
					++steps;
					if (moves_left_now(c, depth, u) == 0) break;
				}
				if (steps >= most_steps) u.moves_used() = direct_at<max_move_points>(c, depth, u);
			}
		} else {
			direct_at<units::go_to>(c, depth, u);
		}
	} else if (state == road_to || state == railroad_to) {
		direct_at<road_to_tile>(c, depth, u);
	} else if (state == Unit::colony) {
		direct_at<colony_turn>(c, depth, u);
	} else if (state == Unit::irrigate) {
		direct_at<auto_irrigate>(c, depth, u);
	} else if (state == Unit::trade_routes) {
		direct_at<auto_trade_routes>(c, depth, u);
	} else if (state == Unit::clear_forest) {
		direct_at<auto_clear_forest>(c, depth, u);
	} else if (state == Unit::clear_swamp) {
		direct_at<auto_clear_swamp>(c, depth, u);
	} else if (state == Unit::clear_pollution) {
		direct_at<auto_clear_pollution>(c, depth, u);
	} else if (state == Unit::city_tiles) {
		direct_at<auto_city_tiles>(c, depth, u);
	} else if (state == Unit::explore) {
		if (person_online()) {
			while (moves_left_now(c, depth, u) != 0 && u.state() == Unit::explore) direct_at<units::explore>(c, depth, u);
		} else {
			direct_at<units::explore>(c, depth, u);
		}
	} else if (state == Unit::heal) {
		direct_at<go_heal>(c, depth, u);
	} else if (state == Unit::fleeing) {
		bool flees = false;
		if (!static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::escorter_here_slot))) {
			const bool bold = direct_at<has_ability>(c, depth, u, 0x11) || (type_of(c, u.type()).ai_strategies() & (1u << 13));
			flees = static_cast<uint8_t>(method_at(c, depth, civ3_player_find_enemy_near, player_of(c, u.owner()).addr,
			                                       {u32(u.x()), u32(u.y()), 1, bold ? 0u : 1u, 0, 1, 0, 0x51, 0})) != 0;
		}
		if (flees) direct_at<flee>(c, depth, u);
		else give_orders(c, depth, u, fortified);
	} else if (state == fleeing_1d) {
		direct_at<flee>(c, depth, u);
	} else if (state == Unit::raiding) {
		direct_at<raid>(c, depth, u);
	} else if (state == Unit::auto_bombard) {
		direct_at<auto_bombard>(c, depth, u);
	} else if (state == Unit::auto_air_bombard || state == Unit::auto_precision_strike) {
		const int32_t holder = direct_at<map::holder_at>(c, depth, u.bombard_x(), u.bombard_y(), -1, true);
		const bool aimed = state == Unit::auto_air_bombard ? direct_at<check_bombard_target>(c, depth, u, u.bombard_x(), u.bombard_y())
		                                           : direct_at<check_precision_strike_target>(c, depth, u, u.bombard_x(), u.bombard_y());
		if (!aimed || (holder != -1 && !player_of(c, u.owner()).at_war()[u32(holder)])) give_orders(c, depth, u, no_orders);
		else if (state == Unit::auto_air_bombard) direct_at<bombard>(c, depth, u, u.bombard_x(), u.bombard_y());
		else direct_at<precision_strike>(c, depth, u, u.bombard_x(), u.bombard_y());
	} else if (state == Unit::exhausted) {
		give_orders(c, depth, u, no_orders);
	}
	return !alive_now(c, depth, u);
}

// The vtable's standing orders: its turn where its type's AI strategies
// have the pass's (pass 12 none of 9, 10 and 17, pass 13 one of them, pass
// 14 always).
void standing_orders(rc::Cpu& c, Unit u, int32_t pass) {
	static constexpr uint8_t strategy[12] = {16, 17, 15, 5, 11, 7, 6, 2, 8, 0, 1, 4};
	constexpr uint32_t naval = 1u << 9 | 1u << 10 | 1u << 17;
	if (u32(pass) > 14) return;
	const uint32_t s = type_of(c, u.type()).ai_strategies();
	const bool take = pass < 12 ? (s >> strategy[pass] & 1) != 0 : pass == 12 ? !(s & naval) : pass == 13 ? (s & naval) != 0 : true;
	if (take) u.call_virtual(c, Unit::take_turn_slot);
}

// The frame: the escorters' walks' cursors 8 and 4 below the entry esp. A
// unit of a group's go-to moves its group, from the unit it escorts at its
// head. Otherwise an AI's or an automated unit's orders 0x1d end, and a
// fortified unit or a sentry wakes outside a transport (an aircraft in one
// too); a unit with other orders gives its escorters their turns first.
// Then, for a person's unit at the head of its escorts, the visits of each
// tile this turn start with its own; and while it has moves and hit points
// left, its orders are carried out (or for one without, the AI's dispatch,
// but a person's moved by hand), its escorters take their turns, and it
// wakes on its third visit of a tile, the one it started on counted as one
// (its second for one moved by hand with no orders), for at most 0x101
// rounds (0x00467571) or five terraformers' turns.
void take_turn(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x1c;
	const uint32_t first_cursor = c.esp - 8, cursor = c.esp - 4;
	const IdList units = the_unit_list(c);
	if (u.group_move()) {
		if (multiplayer(c, depth) && moves_left_now(c, depth, u) == 0) return;
		if (multiplayer(c, depth)) {
			u.path_length() = 0;
			forget_search(c);
		}
		if (direct_at<escortee>(c, depth, u) == -1) return direct_at<group_turn>(c, depth, u);
		Unit head = find_unit(units, direct_at<escortee>(c, depth, u));
		while (direct_at<escortee>(c, depth, head) != -1) head = find_unit(units, direct_at<escortee>(c, depth, head));
		virtual_at(c, depth, head.addr, Unit::take_turn_slot);
		return;
	}
	if (!by_hand(c, u)) {
		const int32_t state = u.state();
		if (state == fleeing_1d ||
		    ((state == fortified || state == sentry) &&
		     (u.container() == -1 || type_of(c, u.type()).unit_class() == air)))
			give_orders(c, depth, u, no_orders);
	}
	if (u.state() != fortified && u.state() != sentry) {
		for (int32_t id = direct_at<next_escorter>(c, depth, u, gaddr<int32_t>(first_cursor), true); id != -1;
		     id = direct_at<next_escorter>(c, depth, u, gaddr<int32_t>(first_cursor), false))
			if (const Unit e = find_unit(units, id)) virtual_at(c, depth, e.addr, Unit::take_turn_slot);
	}
	int32_t last = -1;
	if (human(c, u.owner()) && direct_at<escortee>(c, depth, u) == -1) {
		last = tile_index(c, u);
		clear_visits(c, last);
	}
	u.path_length() = 0;
	int32_t terraformers = 0;
	for (int32_t steps = 0;;) {
		const int32_t state = u.state();
		if (state == fortified || state == sentry) return;
		const int32_t left = minus(direct_at<max_move_points>(c, depth, u), u.moves_used());
		if (left <= 0) return;
		if (!alive_now(c, depth, u)) return;
		if (multiplayer(c, depth) && !u.network_ready()) return;
		if (multiplayer(c, depth)) u.path_length() = 0;
		forget_search(c);
		if (u.state() == no_orders) {
			if (by_hand(c, u)) return;
			if (direct_at<ai_dispatch>(c, depth, u)) return;
			if (type_of(c, u.type()).ai_strategies() & (1u << terraform)) ++terraformers;
		} else if (static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::carry_out_orders_slot))) {
			return;
		}
		for (int32_t id = direct_at<next_escorter>(c, depth, u, gaddr<int32_t>(cursor), true); id != -1; id = direct_at<next_escorter>(c, depth, u, gaddr<int32_t>(cursor), false))
			if (const Unit e = find_unit(units, id)) virtual_at(c, depth, e.addr, Unit::take_turn_slot);
		if (last != -1) {
			const int32_t at = tile_index(c, u);
			if (at != last) {
				const int32_t visits = by_hand(c, u) && u.state() == no_orders ? 1 : 2;
				const TradeNet net(c, globals::trade_net);
				if (net.per_tile()[u32(at)] == visits) direct_at<wake>(c, depth, u);
				net.per_tile()[u32(at)] += 1;
				last = at;
			}
		}
		if (++steps > most_steps || terraformers > most_terraform) return;
	}
}

} // namespace civ3::units

CIV3_ADAPTER(unit_take_turn, civ3::units::take_turn);
CIV3_ADAPTER(unit_build_colony, civ3::units::build_colony);
CIV3_ADAPTER(unit_standing_orders, civ3::units::standing_orders);
CIV3_ADAPTER(unit_go_to, civ3::units::go_to);
CIV3_ADAPTER(unit_group_turn, civ3::units::group_turn);
CIV3_ADAPTER(unit_road_to_tile, civ3::units::road_to_tile);
CIV3_ADAPTER(unit_colony_turn, civ3::units::colony_turn);
CIV3_ADAPTER(unit_auto_irrigate, civ3::units::auto_irrigate);
CIV3_ADAPTER(unit_auto_trade_routes, civ3::units::auto_trade_routes);
CIV3_ADAPTER(unit_auto_clear_forest, civ3::units::auto_clear_forest);
CIV3_ADAPTER(unit_auto_clear_swamp, civ3::units::auto_clear_swamp);
CIV3_ADAPTER(unit_auto_clear_pollution, civ3::units::auto_clear_pollution);
CIV3_ADAPTER(unit_auto_city_tiles, civ3::units::auto_city_tiles);
CIV3_ADAPTER(unit_go_heal, civ3::units::go_heal);
CIV3_ADAPTER(unit_explore, civ3::units::explore);
CIV3_ADAPTER(unit_flee, civ3::units::flee);
CIV3_ADAPTER(unit_raid, civ3::units::raid);
CIV3_ADAPTER(unit_carry_out_orders, civ3::units::carry_out_orders);
CIV3_ADAPTER(unit_has_strong_escorts, civ3::units::has_strong_escorts);

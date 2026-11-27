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

#include "civ3/guest/bytes.h"
#include "civ3/ui/animator.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/map_queries.h"
#include "civ3/ui/main_screen.h"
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
constexpr uint32_t victory_location_victory = 0x2000, offence_strategy = 0, defence_strategy = 1;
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

UnitType type_of(int32_t type) { return civ3::the_scenario().unit_types()[u32(type)]; }
Player player_of(int32_t p) { return civ3::player(u32(p)); }
bool human(int32_t p) {
	return (civ3::the_game().human_players() &
	        bit(civ3::player(u32(p)).id())) != 0;
}
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
// Whether a person moves it by hand: a person's, not automated.
bool by_hand(const Unit& u) { return human(u.owner()) && !u.automated(); }
// Its moves and hit points left as clamp_int gives them, and as the
// original's inlined tests read them unclamped: none only at 0 or below.
int32_t moves_left_now(const Unit& u) {
	const int32_t v = minus(civ3::units::max_move_points(u), u.moves_used());
	return v < 0 ? 0 : v > most_points ? most_points : v;
}
bool alive_now(const Unit& u) {
	const int32_t v = minus(civ3::units::max_hit_points(u), u.damage());
	return v > 0;
}
void give_orders(const Unit& u, int32_t state) {
	civ3::units::set_state(u, state);
}
// A place across an edge of the map that wraps, once, as the original
// inlines it.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return v + size;
	return v >= size ? v - size : v;
}
// The tile's index of the unit's place, as the original inlines it.
int32_t tile_index(const Unit& u) {
	const Map map = civ3::the_map();
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there_unchecked(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::map::tile(map, index);
}
// The trade network's key of its last search forgotten, so that the next
// starts afresh.
void forget_search() {
	const TradeNet net = civ3::the_trade_net();
	net.key_unit() = 0;
	net.key_flags() = 0;
	net.key_x() = -1;
	net.key_y() = -1;
	net.key_player() = -1;
}
// Its visits of each tile this turn cleared, but one of its own.
void clear_visits(int32_t at) {
	const TradeNet net = civ3::the_trade_net();
	const uint32_t bytes = u32(int32_t{civ3::the_map().tile_count()}) * 4;
	civ3::Bytes(net.per_tile().get()).fill(0, bytes);
	net.per_tile()[u32(at)] += 1;
}
// Its next step of the go-to's path, else the path searched anew (of a
// person's unit moved by hand with flag 0x2000).
int32_t go_to_step(const Unit& u, uint32_t flags) {
	const auto step = static_cast<int8_t>(civ3::units::pop_next_move(u));
	if (step) return step;
	return civ3::trade_net::set_unit_path(civ3::the_trade_net(), u.x(), u.y(), u.goto_x(), u.goto_y(), u, u.owner(), flags, civ3::gaddr<int32_t>(nullptr));
}
uint32_t go_to_search(const Unit& u) { return go_to_flags | (by_hand(u) ? by_hand_flag : 0); }
bool can_do_job(const Unit& u, int32_t job, int32_t x, int32_t y) {
	return civ3::players::can_do_worker_job(player_of(u.owner()), job, x, y, false);
}
// The step its path or a search gave it (0 or less for none) taken; its
// orders cleared where there is none, or where it cannot take it and lives.
void step_on(const Unit& u, int32_t step) {
	if (step > 0) {
		if (static_cast<int32_t>(u.step(step, false)) == 0) return;
		if (!alive_now(u)) return;
	}
	give_orders(u, no_orders);
}
// The turns of a path of `length` moves, as the original inlines it: none
// for none, else those past its moves left this turn, rounded up, and one.
int32_t turns_for(const Unit& u, int32_t length) {
	if (length <= 0) return 0;
	const int32_t left = moves_left_now(u);
	const int32_t past = length - left + civ3::units::max_move_points(u) - 1;
	return past / civ3::units::max_move_points(u) + 1;
}
// Whether it holds a city, or in a game of victory locations one of them,
// with few units there: for a defender at most one defender, else at most
// two of defenders twice, artillery and attackers (count_at's filter 3 of
// 1, 4 and 0).
bool holding_place(const Unit& u, bool places) {
	using namespace civ3;
	if (!tile::has_city(tile_there_unchecked(u.x(), u.y())) &&
	    !(places && static_cast<uint8_t>(tile_there_unchecked(u.x(), u.y()).has_victory_location())))
		return false;
	if (type_of(u.type()).ai_strategies() & (1u << defence_strategy)) return units::count_at(u, 3, 1, -1, -1) <= 1;
	const int32_t defenders = units::count_at(u, 3, 1, -1, -1);
	const int32_t artillery = units::count_at(u, 3, 4, -1, -1);
	return static_cast<int32_t>(u32(artillery) + u32(defenders) * 2 + u32(units::count_at(u, 3, 0, -1, -1))) <= 2;
}
int32_t path_to(const Unit& u, int32_t x, int32_t y, uint32_t flags) {
	return civ3::trade_net::set_unit_path(civ3::the_trade_net(), u.x(), u.y(), x, y, u, u.owner(), flags, civ3::gaddr<int32_t>(nullptr));
}

} // namespace

namespace civ3::units {

// Its go-to's next step (Unit::step_slot), its orders cleared at the
// destination, or where it cannot step and lives.
void go_to(Unit u) {
	const int32_t step = go_to_step(u, go_to_search(u));
	if (step > 0) {
		if (static_cast<int32_t>(u.step(step, false)) == 0) {
			if (u.x() == u.goto_x() && u.y() == u.goto_y()) give_orders(u, no_orders);
			return;
		}
		if (!alive_now(u)) return;
	}
	give_orders(u, no_orders);
}

// The frame: the escorters' walk's cursor 4 below the entry esp. The group's
// go-to: its escorters (each the first of the one before) step after it
// while all of them have moves left, else spend their moves; one that
// cannot step leaves the group. It goes on until the group cannot move, or
// comes back to a tile it has already been on this turn; its orders are
// cleared at the destination or where it stops, but for a death.
void group_turn(Unit u) {
	civ3::storage_t<int32_t> cursor_storage{};
	const civ3::Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	const IdList units = the_unit_list();
	int32_t last = tile_index(u);
	clear_visits(last);
	u.path_length() = 0;
	bool any, again;
	for (;;) {
		forget_search();
		// Whether it and its escorters' chain all have moves left.
		bool moving = moves_left_now(u) > 0;
		any = moving;
		if (moving) {
			for (Unit e = u; has_escorters(e);) {
				e = find_unit(units, next_escorter(e, cursor.ptr(), true));
				moving = moves_left_now(e) > 0;
				if (!moving) break;
			}
			any = moving;
		}
		again = moving;
		int32_t step = go_to_step(u, go_to_search(u));
		if (step == 0) break;
		any = true;
		for (Unit e = u; e;) {
			Unit leaving{0};
			if (moving) {
				if (static_cast<int32_t>(e.step(step, false)) != 0) leaving = e;
			} else {
				e.moves_used() = max_move_points(e);
			}
			if (multiplayer() && !moving)
				net::send_unit_moved(the_mp_object(), e, e == u ? e.id() + moved_id_mark : 0);
			e = has_escorters(e) ? find_unit(units, next_escorter(e, cursor.ptr(), true)) : Unit{0};
			if (leaving) leave_group(leaving);
		}
		const int32_t at = tile_index(u);
		if (at != last) {
			const TradeNet net = civ3::the_trade_net();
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
	if (alive_now(u)) give_orders(u, no_orders);
}

// The roads and railroads to a tile: the road's job where its owner can
// build one there or it is its job, and for a railroad the railroad's; else
// a step toward the destination, its orders cleared where there is none or
// it cannot step and lives.
void road_to_tile(Unit u) {
	const auto can = [&](int32_t job) {
		return players::can_do_worker_job(player_of(u.owner()), job, u.x(), u.y(), false) ||
		       u.job() == job;
	};
	const int32_t state = u.state();
	if (state == road_to || state == railroad_to) {
		if (can(road_job)) return work_simple_job(u, road_job);
		if (state == railroad_to && can(railroad_job)) return work_simple_job(u, railroad_job);
	}
	const int32_t step = go_to_step(u, road_flags);
	if (step > 0) {
		if (static_cast<int32_t>(u.step(step, false)) == 0) return;
		if (!alive_now(u)) return;
	}
	give_orders(u, no_orders);
}

// (0x005b36e0) A colony of its owner's at its place (recomputed), the map
// redrawn where the unit shows on the main screen and the screen's player
// has explored its tile, and the unit gone.
void build_colony(Unit u) {
	civ3::buildings::add_colony(player(u32(u.owner())), u.x(), u.y(), -1, true);
	if (civ3::ui::main_screen_unit_on_screen(civ3::the_main_screen(), u, 0, 0)) {
		const Map map = the_map();
		const uint32_t index = (u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff;
		const Tile tile = map::tile(map, static_cast<int32_t>(index));
		const Player viewer = player(u32(civ3::the_main_screen().screen_player()));
		if (tile.explored() & (1u << (u32(viewer.id()) & 0x1f))) civ3::the_animator().map_redraw() = 1;
	}
	civ3::units::despawn(u, 0, true, false, false, false, false, false);
}

// A colony's site: its orders cleared where the map blocks a colony there;
// at the site, a computer's fortress where it may build one or it is its
// job, else the colony; on the way, a road or railroad where it may build
// one or it is its job, else a step. The original also tests the site for
// a barricade's job, behind a test of the place that its way there never
// passes (0x00462180, reached only where y is not the site's, asks that it
// is).
void colony_turn(Unit u) {
	if (civ3::map::colony_blocked(civ3::the_map(), u.goto_x(), u.goto_y(), u.owner()) != 0)
		return give_orders(u, no_orders);
	if (u.x() == u.goto_x() && u.y() == u.goto_y()) {
		if (!human(u.owner()) && (can_do_job(u, fortress_job, u.x(), u.y()) || u.job() == fortress_job))
			return work_simple_job(u, fortress_job);
		build_colony(u);
		return;
	}
	if (can_do_job(u, road_job, u.x(), u.y()) || u.job() == road_job)
		return work_simple_job(u, road_job);
	if (can_do_job(u, railroad_job, u.x(), u.y()) || u.job() == railroad_job)
		return work_simple_job(u, railroad_job);
	step_on(u, go_to_step(u, road_flags));
}

// The frame: a site's path length 4 below the entry esp. The irrigation of
// its city's tiles: none for a unit without a city, of a city that must
// build an improvement to grow, or without the tech of irrigating anywhere
// away from fresh water. Without a site on the map, the one of its landmass
// it may irrigate whose path from the city is the shortest, else none. Its
// irrigation where it may or it is its job, else a step: from the city to
// the site, from an irrigated tile or a city by fresh water to the city,
// else to the site.
void auto_irrigate(Unit u) {
	civ3::storage_t<int32_t> length_storage{};
	const civ3::Local<int32_t> length = civ3::local_view<int32_t>(length_storage);
	const auto landmass = int32_t{static_cast<int16_t>(map::tile_at(u.x(), u.y()).get_landmass())};
	const City city = find_city(the_city_list(), u.ai_city());
	if (!city || cities::requires_improvement_to_grow(city) != -1) return give_orders(u, no_orders);
	const int32_t cx = city.x(), cy = city.y();
	if (!players::knows_tech_with_flags(player_of(u.owner()), irrigates_anywhere) &&
	    !static_cast<uint8_t>(civ3::map::near_fresh_water(civ3::the_map(), cx, cy, true)))
		return give_orders(u, no_orders);
	const Map map = the_map();
	if (!map::in_bounds(map, u.goto_x(), u.goto_y())) {
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
			const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
			if (int32_t{static_cast<int16_t>(map::tile_at(x, y).get_landmass())} != landmass)
				continue;
			if (!can_do_job(u, irrigation_job, x, y)) continue;
			if (trade_net::set_unit_path(civ3::the_trade_net(), cx, cy, x, y, u, u.owner(), site_flags, length.ptr()) <= 0)
				continue;
			const int32_t got = length.get();
			if (got >= best) continue;
			best = got;
			bx = x;
			by = y;
		}
		if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return give_orders(u, no_orders);
		u.goto_x() = bx;
		u.goto_y() = by;
	}
	if (can_do_job(u, irrigation_job, u.x(), u.y()) || u.job() == irrigation_job)
		return work_simple_job(u, irrigation_job);
	auto step = static_cast<int32_t>(static_cast<int8_t>(pop_next_move(u)));
	if (step == 0) {
		bool to_city = false;
		if (u.x() != cx || u.y() != cy) {
			const Tile here = tile_there_unchecked(u.x(), u.y());
			to_city = static_cast<uint8_t>(here.has_irrigation(0)) ||
			          (tile::has_city(tile_there_unchecked(u.x(), u.y())) &&
			           static_cast<uint8_t>(civ3::map::near_fresh_water(civ3::the_map(), u.x(), u.y(), true)));
		}
		step = to_city ? path_to(u, cx, cy, to_city_flags) : path_to(u, u.goto_x(), u.goto_y(), to_site_flags);
	}
	step_on(u, step);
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
void auto_trade_routes(Unit u) {
	civ3::storage_t<int32_t> length_storage{};
	civ3::Local<int32_t> length = civ3::local_view<int32_t>(length_storage);
	const Map map = the_map();
	const TradeNet net = civ3::the_trade_net();
	const auto landmass = int32_t{static_cast<int16_t>(map::tile_at(u.x(), u.y()).get_landmass())};
	if (map::in_bounds(map, u.goto_x(), u.goto_y())) {
		if (can_do_job(u, road_job, u.x(), u.y()) || u.job() == road_job)
			return work_simple_job(u, road_job);
		if (can_do_job(u, railroad_job, u.x(), u.y()) || u.job() == railroad_job)
			return work_simple_job(u, railroad_job);
	}
	const City city = civ3::map::nearest_city(u.x(), u.y(), u.owner(), landmass, static_cast<int32_t>(M32), static_cast<int32_t>(M32), civ3::City(0));
	if (!city) return give_orders(u, no_orders);
	const int32_t cx = city.x(), cy = city.y();
	const auto connected = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(civ3::trade_net::tile_connected(net, city, x, y)) != 0;
	};
	const auto search = [&](int32_t x, int32_t y, int32_t tx, int32_t ty, uint32_t flags, gaddr<int32_t> out) {
		return trade_net::set_unit_path(net, x, y, tx, ty, u, u.owner(), flags, gaddr<int32_t>(out));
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
		return players::route_workers_to(player_of(u.owner()), x, y) == 0;
	};
	const auto resource_target = [&](bool unrouted) -> int32_t {
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
			const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
			if (int32_t{static_cast<int16_t>(map::tile_at(x, y).get_landmass())} != landmass)
				continue;
			if (static_cast<uint8_t>(tile_there_unchecked(x, y).get_territory()) !=
			    u.owner())
				continue;
			if (connected(x, y)) continue;
			const auto resource = civ3::tile::resource_visible_to(tile_there_unchecked(x, y), u.owner());
			if (resource == -1) continue;
			const biq::Resource good = civ3::the_scenario().resources()[u32(resource)];
			if (!civ3::biq::resource::is_tradable(good)) continue;
			if (unrouted && !no_worker_goes(x, y)) continue;
			if (search(cx, cy, x, y, route_flags, length.ptr()) <= 0) continue;
			int32_t got = length.get();
			if (!cities::has_resource(city, resource)) {
				got /= 2;
				length = got;
			}
			if (got >= best) continue;
			best = got;
			bx = x;
			by = y;
		}
		if (!map::in_bounds(map, bx, by)) return 0;
		return go(bx, by);
	};
	const auto city_target = [&](bool unrouted) -> int32_t {
		const IdList cities = the_city_list();
		int32_t best = most_points;
		City found{0};
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City other = find_city(cities, id);
			if (!other) continue;
			if (int32_t{static_cast<int16_t>(tile_there_unchecked(other.x(), other.y()).get_landmass())} != landmass)
				continue;
			if (other == city || int32_t{other.owner()} != u.owner()) continue;
			const int16_t here = tile_there_unchecked(cx, cy).connected_city()[u32(u.owner())];
			if (here == tile_there_unchecked(other.x(), other.y()).connected_city()[u32(u.owner())]) continue;
			if (unrouted && !no_worker_goes(other.x(), other.y())) continue;
			if (search(cx, cy, other.x(), other.y(), route_flags, length.ptr()) <= 0) continue;
			const int32_t got = length.get();
			if (got >= best) continue;
			best = got;
			found = other;
		}
		if (!found) return 0;
		return go(found.x(), found.y());
	};
	int32_t step = static_cast<int8_t>(pop_next_move(u));
	if (step == 0 && map::in_bounds(map, u.goto_x(), u.goto_y())) {
		const bool home = static_cast<uint8_t>(tile_there_unchecked(u.goto_x(), u.goto_y()).get_territory()) == u.owner();
		step = search(u.x(), u.y(), u.goto_x(), u.goto_y(), home ? home_flags : abroad_flags, 0);
	}
	if (step == 0) step = resource_target(true);
	if (step == 0) step = city_target(true);
	if (step == 0) step = resource_target(false);
	if (step == 0) step = city_target(false);
	step_on(u, step);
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
void auto_clear(Unit u, Kind kind, int32_t job) {
	civ3::storage_t<int32_t> length_storage{};
	civ3::Local<int32_t> length = civ3::local_view<int32_t>(length_storage);
	const Map map = the_map();
	const auto tile_of = [&](int32_t x, int32_t y) { return tile_there_unchecked(x, y); };
	const auto landmass = int32_t{static_cast<int16_t>(tile_of(u.x(), u.y()).get_landmass())};
	const auto owned = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(tile_of(x, y).get_territory()) == u.owner();
	};
	if (kind(tile_of(u.x(), u.y())) && owned(u.x(), u.y())) {
		u.goto_x() = -1;
		u.goto_y() = -1;
		return work_simple_job(u, job);
	}
	if (const int32_t step = static_cast<int8_t>(pop_next_move(u))) return step_on(u, step);
	const TradeNet net = civ3::the_trade_net();
	for (const bool few_workers : {true, false}) {
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
			const int32_t half = map.width() >> 1;
			const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
			const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
			if (int32_t{static_cast<int16_t>(tile_of(x, y).get_landmass())} != landmass) continue;
			if (!owned(x, y)) continue;
			if (few_workers && !(u.x() == x && u.y() == y) && !(u.goto_x() == x && u.goto_y() == y) &&
			    players::workers_at(player_of(u.owner()), x, y) > 1)
				continue;
			if (!kind(tile_of(x, y))) continue;
			if (trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), clear_flags, length.ptr()) <= 0)
				continue;
			const int32_t got = length.get() + 1;
			const int32_t units = map::count_units_at(x, y, 2, 0xc, -1, -1);
			const auto score = static_cast<int32_t>(u32(units + 1) * u32(got));
			length = score;
			if (score >= best) continue;
			best = score;
			bx = x;
			by = y;
		}
		if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) continue;
		u.goto_x() = bx;
		u.goto_y() = by;
		const int32_t step = path_to(u, bx, by, to_site_flags);
		if (step != 0) return step_on(u, step);
	}
	give_orders(u, no_orders);
}

// The clearing of a forest (terrain 7), a jungle or marsh (8 or 9) and
// pollution (the tile's has_pollution_or_craters of player 0), by the
// jobs 6, 7 and 8.
void auto_clear_forest(Unit u) {
	auto_clear(u, [](const Tile& t) { return t.terrain_type() == forest; }, clear_forest_job);
}
void auto_clear_swamp(Unit u) {
	auto_clear(u, [](const Tile& t) { return t.terrain_type() == jungle || t.terrain_type() == marsh; }, clear_swamp_job);
}
void auto_clear_pollution(Unit u) {
	auto_clear(u, [](const Tile& t) {
		           return static_cast<uint8_t>(t.has_pollution_or_craters(0)) != 0;
	           }, clear_pollution_job);
}

// The frame: the offsets 8 and 4 below the entry esp. The work of the tile
// of its city's area its city's AI wants worked (City::best_worker_tile_slot,
// exactly unless status bit 4 is set): there, the job of the state the
// city's AI gives (instruct_worker); else a step toward it. Its orders are
// cleared without a city or a tile on the map. The original passes the
// bool as its byte with the status's bits above it.
void auto_city_tiles(Unit u) {
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	const City city = find_city(the_city_list(), u.ai_city());
	if (!city) return give_orders(u, no_orders);
	const auto exact = [&] {
		const uint32_t shifted = u.status() >> 4;
		return (shifted & ~0xffu) | (~shifted & 1);
	};
	const auto slot = city.best_worker_tile(u, exact());
	if (slot == 0) return give_orders(u, no_orders);
	map::neighbor_offset(slot, dx.ptr(), dy.ptr());
	const Map map = the_map();
	const int32_t x = map::wrap_x(map, int32_t{city.x()} + dx.get());
	const int32_t y = map::wrap_y(map, int32_t{city.y()} + dy.get());
	if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) return give_orders(u, no_orders);
	if (u.x() == x && u.y() == y) {
		u.goto_x() = -1;
		u.goto_y() = -1;
		const auto state = city.instruct_worker(u.x(), u.y(), exact(), Unit::none());
		return work_simple_job(u, state - 2);
	}
	int32_t step = static_cast<int8_t>(pop_next_move(u));
	if (step == 0) {
		u.goto_x() = x;
		u.goto_y() = y;
		step = path_to(u, x, y, to_site_flags);
	}
	step_on(u, step);
}

// The frame: a path's length 0x18 below the entry esp, the neighbours'
// offsets 8 and 4. To heal (C3X's 0x1b): fortified where it can heal in a
// city; else its path's next step, else a path to a city of its owner it
// reaches in no more turns than its damage where an enemy is near or it
// has lost more than a hit point (else none), the shortest; else fortified
// where it can heal; else a path to the nearest place it can heal within
// 80 tiles, else on the map. Its orders are cleared where there is none.
void go_heal(Unit u) {
	civ3::storage_t<int32_t> length_storage{};
	const civ3::Local<int32_t> length = civ3::local_view<int32_t>(length_storage);
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	const Map map = the_map();
	const TradeNet net = civ3::the_trade_net();
	tile_there_unchecked(u.x(), u.y()).get_landmass();
	const auto heals = [&](int32_t x, int32_t y) { return can_heal_at(u, x, y); };
	if (heals(u.x(), u.y()) && tile::has_city(tile_there_unchecked(u.x(), u.y())))
		return give_orders(u, fortified);
	if (const int32_t step = static_cast<int8_t>(pop_next_move(u))) return step_on(u, step);
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, gaddr<int32_t> out) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), flags, gaddr<int32_t>(out));
	};
	const bool urgent = u.damage() > 1 ||
	                    static_cast<uint8_t>(civ3::players::find_enemy_near(player_of(u.owner()), u32(u.x()), u32(u.y()), true, true, false, true, true, static_cast<int32_t>(enemy_near_flags), nullptr));
	{
		const IdList cities = the_city_list();
		int32_t best = most_points;
		City found{0};
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city = find_city(cities, id);
			if (!city || int32_t{city.owner()} != u.owner()) continue;
			if (search(city.x(), city.y(), heal_flags, length.ptr()) <= 0) continue;
			const int32_t limit = urgent ? u.damage() : 0;
			const int32_t got = length.get();
			if (turns_for(u, got) > limit || got >= best) continue;
			best = got;
			found = city;
		}
		if (found) {
			if (const int32_t step = search(found.x(), found.y(), to_nearest_flags, 0)) return step_on(u, step);
		}
	}
	if (heals(u.x(), u.y())) return give_orders(u, fortified);
	// The nearest place it heals: around it, then anywhere.
	const auto go_best = [&](auto each) {
		int32_t best = most_points, bx = -1, by = -1;
		each([&](int32_t x, int32_t y) {
			if (!heals(x, y) || search(x, y, heal_flags, length.ptr()) <= 0) return;
			const int32_t got = length.get();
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
			map::neighbor_offset(k, dx.ptr(), dy.ptr());
			const int32_t x = wrapped(u.x() + dx.get(), map.width(), map.wrap_flags() & Map::wraps_x) & 0xFFFF;
			const int32_t y = wrapped(u.y() + dy.get(), map.height(), map.wrap_flags() & Map::wraps_y) & 0xFFFF;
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
	step_on(u, step);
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
void flee(Unit u) {
	civ3::storage_t<int32_t> length_storage{};
	const civ3::Local<int32_t> length = civ3::local_view<int32_t>(length_storage);
	const Map map = the_map();
	const TradeNet net = civ3::the_trade_net();
	const auto in_city = [&] { return tile::has_city(tile_there_unchecked(u.x(), u.y())); };
	if (in_city() && (defence_strength(u) > 0 || count_at(u, 6, -1, 0, -1) > 0))
		return give_orders(u, fortified);
	if (const int32_t step = static_cast<int8_t>(pop_next_move(u))) return step_on(u, step);
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, gaddr<int32_t> out) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), flags, gaddr<int32_t>(out));
	};
	// The shortest path to one of its owner's cities (defended, where asked;
	// within a turn, where asked), and the step of its path searched again.
	const auto go_city = [&](bool defended, uint32_t flags, bool within_turn) -> int32_t {
		const IdList cities = the_city_list();
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City city = find_city(cities, id);
			if (!city || int32_t{city.owner()} != u.owner()) continue;
			if (defended && defence_strength(u) == 0 &&
			    map::count_units_at(city.x(), city.y(), 6, -1, 0, -1) == 0)
				continue;
			if (search(city.x(), city.y(), flags, length.ptr()) <= 0) continue;
			const int32_t got = length.get();
			if (within_turn && turns_for(u, got) > 1) continue;
			if (got >= best) continue;
			best = got;
			bx = city.x();
			by = city.y();
		}
		// The first search asks map::in_bounds, the others inline its test.
		if (within_turn ? !map::in_bounds(map, bx, by)
		                : bx < 0 || bx >= map.width() || by < 0 || by >= map.height())
			return 0;
		return search(bx, by, flags | 0x100, 0);
	};
	int32_t step = go_city(true, 0x201, true);
	if (step == 0) step = go_city(true, 0x801, false);
	if (step == 0) step = go_city(true, 0x201, false);
	if (step == 0) {
		if (in_city()) return give_orders(u, fortified);
		step = go_city(false, 0x801, false);
		if (step == 0) step = go_city(false, 0x201, false);
	}
	step_on(u, step);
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
void raid(Unit u) {
	civ3::storage_t<int32_t> length_storage{};
	civ3::Local<int32_t> length = civ3::local_view<int32_t>(length_storage);
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	const Map map = the_map();
	const TradeNet net = civ3::the_trade_net();
	const auto landmass_of = [&](int32_t x, int32_t y) {
		return int32_t{static_cast<int16_t>(tile_there_unchecked(x, y).get_landmass())};
	};
	const int32_t landmass = landmass_of(u.x(), u.y());
	if (const int32_t step = static_cast<int8_t>(pop_next_move(u))) return step_on(u, step);
	const bool places = (the_game().flags() & victory_location_victory) != 0;
	if (holding_place(u, places)) return give_orders(u, no_orders);
	if (const int32_t step = ai_seek_city(u, 0u, 1)) return step_on(u, step);
	if (places) {
		if (const int32_t step = ai_seek_victory_location(u, 0u, 1)) return step_on(u, step);
	}
	if (const int32_t step = seek_colony(u, 0u, 1)) return step_on(u, step);
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, gaddr<int32_t> out) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), flags, gaddr<int32_t>(out));
	};
	const auto enemy = [&](int32_t player, bool by_contact) {
		return u.is_enemy_of_player(player, by_contact) != 0;
	};
	for (int32_t k = 1; k < 0x51; ++k) {
		map::neighbor_offset(k, dx.ptr(), dy.ptr());
		const int32_t x = map::wrap_x(map, u.x() + dx.get()) & 0xFFFF;
		const int32_t y = map::wrap_y(map, u.y() + dy.get()) & 0xFFFF;
		if (x >= map.width() || y >= map.height()) continue;
		if (landmass_of(x, y) != landmass) continue;
		const int32_t holder = map::holder_at(x, y, u.owner(), true);
		if (holder == -1 || !enemy(holder, false)) continue;
		if (fighter::eval_tile_vulnerability(the_fighter(), u, x, y) != 0x400) continue;
		if (search(x, y, raid_flags, length.ptr()) <= 0) continue;
		if (turns_for(u, length.get()) > 1) continue;
		if (const int32_t step = search(x, y, raid_flags | 0x100, 0)) return step_on(u, step);
		break;
	}
	int32_t best = most_points, bx = -1, by = -1;
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const int32_t half = map.width() >> 1;
		const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
		const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
		if (landmass_of(x, y) != landmass) continue;
		const Tile tile = tile_there_unchecked(x, y);
		int32_t holder = static_cast<uint8_t>(tile.get_territory());
		if (holder == 0) {
			if (!tile::has_colony(tile_there_unchecked(x, y))) continue;
			holder = map::building_owner_at(x, y);
		}
		if (holder == -1 || !enemy(holder, true)) continue;
		const auto resource = civ3::tile::resource_visible_to(tile_there_unchecked(x, y), holder);
		if (resource == -1) continue;
		if (resource != civ3::tile::resource_visible_to(tile_there_unchecked(x, y), u.owner()))
			continue;
		const biq::Resource good = civ3::the_scenario().resources()[u32(resource)];
		if (!civ3::biq::resource::is_tradable(good)) continue;
		if (tile_there_unchecked(x, y).connected_city()[u32(holder)] == -1) continue;
		const int32_t occupier = map::combat_occupier_at(x, y, u.owner(), true);
		if (occupier != -1 && occupier != u.owner()) continue;
		if (u.x() == x && u.y() == y) {
			bx = x;
			by = y;
			break;
		}
		if (search(x, y, raid_flags, length.ptr()) <= 0) continue;
		int32_t got = length.get();
		if (civ3::biq::resource::is_luxury(civ3::the_scenario().resources()[u32(resource)])) {
			got = static_cast<int32_t>(u32(got) * 4);
			length = got;
		}
		if (got >= best) continue;
		best = got;
		bx = x;
		by = y;
	}
	if (bx < 0 || bx >= map.width() || by < 0 || by >= map.height()) return give_orders(u, no_orders);
	if (u.x() == bx && u.y() == by) {
		if ((type_of(u.type()).actions()[UnitType::special_actions] & pillage_action) &&
		    can_pillage(u, u.x(), u.y()) && ai_pillage_value(u, u.x(), u.y()) > 0) {
			set_escortee(u, -1);
			return attack_tile(u, u.x(), u.y(), false);
		}
		return give_orders(u, no_orders);
	}
	const int32_t hp = minus(max_hit_points(u), u.damage());
	if (hp <= 1) return give_orders(u, no_orders);
	step_on(u, search(bx, by, raid_flags | 0x100, 0));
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
void explore(Unit u) {
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	civ3::storage_t<int32_t> length_storage{};
	const civ3::Local<int32_t> length = civ3::local_view<int32_t>(length_storage);
	const Map map = the_map();
	const TradeNet net = civ3::the_trade_net();
	const UnitType type = type_of(u.type());
	const Player owner = player_of(u.owner());
	const auto landmass_of = [&](int32_t x, int32_t y) {
		return int32_t{static_cast<int16_t>(tile_there_unchecked(x, y).get_landmass())};
	};
	int32_t landmass;
	const City port = type.unit_class() == UnitType::sea ? map::city_at(u.x(), u.y()) : City{0};
	if (port) landmass = cities::largest_adjacent_sea(port);
	else landmass = landmass_of(u.x(), u.y());
	const bool person = human(u.owner());
	const uint32_t s = type.ai_strategies();
	if (!person && (s & (1u << offence_strategy | 1u << defence_strategy)) && (owner.unknown_1600()[u32(landmass)] & 3))
		return give_orders(u, no_orders);
	const bool fearless = has_ability(u, 0x11);
	if (static_cast<uint8_t>(civ3::players::find_enemy_near(owner, u32(u.x()), u32(u.y()), false, (static_cast<uint8_t>(fearless ? 0u : 1u) != 0), false, false, static_cast<bool>(person), 9, nullptr)))
		return give_orders(u, no_orders);
	if (u.damage() > 0) {
		if (can_heal_at(u, u.x(), u.y())) return skip_turn(u);
		if (!person) return give_orders(u, no_orders);
	}
	int32_t step = static_cast<int8_t>(pop_next_move(u));
	const bool attacker = !person && attack_strength(u) > 0 && type.unit_class() == UnitType::land;
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, gaddr<int32_t> out) {
		return trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), flags, gaddr<int32_t>(out));
	};
	const auto explored = [&](int32_t x, int32_t y) {
		return (tile_there_unchecked(x, y).explored() & bit(owner.id())) != 0;
	};
	const auto around = [&](int32_t k, int32_t from_x, int32_t from_y, int32_t& x, int32_t& y) {
		map::neighbor_offset(k, dx.ptr(), dy.ptr());
		x = map::wrap_x(map, from_x + dx.get());
		y = map::wrap_y(map, from_y + dy.get());
	};
	if (attacker && step == 0) {
		const bool places = (the_game().flags() & victory_location_victory) != 0;
		if (defence_strength(u) > 0 && holding_place(u, places)) return give_orders(u, no_orders);
		if (places) step = ai_seek_victory_location(u, 0u, 0x12);
		if (step == 0) step = ai_seek_city(u, 0u, 0xc);
		if (step == 0) step = seek_colony(u, 0u, 6);
		if (step == 0 && (s & (1u << offence_strategy | 1u << defence_strategy)) && seek_escortee(u, 0xd, 0u, 0u, 0u))
			return;
		// An attack within a turn.
		for (int32_t k = 1; step == 0 && k < 0x51; ++k) {
			int32_t x, y;
			around(k, u.x(), u.y(), x, y);
			x &= 0xFFFF;
			y &= 0xFFFF;
			if (x >= map.width() || y >= map.height() || landmass_of(x, y) != landmass) continue;
			const int32_t holder = map::holder_at(x, y, u.owner(), true);
			if (holder == -1 || !static_cast<uint8_t>(u.is_enemy_of_player(holder, false)))
				continue;
			if (fighter::eval_tile_vulnerability(the_fighter(), u, x, y) != 0x400) continue;
			if (search(x, y, raid_flags, length.ptr()) <= 0) continue;
			if (turns_for(u, length.get()) > 1) continue;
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
				if (!static_cast<uint8_t>(tile_there_unchecked(x, y).has_camp(0))) continue;
				const int32_t value = fighter::eval_tile_vulnerability(the_fighter(), u, x, y);
				const biq::Civilization civ =
				    civ3::the_scenario().civilizations()[u32(owner.race())];
				const auto aggression = civ.effective_aggression();
				if (value < static_cast<int32_t>(u32(aggression) * 8 + 0x100) || value <= best) continue;
				if (search(x, y, camp_flags, length.ptr()) <= 0) continue;
				if (turns_for(u, length.get()) > 4) continue;
				best = value;
				bx = x;
				by = y;
			}
			if (bx >= 0 && bx < map.width() && by >= 0 && by < map.height()) step = search(bx, by, camp_flags | 0x100, 0);
		}
	}
	if (step != 0) return step_on(u, step);
	const bool land = type.unit_class() == UnitType::land;
	const uint32_t flags = land ? explore_land_flags : explore_flags;
	// A tile it may explore from: explored, of nobody, its type may enter
	// it, in its owner's territory or none's.
	const auto may_explore = [&](int32_t x, int32_t y) {
		if (map::holder_at(x, y, -1, true) != -1 || !explored(x, y)) return false;
		const auto terrain = [&] {
			return static_cast<int32_t>(tile_there_unchecked(x, y).terrain_type());
		};
		if (has_ability(u, UnitType::sinks_at_sea) && !players::knows_tech_with_flags(owner, sea_tech) &&
		    players::count_wonders_with_flag(owner, sea_wonder, City{0}) == 0 && terrain() == sea_terrain)
			return false;
		if (has_ability(u, UnitType::sinks_in_ocean) &&
		    !players::knows_tech_with_flags(owner, ocean_tech) && terrain() == ocean_terrain)
			return false;
		const int32_t territory = static_cast<uint8_t>(tile_there_unchecked(x, y).get_territory());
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
			if (land && static_cast<uint8_t>(tile_there_unchecked(x, y).has_goody_hut(0)))
				score = 0x100;
			for (int32_t j = 1; j < 9; ++j) {
				int32_t nx, ny;
				around(j, x, y, nx, ny);
				if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
				if (land && static_cast<uint8_t>(tile_there_unchecked(nx, ny).has_goody_hut(0)))
					score += 0x20;
				if (!explored(nx, ny)) ++score;
			}
			if (score > 0) {
				score += random::draw(the_game().random(), 4) & 0xFFFF;
				const auto terrain = [&] {
					return static_cast<int32_t>(tile_there_unchecked(x, y).terrain_type());
				};
				if (terrain() == hills) score += 1;
				if (terrain() == mountains) score += 2;
				if (civ3::map::sea_direction(civ3::the_map(), x, y, static_cast<int32_t>(M32), nullptr, nullptr)) score += 4;
				if (k < 9) score += 0x10;
				else if (k < 0x19) score += 8;
			}
			if (score <= best) continue;
			if (search(x, y, flags, length.ptr()) <= 0) continue;
			if (turns_for(u, length.get()) > 1) continue;
			best = score;
			bx = x;
			by = y;
		}
		if (bx >= 0 && bx < map.width() && by >= 0 && by < map.height()) {
			if (const int32_t next = search(bx, by, flags | 0x100, 0)) return step_on(u, next);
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
			map::neighbor_offset(j, dx.ptr(), dy.ptr());
			const int32_t nx = wrapped(x + dx.get(), map.width(), map.wrap_flags() & Map::wraps_x);
			const int32_t ny = wrapped(y + dy.get(), map.height(), map.wrap_flags() & Map::wraps_y);
			if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height() || explored(nx, ny)) continue;
			if (tile_there_unchecked(x, y).sight_mask() & (1u << j)) frontier = true;
		}
		if (!frontier) continue;
		if (search(x, y, flags, length.ptr()) <= 0) continue;
		const int32_t got = length.get();
		if (got >= best) continue;
		best = got;
		bx = x;
		by = y;
	}
	if (bx >= 0 && bx < map.width() && by >= 0 && by < map.height()) return step_on(u, search(bx, by, flags | 0x100, 0));
	owner.unknown_1604()[u32(landmass)] |= 1;
	if (!land) {
		if (!has_ability(u, UnitType::sinks_at_sea) || players::knows_tech_with_flags(owner, sea_tech) ||
		    players::count_wonders_with_flag(owner, sea_wonder, City{0}) != 0)
			owner.unknown_1604()[u32(landmass)] |= 2;
		if (has_ability(u, UnitType::sinks_in_ocean) && !players::knows_tech_with_flags(owner, ocean_tech))
			return give_orders(u, no_orders);
		owner.unknown_1604()[u32(landmass)] |= 4;
	}
	give_orders(u, no_orders);
}

// The frame: the escorters' walk's cursor 4 below the entry esp. Slot 0x48:
// whether more than the escorts it wants (Unit::escorts_needed_slot) of its
// escorters but `other`, no farther from it than `other`, defend no worse
// than it (fighter::prefer_defender takes none of them for it), each by its
// defence, fortification bonus and hit points. The original inlines
// fortification_bonus but for an army's, and map_distance_x for the
// escorters.
bool has_strong_escorts(Unit u, Unit other) {
	civ3::storage_t<int32_t> cursor_storage{};
	const civ3::Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	const Map map = the_map();
	const IdList units = the_unit_list();
	const auto wanted = static_cast<int32_t>(u.escorts_needed());
	const auto spread = [](int32_t dx, int32_t dy) {
		const int32_t longer = dx > dy ? dx : dy, shorter = dx > dy ? dy : dx;
		return longer - ((dx + dy) / 2 - shorter + 1) / 2;
	};
	const auto magnitude = [](int32_t v) { return v < 0 ? -v : v; };
	const int32_t across = magnitude(map::distance_x(map, u.x(), other.x()));
	const int32_t reach = spread(across, magnitude(map::distance_y(map, u.y(), other.y())));
	const auto hit_points = [&](const Unit& e) {
		const int32_t v = minus(max_hit_points(e), e.damage());
		return v < 0 ? 0 : v > most_points ? most_points : v;
	};
	const auto bonus_of = [&](const Unit& e) -> int32_t {
		if (const Unit army = containing_army(e)) return fortification_bonus(army);
		if (type_of(e.type()).unit_class() != UnitType::land) return 0;
		if (static_cast<uint8_t>(map::tile_at(e.x(), e.y()).is_water())) return 0;
		if (e.state() != fortified || moves_left(e) <= 0) return 0;
		return civ3::the_scenario().rules().fortification_defence_bonus();
	};
	const auto strength = [&](const Unit& e, int32_t hp, int32_t bonus) {
		return static_cast<int32_t>(u32(defence_strength(e)) * u32(bonus + 100) * u32(hp)) / 100;
	};
	int32_t strong = 0;
	for (int32_t id = next_escorter(u, cursor.ptr(), true); id != -1;
	     id = next_escorter(u, cursor.ptr(), false)) {
		const Unit e = find_unit(units, id);
		if (!e || e == other) continue;
		int32_t dx = magnitude(u.x() - e.x());
		if ((map.wrap_flags() & Map::wraps_x) && dx > map.width() / 2) dx = map.width() - dx;
		if (spread(magnitude(dx), magnitude(map::distance_y(map, u.y(), e.y()))) > reach) continue;
		const int32_t their_hp = hit_points(e);
		const int32_t their_bonus = bonus_of(e);
		const int32_t own_hp = hit_points(u);
		const int32_t own = strength(u, own_hp, bonus_of(u));
		if (fighter::prefer_defender(the_fighter(), u, own, e, strength(e, their_hp, their_bonus), true)) continue;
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
bool carry_out_orders(Unit u) {
	const auto person_online = [&] { return multiplayer() && human(u.owner()); };
	const int32_t state = u.state();
	if (state >= Unit::first_job && state <= Unit::last_job) {
		work_simple_job(u, state - Unit::first_job);
	} else if (state == Unit::go_to) {
		if (person_online()) {
			if (moves_left_now(u) != 0) {
				int32_t steps = 0;
				while (u.state() == Unit::go_to && steps < most_steps) {
					units::go_to(u);
					++steps;
					if (moves_left_now(u) == 0) break;
				}
				if (steps >= most_steps) u.moves_used() = max_move_points(u);
			}
		} else {
			units::go_to(u);
		}
	} else if (state == road_to || state == railroad_to) {
		road_to_tile(u);
	} else if (state == Unit::colony) {
		colony_turn(u);
	} else if (state == Unit::irrigate) {
		auto_irrigate(u);
	} else if (state == Unit::trade_routes) {
		auto_trade_routes(u);
	} else if (state == Unit::clear_forest) {
		auto_clear_forest(u);
	} else if (state == Unit::clear_swamp) {
		auto_clear_swamp(u);
	} else if (state == Unit::clear_pollution) {
		auto_clear_pollution(u);
	} else if (state == Unit::city_tiles) {
		auto_city_tiles(u);
	} else if (state == Unit::explore) {
		if (person_online()) {
			while (moves_left_now(u) != 0 && u.state() == Unit::explore) units::explore(u);
		} else {
			units::explore(u);
		}
	} else if (state == Unit::heal) {
		go_heal(u);
	} else if (state == Unit::fleeing) {
		bool flees = false;
		if (!static_cast<uint8_t>(u.escorter_here())) {
			const bool bold = has_ability(u, 0x11) || (type_of(u.type()).ai_strategies() & (1u << 13));
			flees = static_cast<uint8_t>(civ3::players::find_enemy_near(player_of(u.owner()), u32(u.x()), u32(u.y()), true, (static_cast<uint8_t>(bold ? 0u : 1u) != 0), false, true, false, 0x51, nullptr)) != 0;
		}
		if (flees) flee(u);
		else give_orders(u, fortified);
	} else if (state == fleeing_1d) {
		flee(u);
	} else if (state == Unit::raiding) {
		raid(u);
	} else if (state == Unit::auto_bombard) {
		auto_bombard(u);
	} else if (state == Unit::auto_air_bombard || state == Unit::auto_precision_strike) {
		const int32_t holder = map::holder_at(u.bombard_x(), u.bombard_y(), -1, true);
		const bool aimed = state == Unit::auto_air_bombard ? check_bombard_target(u, u.bombard_x(), u.bombard_y())
		                                           : check_precision_strike_target(u, u.bombard_x(), u.bombard_y());
		if (!aimed || (holder != -1 && !player_of(u.owner()).at_war()[u32(holder)])) give_orders(u, no_orders);
		else if (state == Unit::auto_air_bombard) bombard(u, u.bombard_x(), u.bombard_y());
		else precision_strike(u, u.bombard_x(), u.bombard_y());
	} else if (state == Unit::exhausted) {
		give_orders(u, no_orders);
	}
	return !alive_now(u);
}

// The vtable's standing orders: its turn where its type's AI strategies
// have the pass's (pass 12 none of 9, 10 and 17, pass 13 one of them, pass
// 14 always).
void standing_orders(Unit u, int32_t pass) {
	static constexpr uint8_t strategy[12] = {16, 17, 15, 5, 11, 7, 6, 2, 8, 0, 1, 4};
	constexpr uint32_t naval = 1u << 9 | 1u << 10 | 1u << 17;
	if (u32(pass) > 14) return;
	const uint32_t s = type_of(u.type()).ai_strategies();
	const bool take = pass < 12 ? (s >> strategy[pass] & 1) != 0 : pass == 12 ? !(s & naval) : pass == 13 ? (s & naval) != 0 : true;
	if (take) u.take_turn();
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
void take_turn(Unit u) {
	civ3::storage_t<int32_t> first_cursor_storage{};
	const civ3::Local<int32_t> first_cursor = civ3::local_view<int32_t>(first_cursor_storage);
	civ3::storage_t<int32_t> cursor_storage{};
	const civ3::Local<int32_t> cursor = civ3::local_view<int32_t>(cursor_storage);
	const IdList units = the_unit_list();
	if (u.group_move()) {
		if (multiplayer() && moves_left_now(u) == 0) return;
		if (multiplayer()) {
			u.path_length() = 0;
			forget_search();
		}
		if (escortee(u) == -1) return group_turn(u);
		Unit head = find_unit(units, escortee(u));
		while (escortee(head) != -1) head = find_unit(units, escortee(head));
		head.take_turn();
		return;
	}
	if (!by_hand(u)) {
		const int32_t state = u.state();
		if (state == fleeing_1d ||
		    ((state == fortified || state == sentry) &&
		     (u.container() == -1 || type_of(u.type()).unit_class() == air)))
			give_orders(u, no_orders);
	}
	if (u.state() != fortified && u.state() != sentry) {
		for (int32_t id = next_escorter(u, first_cursor.ptr(), true); id != -1;
		     id = next_escorter(u, first_cursor.ptr(), false))
			if (const Unit e = find_unit(units, id)) e.take_turn();
	}
	int32_t last = -1;
	if (human(u.owner()) && escortee(u) == -1) {
		last = tile_index(u);
		clear_visits(last);
	}
	u.path_length() = 0;
	int32_t terraformers = 0;
	for (int32_t steps = 0;;) {
		const int32_t state = u.state();
		if (state == fortified || state == sentry) return;
		const int32_t left = minus(max_move_points(u), u.moves_used());
		if (left <= 0) return;
		if (!alive_now(u)) return;
		if (multiplayer() && !u.network_ready()) return;
		if (multiplayer()) u.path_length() = 0;
		forget_search();
		if (u.state() == no_orders) {
			if (by_hand(u)) return;
			if (ai_dispatch(u)) return;
			if (type_of(u.type()).ai_strategies() & (1u << terraform)) ++terraformers;
		} else if (static_cast<uint8_t>(u.carry_out_orders())) {
			return;
		}
		for (int32_t id = next_escorter(u, cursor.ptr(), true); id != -1; id = next_escorter(u, cursor.ptr(), false))
			if (const Unit e = find_unit(units, id)) e.take_turn();
		if (last != -1) {
			const int32_t at = tile_index(u);
			if (at != last) {
				const int32_t visits = by_hand(u) && u.state() == no_orders ? 1 : 2;
				const TradeNet net = civ3::the_trade_net();
				if (net.per_tile()[u32(at)] == visits) wake(u);
				net.per_tile()[u32(at)] += 1;
				last = at;
			}
		}
		if (++steps > most_steps || terraformers > most_terraform) return;
	}
}

} // namespace civ3::units


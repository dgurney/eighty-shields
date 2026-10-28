// The workers' automation (docs/re/units.md, "The terraformers"; #215): the
// city's choice of a worker's job on a tile (its slot 0x3c) and of the tile
// to work (slot 0x40), whether irrigating a tile pays more than mining it
// and whether changing its terrain pays, the player's counts of workers
// bound for a tile, and the terraformers' move function (strategy bit 12),
// which the AI's workers and a person's automated ones go through. The
// code is the same in both releases but for the compilers' arrangement of
// registers and GOG's frame of the terraformers, whose path length lies
// elsewhere.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. The offsets that neighbor_offset
// gives and the length that the path search gives stay at the original's
// places below the entry esp, and the calls go below them.

#include "civ3/crt/runtime.h"
#include "civ3/game/ai.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

#include <climits>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(player_find_enemy_near);
CIV3_RECOMPILED(find_nearest_city);
CIV3_RECOMPILED(map_neighbor_index);
CIV3_RECOMPILED(map_near_fresh_water);
CIV3_RECOMPILED(map_food_yield_at);
CIV3_RECOMPILED(map_shield_yield_at);
CIV3_RECOMPILED(map_commerce_yield_at);
CIV3_RECOMPILED(map_colony_blocked);
CIV3_RECOMPILED(tile_base_food);
CIV3_RECOMPILED(tile_base_shields);
CIV3_RECOMPILED(tile_base_commerce);
CIV3_RECOMPILED(tile_mining_bonus);
CIV3_RECOMPILED(tile_road_bonus);
CIV3_RECOMPILED(tile_resource_visible_to);
CIV3_RECOMPILED(resource_is_tradable);
CIV3_RECOMPILED(resource_is_strategic);
CIV3_RECOMPILED(trade_net_tile_connected);
CIV3_RECOMPILED(city_reaches_capital);
CIV3_RECOMPILED(unit_set_escortee);
CIV3_RECOMPILED(unit_can_build_road_to_tile);
CIV3_RECOMPILED(unit_skip_turn);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::TradeNet;
using civ3::Unit;
using civ3::gaddr;
using rc::Cpu;
namespace biq = civ3::biq;
namespace globals = civ3::globals;

constexpr uint32_t player_size = sizeof(Player::Layout);
// The worker jobs (biq::WorkerJob, the TFRM records): mine, irrigate,
// fortress [guess], road, railroad, clean pollution, airfield [guess:
// radar tower or airfield], and a unit's state for a job, its job plus 2.
enum Job : int32_t {
	job_mine = 0, job_irrigate = 1, job_fortress = 2, job_road = 3, job_railroad = 4, job_clean = 8,
	job_airfield = 10, job_barricade = 12
};
constexpr int32_t job_state(int32_t job) { return job + 2; }
// The unit's states that the terraformers set (Unit::State): fortified,
// on the go-to, building a road or railroad to its target, a road to a
// resource, irrigation toward fresh water [guess], waiting in the city
// [guess], and waiting.
enum State : int32_t {
	state_fortify = 1, state_goto = 0x10, state_road_to = 0x11, state_railroad_to = 0x12, state_road_to_strategic = 0x13,
	state_irrigate_to = 0x14, state_stay = 0x18, state_wait = 0x1d
};
// The worker actions (PRTO actions[2]) by which a unit may do a job, as
// the city's instruction asks for them.
constexpr uint32_t can_road = 1u << 2, can_railroad = 1u << 3, can_mine = 1u << 5, can_irrigate = 1u << 6,
                   can_jungle = 1u << 7, can_forest = 1u << 8, can_clean = 1u << 10, can_airfield = 1u << 14,
                   can_barricade = 1u << 16;
// The terrains whose change of terrain needs can_jungle (7) and can_forest
// (8 and 9) [guess: the TERR records' jungle, forest and marsh].
constexpr int32_t terrain_jungle = 7, terrain_forest = 8, terrain_marsh = 9;
// Plains, whose pine forests (feature 16) give a shield [guess].
constexpr int32_t terrain_plains = 2;
// The city's area: its 21 tiles, by map_neighbor_index.
constexpr int32_t area = 21;
// The flags of the enemy scan of the workers.
constexpr uint32_t scan_worker = 0x31;
// The unit's ability against which the scan counts enemies near
// [guess: a defensive one].
constexpr uint32_t ability_scan = 0x11;
// The flag of a tech under which irrigation needs no fresh water
// [guess: Electricity's], and that of the city's food surplus below which
// its workers irrigate toward water.
constexpr uint32_t tech_flag_irrigation = 2;
constexpr int32_t food_surplus_low = 2;
// The path search's flags (trade_net::set_unit_path): to go, to measure a
// road, to measure a route along roads.
constexpr uint32_t path_go = 1, path_road = 0x21, path_route = 0x41;
// The status bit of an automated worker's that it may change terrain
// [guess: the person's "don't change terrain"].
constexpr uint32_t status_keep_terrain = 1u << 4;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
template <class T> Field<T> others(const Cpu& c, uint32_t global, int32_t q, uint32_t offset = 0) {
	return {c.mem, global + u32(q) * player_size + offset};
}
bool human_id(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
bool human(const Cpu& c, int32_t q) { return human_id(c, others<int32_t>(c, globals::players_id, q)); }
Player player_at(int32_t q, const Cpu& c) { return {c.mem, globals::players + u32(q) * player_size}; }
int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(times(map.width() >> 1, y)) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
biq::Terrain terrain(const Cpu& c, int32_t t) { return Ptr<biq::Terrain>(c.mem, globals::scenario_terrains)[u32(t)]; }
biq::Resource good(const Cpu& c, int32_t g) { return Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(g)]; }
biq::UnitType type_of(const Cpu& c, int32_t t) { return Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(t)]; }
bool in_map(const Map map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return plus(v, size);
	if (v >= size) return v - size;
	return v;
}
// The value the original pushes for a worker's freedom to change terrain:
// the unit's status shifted right by 4 with its low byte 1 where bit 4 is
// clear, else 0; its callees test the low byte.
uint32_t terrain_flag(Unit u) {
	const uint32_t s = u.status() >> 4;
	return (s & 0xFFFFFF00u) | ((~s) & 1);
}
int32_t terrain_kind(Cpu& c, Tile t) { return static_cast<int32_t>(t.call_virtual(c, Tile::terrain_type)); }

} // namespace

namespace civ3::cities {

// Whether changing a tile's terrain from `kind` to `to` pays: with `exact`,
// where what the tile yields after it (the new terrain's food, shields,
// commerce, its best of irrigation and mining and its road, and a plains'
// pine forest) beats what it yields now (as the tile's methods give it),
// or equals it with more food and irrigation; else where it doubles it.
bool terraform_pays(Cpu& c, City, int32_t x, int32_t y, int32_t kind, int32_t to, bool exact) {
	const Map map = the_map(c);
	const int32_t index = index_of(map, x, y);
	const auto tile = [&] { return direct<map::tile>(c, map, index); };
	const Tile t = tile();
	int32_t forest = kind == terrain_plains && static_cast<uint8_t>(tile().call_virtual(c, Tile::has_feature_16)) ? 1 : 0;
	const int32_t mining = static_cast<int32_t>(call_method(c, civ3_tile_mining_bonus, t.addr));
	int32_t best;
	if (direct<tile::irrigation_bonus>(c, t) > mining) best = direct<tile::irrigation_bonus>(c, t);
	else best = static_cast<int32_t>(call_method(c, civ3_tile_mining_bonus, t.addr));
	int32_t now = static_cast<int32_t>(call_method(c, civ3_tile_road_bonus, t.addr));
	now = plus(now, static_cast<int32_t>(call_method(c, civ3_tile_base_commerce, t.addr)));
	int32_t sum = plus(static_cast<int32_t>(call_method(c, civ3_tile_base_shields, t.addr)), best);
	sum = plus(sum, now);
	now = plus(plus(static_cast<int32_t>(call_method(c, civ3_tile_base_food, t.addr)), sum), forest);
	forest = to == terrain_plains && static_cast<uint8_t>(tile().call_virtual(c, Tile::has_feature_16)) ? 1 : 0;
	const biq::Terrain r = terrain(c, to);
	const int32_t irrigation = r.irrigation_bonus();
	const int32_t better = irrigation > r.mining_bonus() ? irrigation : r.mining_bonus();
	const int32_t after = plus(plus(plus(plus(plus(r.commerce(), r.shields()), r.road_bonus()), r.food()), better), forest);
	if (!exact) return after >= times(now, 2);
	if (after > now) return true;
	if (after != now) return false;
	const biq::Terrain was = terrain(c, kind);
	return plus(r.food(), irrigation) > plus(was.food(), was.irrigation_bonus());
}

// Whether irrigating (x, y) pays more than mining it, for the city's
// owner: the irrigation's and mining's food and shields (times the
// executable's 4.0, on the x87), a tile it may not irrigate counting none;
// where they are equal, by its mine or irrigation, the government's tile
// penalty, the food that a citizen eats and the tile's diagonal neighbours,
// whose own choice on a tile of even y it asks again. `kind` is not read.
bool prefers_irrigation(Cpu& c, City city, int32_t x, int32_t y, int32_t kind, uint32_t exact) {
	(void)kind;
	const Map map = the_map(c);
	const Tile t = direct<map::tile>(c, map, index_of(map, x, y));
	rc::fpush(c, static_cast<double>(direct<tile::irrigation_bonus>(c, t)));
	rc::farith(c, 0, rc::ldf32(c.mem, globals::float_4_irrigation), '*', false);
	int32_t irrigation = static_cast<int32_t>(direct<crt::_ftol>(c));
	int32_t food_extra = irrigation;
	const uint8_t owner = city.owner();
	if (!static_cast<uint8_t>(t.call_virtual(c, Tile::has_irrigation, {0})) &&
	    !direct<players::can_do_worker_job>(c, player_at(owner, c), job_irrigate, x, y, false))
		food_extra = 0, irrigation = 0;
	rc::fpush(c, static_cast<double>(static_cast<int32_t>(call_method(c, civ3_tile_mining_bonus, t.addr))));
	rc::farith(c, 0, rc::ldf32(c.mem, globals::float_4_mining), '*', false);
	const int32_t mining = static_cast<int32_t>(direct<crt::_ftol>(c));
	if (irrigation <= 0) return false;
	if (irrigation > mining) return true;
	if (irrigation != mining) return false;
	if (static_cast<uint8_t>(t.call_virtual(c, Tile::has_mine, {0}))) return false;
	if (static_cast<uint8_t>(t.call_virtual(c, Tile::has_irrigation, {0}))) return true;
	const int32_t resource = static_cast<int32_t>(t.call_virtual(c, Tile::get_resource));
	int32_t food = static_cast<int32_t>(call_method(c, civ3_tile_base_food, t.addr));
	if (resource != -1) food = plus(food, good(c, resource).food());
	int32_t shields = static_cast<int32_t>(call_method(c, civ3_tile_base_shields, t.addr));
	if (resource != -1) shields = plus(shields, good(c, resource).shields());
	if (terrain_kind(c, direct<map::tile>(c, map, index_of(map, x, y))) == terrain_plains &&
	    static_cast<uint8_t>(direct<map::tile>(c, map, index_of(map, x, y)).call_virtual(c, Tile::has_feature_16)))
		++shields;
	const int32_t government = others<int32_t>(c, globals::players_government, int32_t{city.owner()});
	if (Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(government)].tile_penalty() != 0 && food <= 2 &&
	    plus(food, food_extra) > 2) {
		if (shields > 2) return false;
		if (plus(shields, mining) <= 2) return false;
	}
	const int32_t eaten = Field<int32_t>(c.mem, globals::scenario_food_per_citizen);
	if (food > eaten) return false;
	if (food < eaten) return true;
	if (shields > 1 || (y & 1)) return true;
	int32_t agree = 0;
	const bool wraps_x = map.wrap_flags() & Map::wraps_x, wraps_y = map.wrap_flags() & Map::wraps_y;
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t nx = wrapped(plus(Field<int32_t>(c.mem, globals::diagonal_dx + 4 * k), x), map.width(), wraps_x);
		const int32_t ny = wrapped(plus(Field<int32_t>(c.mem, globals::diagonal_dy + 4 * k), y), map.height(), wraps_y);
		if (!in_map(map, nx, ny)) continue;
		int32_t there = terrain_kind(c, direct<map::tile>(c, map, index_of(map, nx, ny)));
		const int32_t to = static_cast<int32_t>(direct<map::tile>(c, map, index_of(map, nx, ny)).call_virtual(c, Tile::terrain_rule_70));
		if (to != -1 && direct<terraform_pays>(c, city, nx, ny, there, to, static_cast<uint8_t>(exact) != 0)) there = to;
		if (direct<prefers_irrigation>(c, city, nx, ny, there, exact)) ++agree;
	}
	return agree < 3;
}

// The job a worker should do on (x, y) in the city's area, as the unit's
// state (job + 2), or 0 for none: by the unit's type's worker actions (all
// for no unit), an AI's airfield [guess], the pollution's clean-up, a
// change of terrain that pays, a road, a railroad, and irrigation or a mine
// by prefers_irrigation, a draw of 1 in 3 where it can do either and has
// neither.
int32_t instruct_worker(Cpu& c, City city, int32_t x, int32_t y, uint32_t exact, Unit unit) {
	const uint32_t actions = unit ? type_of(c, unit.type()).actions()[2] : ~0u;
	const auto can = [&](uint32_t a) { return (actions & a) != 0; };
	const Map map = the_map(c);
	const auto tile = [&] { return direct<map::tile>(c, map, index_of(map, x, y)); };
	if (static_cast<uint8_t>(tile().call_virtual(c, Tile::is_water))) return 0;
	if (direct<tile::has_city>(c, tile())) return 0;
	if (static_cast<int32_t>(call_method(c, civ3_map_neighbor_index, globals::map,
	                                {u32(int32_t{city.x()}), u32(int32_t{city.y()}), u32(x), u32(y), u32(area)})) == -1)
		return 0;
	if (static_cast<uint8_t>(tile().call_virtual(c, Tile::get_territory)) != city.owner()) return 0;
	const int32_t owner = city.owner();
	const auto job = [&](int32_t j) { return direct<players::can_do_worker_job>(c, player_at(int32_t{city.owner()}, c), j, x, y, false); };
	if (!human(c, owner) && can(can_airfield)) {
		bool skip = false;
		if (owner >= 0 && owner < 32 &&
		    (direct<map::tile>(c, map, index_of(map, int32_t{city.x()}, int32_t{city.y()})).radar_cover() & bit(owner)))
			skip = true;
		else if (static_cast<uint8_t>(tile().call_virtual(c, Tile::has_building)))
			skip = true;
		else if (int32_t o = city.owner(); o >= 0 && o < 32 && (tile().radar_cover() & bit(o)))
			skip = true;
		if (!skip && job(job_airfield)) return job_state(job_airfield);
	}
	if (can(can_clean) && static_cast<uint8_t>(tile().call_virtual(c, Tile::has_pollution_or_craters, {0})) && job(job_clean))
		return job_state(job_clean);
	const int32_t kind = terrain_kind(c, tile());
	const int32_t to = static_cast<int32_t>(tile().call_virtual(c, Tile::terrain_rule_70));
	if (to != -1 && direct<terraform_pays>(c, city, x, y, kind, to, static_cast<uint8_t>(exact) != 0)) {
		bool may;
		if (kind == terrain_jungle) may = can(can_jungle);
		else if (kind >= terrain_forest && kind <= terrain_marsh) may = can(can_forest);
		else may = !unit;
		const int32_t change = terrain(c, kind).worker_job();
		if (job(change) && may) return job_state(change);
	}
	if (job(job_road) && can(can_road)) return job_state(job_road);
	if (job(job_railroad) && can(can_railroad)) return job_state(job_railroad);
	const Tile t = tile();
	const bool irrigable = job(job_irrigate) && can(can_irrigate);
	const bool minable = job(job_mine) && can(can_mine);
	const bool irrigated = static_cast<uint8_t>(t.call_virtual(c, Tile::has_irrigation, {0})) != 0;
	const bool mined = static_cast<uint8_t>(t.call_virtual(c, Tile::has_mine, {0})) != 0;
	// Without `exact` it leaves a tile irrigated or mined as it is.
	if (!static_cast<uint8_t>(exact) && (irrigated || mined)) return 0;
	if ((irrigable || irrigated) && (minable || mined)) {
		if (direct<prefers_irrigation>(c, city, x, y, kind, exact)) return irrigated ? 0 : job_state(job_irrigate);
		return mined ? 0 : job_state(job_mine);
	}
	const int32_t draw = direct<random::draw>(c, the_game(c).random(), 3) & 0xFFFF;
	if (irrigable) {
		if ((draw & 1) || !minable) return job_state(job_irrigate);
		return job_state(job_mine);
	}
	return minable ? job_state(job_mine) : 0;
}

// The tile of the city's area (its index 1 to 20) that a worker should go
// to, or 0: one with a job (instruct_worker) that no more than one other
// worker of the owner works or is bound for and no enemy is near, the
// first with pollution at once, else the best by its irrigation, mining
// and road (map's values of them) and, for an airfield, the defence its
// terrain gives over the radar towers near it; irrigation away from fresh
// water counts twice where the owner may irrigate so.
int32_t best_worker_tile(Cpu& c, City city, Unit unit, uint32_t exact) {
	constexpr uint32_t depth = 0x5c;
	const gaddr<int32_t> dx(c.esp - 0x3c), dy(c.esp - 0x38);
	const Map map = the_map(c);
	const int32_t owner = city.owner();
	direct_at<map::tile>(c, depth, map, index_of(map, int32_t{city.x()}, int32_t{city.y()})).call_virtual(c, Tile::get_landmass);
	int32_t best = 0, choice = 0;
	for (int32_t i = 1; i < area; ++i) {
		direct_at<map::neighbor_offset>(c, depth, i, dx, dy);
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{city.x()}, Field<int32_t>(c.mem, dx.addr)));
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{city.y()}, Field<int32_t>(c.mem, dy.addr)));
		const Player p = player_at(int32_t{city.owner()}, c);
		if (unit && !(unit.x() == x && unit.y() == y) && !(unit.goto_x() == x && unit.goto_y() == y) &&
		    direct_at<players::workers_at>(c, depth, p, x, y) > 1)
			continue;
		if (static_cast<uint8_t>(method_at(c, depth, civ3_player_find_enemy_near, player_at(int32_t{city.owner()}, c).addr,
		                                   {u32(x), u32(y), 1, 1, 0, 1, 0, scan_worker, 0})))
			continue;
		const int32_t job = static_cast<int32_t>(virtual_at(c, depth, city.addr, City::instruct_worker, {u32(x), u32(y), exact, unit.addr}));
		if (job == 0) continue;
		if (job == job_state(job_clean)) return i;
		const int32_t index = index_of(map, x, y);
		int32_t kind = terrain_kind(c, direct_at<map::tile>(c, depth, map, index));
		const int32_t to = static_cast<int32_t>(direct_at<map::tile>(c, depth, map, index).call_virtual(c, Tile::terrain_rule_70));
		if (to != -1 && direct_at<terraform_pays>(c, depth, city, x, y, kind, to, static_cast<uint8_t>(exact) != 0)) kind = to;
		const bool irrigate = direct_at<prefers_irrigation>(c, depth, city, x, y, kind, exact);
		const bool mine = !irrigate && static_cast<int32_t>(method_at(c, depth, civ3_tile_mining_bonus, direct_at<map::tile>(c, depth, map, index).addr)) > 0;
		int32_t v = 0;
		if (job == job_state(job_airfield)) {
			int32_t defence = plus(terrain(c, kind).defence_bonus(), 1000);
			if (static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index).call_virtual(c, Tile::has_river)))
				defence = plus(defence, Field<int32_t>(c.mem, globals::scenario_river_defence_bonus));
			int32_t radars = 1;
			const bool wraps_x = map.wrap_flags() & Map::wraps_x, wraps_y = map.wrap_flags() & Map::wraps_y;
			for (int32_t k = 0; k < 0x51; ++k) {
				direct_at<map::neighbor_offset>(c, depth, k, dx, dy);
				const int32_t rx = wrapped(plus(x, Field<int32_t>(c.mem, dx.addr)), map.width(), wraps_x);
				const int32_t ry = wrapped(plus(y, Field<int32_t>(c.mem, dy.addr)), map.height(), wraps_y);
				if (!in_map(map, rx, ry)) continue;
				const Tile r = direct_at<map::tile>(c, depth, map, index_of(map, rx, ry));
				if (!static_cast<uint8_t>(r.call_virtual(c, Tile::has_radar, {0}))) continue;
				if (static_cast<int32_t>(direct_at<map::tile>(c, depth, map, index_of(map, rx, ry)).call_virtual(c, Tile::building_owner)) !=
				    int32_t{city.owner()})
					continue;
				radars = plus(radars, k < 0x31 ? 4 : 1);
			}
			v = quotient(c, defence, radars, "city_best_worker_tile");
		}
		const auto weighted = [&](rc::HostFn fn, bool which, uint32_t first, uint32_t second, int32_t base) {
			rc::fpush(c, static_cast<double>(static_cast<int32_t>(method_at(c, depth, fn, globals::map,
			                                                              {u32(x), u32(y), u32(kind), u32(owner), which ? 1u : 0u, city.addr}))));
			rc::farith(c, 0, rc::ldf32(c.mem, first), '*', false);
			if (second) rc::farith(c, 0, rc::ldf32(c.mem, second), '*', false);
			rc::farith(c, 0, static_cast<double>(base), '+', false);
			return static_cast<int32_t>(direct<crt::_ftol>(c));
		};
		v = weighted(civ3_map_food_yield_at, irrigate, globals::float_4_irrigation, globals::float_1_4, v);
		v = weighted(civ3_map_shield_yield_at, mine, globals::float_4_mining, globals::float_1_1, v);
		v = weighted(civ3_map_commerce_yield_at, true, globals::float_1_commerce, 0, v);
		if (irrigate && !static_cast<uint8_t>(method_at(c, depth, civ3_map_near_fresh_water, globals::map,
		                                                {u32(int32_t{city.x()}), u32(int32_t{city.y()}), 1}))) {
			if (static_cast<uint8_t>(method_at(c, depth, civ3_map_near_fresh_water, globals::map, {u32(x), u32(y), 1})) ||
			    direct_at<players::knows_tech_with_flags>(c, depth, player_at(int32_t{city.owner()}, c), tech_flag_irrigation))
				v = plus(v, v);
		}
		if (v > best) best = v, choice = i;
	}
	return choice;
}

} // namespace civ3::cities

namespace civ3::players {

// Its terraformers on (x, y) or bound for it by the go-to (states 0x10 and
// 0x16 to 0x19).
int32_t workers_at(Cpu& c, Player p, int32_t x, int32_t y) {
	const IdList list = the_unit_list(c);
	int32_t n = 0;
	for (int32_t i = 0; i <= list.last(); ++i) {
		const Unit u{c.mem, list.object(i)};
		if (!u || u.owner() != p.id() || !(type_of(c, u.type()).ai_strategies() & (1u << 12))) continue;
		const int32_t s = u.state();
		if ((u.x() == x && u.y() == y) ||
		    ((s == state_goto || s == 0x16 || s == 0x17 || s == 0x18 || s == 0x19) && u.goto_x() == x && u.goto_y() == y))
			++n;
	}
	return n;
}

// Its terraformers, or units of worker action 2 [guess: road], building a
// route to (x, y) (states 0x11 to 0x13 and 0x15).
int32_t route_workers_to(Cpu& c, Player p, int32_t x, int32_t y) {
	const IdList list = the_unit_list(c);
	int32_t n = 0;
	for (int32_t i = 0; i <= list.last(); ++i) {
		const Unit u{c.mem, list.object(i)};
		if (!u || u.owner() != p.id()) continue;
		const biq::UnitType t = type_of(c, u.type());
		if (!(t.ai_strategies() & (1u << 12)) && !(t.actions()[2] & can_road)) continue;
		const int32_t s = u.state();
		if ((s == state_road_to || s == state_railroad_to || s == state_road_to_strategic || s == 0x15) &&
		    u.goto_x() == x && u.goto_y() == y)
			++n;
	}
	return n;
}

// Its terraformers building a road or railroad (states 0x11, 0x12, 0x15)
// to a city of `owner` on the landmass.
int32_t route_workers_to_city_on(Cpu& c, Player p, uint32_t owner, int32_t landmass) {
	const IdList list = the_unit_list(c);
	const Map map = the_map(c);
	int32_t n = 0;
	for (int32_t i = 0; i <= list.last(); ++i) {
		const Unit u{c.mem, list.object(i)};
		if (!u || u.owner() != p.id() || !(type_of(c, u.type()).ai_strategies() & (1u << 12))) continue;
		const int32_t s = u.state();
		if (s != state_road_to && s != state_railroad_to && s != 0x15) continue;
		const City city = direct<map::city_at>(c, u.goto_x(), u.goto_y());
		if (!city || u32(city.owner()) != owner) continue;
		if (int32_t{direct<map::tile>(c, map, index_of(map, int32_t{city.x()}, int32_t{city.y()})).landmass_of(c)} == landmass) ++n;
	}
	return n;
}

} // namespace civ3::players

namespace civ3::units {

// The terraformers' move function (strategy bit 12), for the AI's workers
// and a person's automated ones. Its city is its `ai_city`, or the nearest
// of its owner's on its landmass. In turn it tries: to flee an enemy near
// (or, an AI's far from its cities, to disband); a road from its city to a
// tradable resource the city lacks in the city's reach; to irrigate toward
// water for a starving city [guess]; to stay where the city's slot 0x30
// says so; the city's best tile (slot 0x40), unless the city cannot work it
// yet; a road to a tradable resource anywhere on the landmass; a road to
// another of its owner's cities, then to a foreign city of a player at
// peace whose capital is not connected; the best tile of another city of
// its owner short of workers; for an AI with more cities on the landmass, a
// road to a strategic resource; its city's best tile again; for an AI, an
// airfield [guess] on the best defended tile with the fewest radar towers
// near; a road to a tradable resource; staying; a barricade [guess] where
// the land has feature 23 and units; a road or railroad on any tile; and
// last to go to its city and join it (an AI's), or to fortify.
void ai_move_terraformer(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x54;
	const gaddr<int32_t> dx(c.esp - 0x18), dy(c.esp - 0x14), length(c.esp - off(0x34, 0x3c));
	const Map map = the_map(c);
	const TradeNet net(c, globals::trade_net);
	const int32_t owner = u.owner();
	const Player p = player_at(owner, c);
	const int16_t home = direct_at<map::tile_at>(c, depth, u.x(), u.y()).landmass_of(c);
	const auto escortee_none = [&] { method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u}); };
	const auto state = [&](int32_t s) { direct_at<set_state>(c, depth, u, s); };
	const auto orders = [&] { return static_cast<uint8_t>(virtual_at(c, depth, u.addr, Unit::carry_out_orders)) != 0; };
	const auto path = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t flags, gaddr<int32_t> len) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, x0, y0, x1, y1, u, owner, flags, len);
	};
	const auto from_unit = [&](int32_t x1, int32_t y1, uint32_t flags, gaddr<int32_t> len) {
		return path(u.x(), u.y(), x1, y1, flags, len);
	};
	const auto at = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto tile = [&](int32_t x, int32_t y) { return direct_at<map::tile>(c, depth, map, index_of(map, x, y)); };
	const auto territory = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(tile(x, y).call_virtual(c, Tile::get_territory)) == u32(u.owner());
	};
	const auto go_to = [&](int32_t x, int32_t y) {
		escortee_none();
		state(state_goto);
		u.goto_x() = x, u.goto_y() = y;
	};
	const auto job_tech = [&](int32_t job) {
		return direct_at<players::has_tech>(c, depth, p, Ptr<biq::WorkerJob>(c.mem, globals::scenario_worker_jobs)[u32(job)].required_tech());
	};
	const auto job_resources = [&](int32_t job, int32_t x, int32_t y) {
		return direct_at<players::has_resources_for_job>(c, depth, p, job, x, y);
	};
	const auto job_here = [&](int32_t job, int32_t x, int32_t y) {
		return direct_at<players::can_do_worker_job>(c, depth, p, job, x, y, false);
	};
	const auto connected = [&](City city, int32_t x, int32_t y) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_trade_net_tile_connected, globals::trade_net,
		                                      {city.addr, u32(x), u32(y)})) != 0;
	};
	const auto neighbour = [&](int32_t n, int32_t x, int32_t y, int32_t& nx, int32_t& ny) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		nx = wrapped(plus(Field<int32_t>(c.mem, dx.addr), x), map.width(), map.wrap_flags() & Map::wraps_x);
		ny = wrapped(plus(Field<int32_t>(c.mem, dy.addr), y), map.height(), map.wrap_flags() & Map::wraps_y);
	};
	const auto visible_resource = [&](int32_t x, int32_t y) {
		return static_cast<int32_t>(method_at(c, depth, civ3_tile_resource_visible_to, tile(x, y).addr, {u32(u.owner())}));
	};
	const auto resource_is = [&](rc::HostFn fn, int32_t r) {
		return static_cast<uint8_t>(method_at(c, depth, fn, good(c, r).addr)) != 0;
	};
	const auto may_road = [&](City city, bool rail_too) {
		const int32_t cx = city.x(), cy = city.y();
		if (job_tech(job_road) && job_resources(job_road, cx, cy)) return true;
		return rail_too && job_tech(job_railroad) && job_resources(job_railroad, cx, cy);
	};
	const auto rail_or_road = [&](City city) {
		return job_tech(job_railroad) && job_resources(job_railroad, int32_t{city.x()}, int32_t{city.y()}) ? state_railroad_to : state_road_to;
	};
	// A scan of the map's tiles of its landmass.
	const auto each_tile = [&](auto&& visit) {
		const int32_t count = static_cast<uint16_t>(map.tile_count());
		for (int32_t i = 0; i < count; ++i) {
			const int32_t half = map.width() >> 1;
			if (half == 0) divide_error(c, "unit_ai_move_terraformer");
			const int32_t y = static_cast<int32_t>(static_cast<int64_t>(i) / half);
			const int32_t x = static_cast<int32_t>((static_cast<int64_t>(i) % half) * 2 + (y & 1));
			if (tile(x, y).landmass_of(c) != home) continue;
			if (visit(x, y)) break;
		}
	};

	// An enemy near: an AI's worker outside its territory, far from its
	// cities, disbands; else it waits and fortifies.
	// The original pushes its `sete cl` over what has_ability left in the
	// rest of ecx, which the scan does not read.
	const bool defends = direct_at<has_ability>(c, depth, u, ability_scan);
	const uint32_t without = defends ? 0u : 1u;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_player_find_enemy_near, p.addr,
	                                   {u32(u.x()), u32(u.y()), 1, without, 0, 1, 0, scan_worker, 0}))) {
		if (!human(c, owner) && !territory(u.x(), u.y())) {
			call_at(c, depth, civ3_find_nearest_city, {u32(u.x()), u32(u.y()), u32(u.owner()), u32(int32_t{home}), ~0u, ~0u, 0});
			const int32_t reach = u.race() != others<int32_t>(c, globals::players_race, u.owner()) ? 4 : 6;
			if (Field<int32_t>(c.mem, globals::nearest_city_steps) > reach) {
				direct_at<disband>(c, depth, u);
				return;
			}
		}
		method_at(c, depth, civ3_unit_set_escortee, u.addr, {~0u});
		state(state_wait);
		if (orders() || u.state() != 0) {
			u.ai_city() = -1;
			return;
		}
		u.ai_city() = -1;
		escortee_none();
		state(state_fortify);
		return;
	}
	City city{c.mem, the_city_list(c).object(u.ai_city())};
	if (!city) {
		city = City{c.mem, call_at(c, depth, civ3_find_nearest_city, {u32(u.x()), u32(u.y()), u32(u.owner()), u32(int32_t{home}), ~0u, ~0u, 0})};
		if (!city) {
			u.ai_city() = -1;
			if (human(c, owner) || others<int32_t>(c, globals::players_city_count, u.owner()) < 1) {
				u.ai_city() = -1;
				escortee_none();
				state(state_fortify);
				return;
			}
			direct_at<disband>(c, depth, u);
			return;
		}
	}
	const auto cx = [&] { return int32_t{city.x()}; };
	const auto cy = [&] { return int32_t{city.y()}; };
	int32_t best = 9999, bx = -1, by = -1;

	// A road from the city to a tradable resource it lacks in its reach.
	const auto reach = [&] {
		const int32_t side = plus(times(city.unknown_5c(), 2), 1);
		return times(side, side);
	};
	for (int32_t i = 1; i < reach(); ++i) {
		direct_at<map::neighbor_offset>(c, depth, i, dx, dy);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{city.x()}, Field<int32_t>(c.mem, dx.addr)));
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{city.y()}, Field<int32_t>(c.mem, dy.addr)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (!direct_at<map::in_bounds>(c, depth, map, x, y)) continue;
		if (direct_at<map::tile_at>(c, depth, x, y).landmass_of(c) != home) continue;
		if (static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index_of(map, wx, wy)).call_virtual(c, Tile::get_territory)) != u32(u.owner()))
			continue;
		if (connected(city, x, y)) continue;
		const int32_t r = static_cast<int32_t>(method_at(c, depth, civ3_tile_resource_visible_to,
		                                                 direct_at<map::tile>(c, depth, map, index_of(map, wx, wy)).addr, {u32(u.owner())}));
		if (r == -1 || !resource_is(civ3_resource_is_tradable, r) || direct_at<cities::has_resource>(c, depth, city, r)) continue;
		if (direct_at<players::route_workers_to>(c, depth, p, x, y) != 0) continue;
		if (path(cx(), cy(), x, y, path_road, length) > 0 && Field<int32_t>(c.mem, length.addr) < best)
			best = Field<int32_t>(c.mem, length.addr), bx = x, by = y;
	}
	if (direct_at<map::in_bounds>(c, depth, map, bx, by)) {
		if (may_road(city, true)) {
			if (at(bx, by) &&
			    ((job_tech(job_road) && job_resources(job_road, bx, by)) || (job_tech(job_railroad) && job_resources(job_railroad, bx, by))) &&
			    from_unit(cx(), cy(), path_route, gaddr<int32_t>(0u)) > 0) {
				const int32_t s = job_tech(job_railroad) && job_resources(job_railroad, bx, by) ? state_railroad_to : state_road_to;
				u.ai_city() = city.id();
				escortee_none();
				state(s);
				u.goto_x() = cx(), u.goto_y() = cy();
				return;
			}
			if (connected(city, u.x(), u.y()) && from_unit(bx, by, path_route, gaddr<int32_t>(0u)) > 0) {
				const int32_t s = rail_or_road(city);
				u.ai_city() = city.id();
				escortee_none();
				state(s);
				u.goto_x() = bx, u.goto_y() = by;
				return;
			}
			if (!static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) && from_unit(cx(), cy(), path_go, gaddr<int32_t>(0u)) > 0) {
				u.ai_city() = city.id();
				go_to(cx(), cy());
				return;
			}
		}
	}

	// Irrigation toward water for a city short of food, where irrigation
	// needs water and the worker may change terrain.
	if (!direct_at<players::knows_tech_with_flags>(c, depth, p, tech_flag_irrigation) &&
	    city.yields()[City::food_surplus] < food_surplus_low && direct_at<cities::requires_improvement_to_grow>(c, depth, city) == -1 &&
	    !static_cast<uint8_t>(method_at(c, depth, civ3_map_near_fresh_water, globals::map, {u32(cx()), u32(cy()), 1})) &&
	    !(u.status() & status_keep_terrain)) {
		const int32_t was = u.ai_city();
		u.ai_city() = city.id();
		escortee_none();
		state(state_irrigate_to);
		if (orders() || u.state() != 0) return;
		u.ai_city() = was;
	}
	if (static_cast<uint8_t>(virtual_at(c, depth, city.addr, City::method_30))) {
		escortee_none();
		state(state_stay);
		if (orders() || u.state() != 0) {
			u.ai_city() = -1;
			return;
		}
	}

	// The city's best tile, unless it is a free one of no pollution that
	// the city cannot work yet.
	const int32_t mine = static_cast<int32_t>(virtual_at(c, depth, city.addr, City::best_worker_tile, {u.addr, terrain_flag(u)}));
	bool skip = false;
	if (mine != 0) {
		direct_at<map::neighbor_offset>(c, depth, mine, dx, dy);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{city.x()}, Field<int32_t>(c.mem, dx.addr)));
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{city.y()}, Field<int32_t>(c.mem, dy.addr)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x < map.width() && y < map.height()) {
			const int32_t index = index_of(map, wx, wy);
			if (direct_at<map::tile>(c, depth, map, index).city_area() == -1 &&
			    !static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index).call_virtual(c, Tile::has_pollution_or_craters, {0}))) {
				const int32_t size = city.population().size(), id = city.id();
				const int32_t capital = others<int32_t>(c, globals::players_capital, int32_t{city.owner()});
				const int32_t workable = static_cast<int32_t>(virtual_at(c, depth, city.addr, City::method_44, {terrain_flag(u)}));
				if (plus(plus(id == capital ? 1 : 0, 1), size) < workable) skip = true;
			}
			if (!skip) {
				if (at(x, y)) {
					u.ai_city() = city.id();
					escortee_none();
					state(static_cast<int32_t>(virtual_at(c, depth, city.addr, City::instruct_worker, {u32(u.x()), u32(u.y()), terrain_flag(u), 0})));
					return;
				}
				if (from_unit(x, y, path_go, gaddr<int32_t>(0u)) > 0) {
					u.ai_city() = city.id();
					go_to(x, y);
					return;
				}
			}
		}
	}

	// A road to a tradable resource anywhere on the landmass, nearer twice
	// where the city lacks it.
	best = 9999, bx = -1, by = -1;
	each_tile([&](int32_t x, int32_t y) {
		if (!territory(x, y)) return false;
		const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
		if (connected(city, tx, ty)) return false;
		const int32_t r = visible_resource(x, y);
		if (r == -1 || !resource_is(civ3_resource_is_tradable, r)) return false;
		if (direct_at<players::route_workers_to>(c, depth, p, tx, ty) != 0) return false;
		if (path(cx(), cy(), tx, ty, path_road, length) <= 0) return false;
		if (!direct_at<cities::has_resource>(c, depth, city, r)) Field<int32_t>(c.mem, length.addr) = Field<int32_t>(c.mem, length.addr) / 2;
		if (Field<int32_t>(c.mem, length.addr) < best) bx = tx, by = ty, best = Field<int32_t>(c.mem, length.addr);
		return false;
	});
	if (in_map(map, bx, by) && may_road(city, true)) {
		if (connected(city, u.x(), u.y()) && from_unit(bx, by, path_route, gaddr<int32_t>(0u)) > 0) {
			const int32_t s = job_tech(job_railroad) && job_resources(job_railroad, cx(), cy()) ? state_railroad_to : state_road_to;
			u.ai_city() = -1;
			escortee_none();
			state(s);
			u.goto_x() = bx, u.goto_y() = by;
			return;
		}
		if (from_unit(cx(), cy(), path_go, gaddr<int32_t>(0u)) > 0) {
			u.ai_city() = city.id();
			go_to(cx(), cy());
			return;
		}
	}

	// A road to another of its owner's cities on the landmass that is not
	// connected to its own, else to a foreign one at peace whose capital is
	// not connected to its owner's.
	best = 9999;
	City target{c.mem, 0};
	const IdList cities = the_city_list(c);
	const auto connected_city = [&](City a) {
		return int32_t{direct_at<map::tile>(c, depth, map, index_of(map, int32_t{a.x()}, int32_t{a.y()})).connected_city()[u32(u.owner())]};
	};
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City other{c.mem, cities.object(i)};
		if (!other) continue;
		if (direct_at<map::tile>(c, depth, map, index_of(map, int32_t{other.x()}, int32_t{other.y()})).landmass_of(c) != home) continue;
		if (other == city || other.owner() != u32(u.owner())) continue;
		if (connected_city(city) == connected_city(other)) continue;
		if (direct_at<players::route_workers_to>(c, depth, p, int32_t{other.x()}, int32_t{other.y()}) != 0) continue;
		if (path(cx(), cy(), int32_t{other.x()}, int32_t{other.y()}, path_road, length) > 0 && Field<int32_t>(c.mem, length.addr) < best)
			best = Field<int32_t>(c.mem, length.addr), target = other;
	}
	if (!target) {
		for (int32_t i = 0; i <= cities.last(); ++i) {
			const City other{c.mem, cities.object(i)};
			if (!other) continue;
			if (direct_at<map::tile>(c, depth, map, index_of(map, int32_t{other.x()}, int32_t{other.y()})).landmass_of(c) != home) continue;
			if (other == city || other.owner() == u32(u.owner())) continue;
			if (connected_city(city) == connected_city(other)) continue;
			if (!static_cast<uint8_t>(method_at(c, depth, civ3_city_reaches_capital, city.addr))) continue;
			if (!static_cast<uint8_t>(method_at(c, depth, civ3_city_reaches_capital, other.addr))) continue;
			const uint32_t theirs = other.owner();
			if (others<uint8_t>(c, globals::players_at_war, u.owner(), theirs)) continue;
			if (others<uint32_t>(c, globals::players_contact, u.owner(), theirs * 4) & 0x20) continue;
			const City a{c.mem, cities.object(others<int32_t>(c, globals::players_capital, static_cast<int32_t>(theirs)))};
			const City b{c.mem, cities.object(others<int32_t>(c, globals::players_capital, u.owner()))};
			if (direct_at<trade_net::connected>(c, depth, net, b, a, -1)) continue;
			if (direct_at<players::route_workers_to_city_on>(c, depth, p, theirs, int32_t{home}) != 0) continue;
			if (path(cx(), cy(), int32_t{other.x()}, int32_t{other.y()}, path_route, length) > 0 && Field<int32_t>(c.mem, length.addr) < best)
				best = Field<int32_t>(c.mem, length.addr), target = other;
		}
	}
	if (target && may_road(city, true)) {
		if (connected(city, u.x(), u.y()) && from_unit(int32_t{target.x()}, int32_t{target.y()}, path_route, gaddr<int32_t>(0u)) > 0) {
			const int32_t s = job_tech(job_railroad) && job_resources(job_railroad, cx(), cy()) ? state_railroad_to : state_road_to;
			u.ai_city() = -1;
			escortee_none();
			state(s);
			u.goto_x() = int32_t{target.x()}, u.goto_y() = int32_t{target.y()};
			return;
		}
		if (from_unit(cx(), cy(), path_go, gaddr<int32_t>(0u)) > 0) {
			u.ai_city() = city.id();
			go_to(cx(), cy());
			return;
		}
	}

	// The best tile of another of its owner's cities with fewer than three
	// units of its own.
	best = 9999, bx = -1, by = -1;
	target = City{c.mem, 0};
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City other{c.mem, cities.object(i)};
		if (!other || other.owner() != u32(u.owner())) continue;
		if (direct_at<map::tile>(c, depth, map, index_of(map, int32_t{other.x()}, int32_t{other.y()})).landmass_of(c) != home) continue;
		if (other == city) continue;
		if (static_cast<int32_t>(virtual_at(c, depth, other.addr, City::supported_units)) >= 3) continue;
		const int32_t n = static_cast<int32_t>(virtual_at(c, depth, other.addr, City::best_worker_tile, {u.addr, terrain_flag(u)}));
		if (n == 0) continue;
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{other.x()}, Field<int32_t>(c.mem, dx.addr)));
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{other.y()}, Field<int32_t>(c.mem, dy.addr)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map.width() || y >= map.height()) continue;
		if (mine != 0) {
			const int32_t index = index_of(map, wx, wy);
			if (direct_at<map::tile>(c, depth, map, index).city_area() == -1 &&
			    !static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index).call_virtual(c, Tile::has_pollution_or_craters, {0}))) {
				const int32_t size = other.population().size();
				if (size <= static_cast<int32_t>(virtual_at(c, depth, other.addr, City::method_44, {terrain_flag(u)}))) continue;
			}
		}
		if (from_unit(x, y, path_road, length) <= 0) continue;
		const int32_t len = times(plus(static_cast<int32_t>(virtual_at(c, depth, other.addr, City::supported_units)), 1),
		                          Field<int32_t>(c.mem, length.addr));
		Field<int32_t>(c.mem, length.addr) = len;
		if (len < best) bx = x, by = y, best = len, target = other;
	}
	if (target) {
		u.ai_city() = target.id();
		go_to(bx, by);
		return;
	}

	// For an AI with more cities on the landmass, a road to a strategic
	// resource its city lacks.
	const auto on_landmass = [&] {
		return Field<int32_t>(c.mem, others<uint32_t>(c, globals::players_cities_on_landmass, u.owner()) + u32(int32_t{home}) * 4);
	};
	if (!human(c, owner) && on_landmass() > 1 && static_cast<uint8_t>(method_at(c, depth, civ3_city_reaches_capital, city.addr))) {
		best = 9999, bx = -1, by = -1;
		each_tile([&](int32_t x, int32_t y) {
			if (tile(x, y).call_virtual(c, Tile::get_features) & (1u << 17)) return false;
			const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
			if (method_at(c, depth, civ3_map_colony_blocked, globals::map, {u32(tx), u32(ty), u32(u.owner())}) != 0) return false;
			const int32_t r = visible_resource(x, y);
			if (r == -1 || !resource_is(civ3_resource_is_strategic, r) || direct_at<cities::has_resource>(c, depth, city, r)) return false;
			if (direct_at<players::route_workers_to>(c, depth, p, tx, ty) != 0) return false;
			if (path(cx(), cy(), tx, ty, path_road, length) > 0 && Field<int32_t>(c.mem, length.addr) < best)
				best = Field<int32_t>(c.mem, length.addr), by = ty, bx = tx;
			return false;
		});
		if (in_map(map, bx, by) &&
		    ((job_tech(job_road) && job_resources(job_road, cx(), cy())) ||
		     static_cast<uint8_t>(method_at(c, depth, civ3_unit_can_build_road_to_tile, u.addr, {u32(cx()), u32(cy())})))) {
			if (connected(city, u.x(), u.y()) && from_unit(bx, by, path_route, gaddr<int32_t>(0u)) > 0) {
				u.ai_city() = city.id();
				escortee_none();
				state(state_road_to_strategic);
				u.goto_x() = bx, u.goto_y() = by;
				return;
			}
			if (from_unit(cx(), cy(), path_go, gaddr<int32_t>(0u)) > 0) {
				u.ai_city() = city.id();
				go_to(cx(), cy());
				return;
			}
		}
	}

	// Its city's best tile again, where its owner has one city or the city
	// few units.
	if (mine != 0 &&
	    (others<int32_t>(c, globals::players_city_count, u.owner()) == 1 ||
	     static_cast<int32_t>(virtual_at(c, depth, city.addr, City::supported_units)) < (u.ai_city() == city.id() ? 1 : 0) + 3)) {
		int32_t nx, ny;
		neighbour(mine, int32_t{city.x()}, int32_t{city.y()}, nx, ny);
		const int32_t x = nx & 0xFFFF, y = ny & 0xFFFF;
		if (x < map.width() && y < map.height()) {
			if (at(x, y)) {
				u.ai_city() = city.id();
				escortee_none();
				state(static_cast<int32_t>(virtual_at(c, depth, city.addr, City::instruct_worker, {u32(u.x()), u32(u.y()), terrain_flag(u), 0})));
				return;
			}
			if (from_unit(x, y, path_go, gaddr<int32_t>(0u)) > 0) {
				u.ai_city() = city.id();
				go_to(x, y);
				return;
			}
		}
	}

	// For an AI, an airfield [guess] on the best defended tile of its
	// territory, the fewer of its radar towers near the better.
	if (!human(c, owner)) {
		int32_t value = 0;
		best = 9999, bx = -1, by = -1;
		each_tile([&](int32_t x, int32_t y) {
			if (!territory(x, y)) return false;
			if (static_cast<uint8_t>(tile(x, y).call_virtual(c, Tile::has_building))) return false;
			const int32_t o = u.owner();
			if (o >= 0 && o <= 31 && (tile(x, y).radar_cover() & bit(o))) return false;
			const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
			if (!job_here(job_airfield, tx, ty)) return false;
			if (!at(tx, ty) && direct_at<players::workers_at>(c, depth, p, tx, ty) != 0) return false;
			const Tile t = tile(x, y);
			int32_t defence = plus(direct_at<tile::defence_bonus>(c, depth, t), 1000);
			if (static_cast<uint8_t>(t.call_virtual(c, Tile::has_river)))
				defence = plus(defence, Field<int32_t>(c.mem, globals::scenario_river_defence_bonus));
			for (int32_t k = 1; k < 9; ++k) {
				int32_t nx, ny;
				neighbour(k, tx, ty, nx, ny);
				if (in_map(map, nx, ny) && !territory(nx, ny)) defence = plus(defence, 100);
			}
			int32_t radars = 1;
			for (int32_t k = 0; k < 0x51; ++k) {
				int32_t nx, ny;
				neighbour(k, tx, ty, nx, ny);
				if (!in_map(map, nx, ny)) continue;
				if (!static_cast<uint8_t>(tile(nx, ny).call_virtual(c, Tile::has_radar, {0}))) continue;
				if (static_cast<int32_t>(tile(nx, ny).call_virtual(c, Tile::building_owner)) == u.owner())
					radars = plus(radars, k < 0x31 ? 4 : 1);
			}
			const int32_t v = quotient(c, defence, radars, "unit_ai_move_terraformer");
			if (value > v) return false;
			if (at(tx, ty)) {
				bx = tx, by = ty;
				return true;
			}
			if (from_unit(tx, ty, path_go, length) > 0 && (value < v || Field<int32_t>(c.mem, length.addr) < best))
				best = Field<int32_t>(c.mem, length.addr), bx = tx, by = ty, value = v;
			return false;
		});
		if (in_map(map, bx, by)) {
			u.ai_city() = -1;
			if (at(bx, by)) {
				escortee_none();
				state(job_state(job_airfield));
				return;
			}
			go_to(bx, by);
			return;
		}
	}

	// For an AI with more cities on the landmass, a road to a tradable
	// resource, eight times nearer where its city lacks it.
	if (!human(c, owner) && on_landmass() > 1 && static_cast<uint8_t>(method_at(c, depth, civ3_city_reaches_capital, city.addr))) {
		best = 9999, bx = -1, by = -1;
		each_tile([&](int32_t x, int32_t y) {
			if (tile(x, y).call_virtual(c, Tile::get_features) & (1u << 17)) return false;
			const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
			if (method_at(c, depth, civ3_map_colony_blocked, globals::map, {u32(tx), u32(ty), u32(u.owner())}) != 0) return false;
			const int32_t r = visible_resource(x, y);
			if (r == -1 || !resource_is(civ3_resource_is_tradable, r)) return false;
			if (direct_at<players::route_workers_to>(c, depth, p, tx, ty) != 0) return false;
			if (path(cx(), cy(), tx, ty, path_road, length) <= 0) return false;
			if (!direct_at<cities::has_resource>(c, depth, city, r)) Field<int32_t>(c.mem, length.addr) = Field<int32_t>(c.mem, length.addr) / 8;
			if (Field<int32_t>(c.mem, length.addr) < best) by = ty, bx = tx, best = Field<int32_t>(c.mem, length.addr);
			return false;
		});
		if (in_map(map, bx, by) && may_road(city, true)) {
			if (connected(city, u.x(), u.y()) && from_unit(bx, by, path_route, gaddr<int32_t>(0u)) > 0) {
				u.ai_city() = city.id();
				escortee_none();
				state(state_road_to_strategic);
				u.goto_x() = bx, u.goto_y() = by;
				return;
			}
			if (from_unit(cx(), cy(), path_go, gaddr<int32_t>(0u)) > 0) {
				u.ai_city() = city.id();
				go_to(cx(), cy());
				return;
			}
		}
	}

	escortee_none();
	state(state_stay);
	if (orders() || u.state() != 0) {
		u.ai_city() = -1;
		return;
	}

	// A barricade [guess] on its land of feature 23 where units stand, or a
	// fortress, the nearest, less where workers are at work already.
	const uint32_t worker_actions = type_of(c, u.type()).actions()[2];
	best = 9999, bx = -1, by = -1;
	each_tile([&](int32_t x, int32_t y) {
		if (!territory(x, y)) return false;
		if (!static_cast<uint8_t>(tile(x, y).call_virtual(c, Tile::has_feature_23))) return false;
		const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
		if (direct_at<map::count_units_at>(c, depth, tx, ty, 3, 1, -1, -1) == 0) return false;
		if (!at(tx, ty) && direct_at<players::workers_at>(c, depth, p, tx, ty) >= 2) return false;
		if (!job_here(job_fortress, tx, ty) && !(job_here(job_barricade, tx, ty) && (worker_actions & can_barricade))) return false;
		if (at(tx, ty)) {
			bx = tx, by = ty;
			return true;
		}
		if (from_unit(tx, ty, path_go, length) > 0) {
			int32_t len = plus(Field<int32_t>(c.mem, length.addr), 1);
			Field<int32_t>(c.mem, length.addr) = len;
			len = times(plus(direct_at<map::count_units_at>(c, depth, tx, ty, 2, 0xc, -1, -1), 1), len);
			Field<int32_t>(c.mem, length.addr) = len;
			if (len < best) by = ty, bx = tx, best = len;
		}
		return false;
	});
	if (in_map(map, bx, by)) {
		u.ai_city() = -1;
		escortee_none();
		if (!at(bx, by)) {
			state(state_goto);
			u.goto_y() = by, u.goto_x() = bx;
			return;
		}
		if (job_here(job_barricade, bx, by) && (type_of(c, u.type()).actions()[2] & can_barricade)) state(job_state(job_barricade));
		else state(job_state(job_fortress));
		return;
	}

	// A road or railroad on any tile of its territory, the nearest.
	best = 9999, bx = -1, by = -1;
	int32_t last_x = 0, last_y = 0;
	each_tile([&](int32_t x, int32_t y) {
		last_x = x, last_y = y;
		if (!territory(x, y)) return false;
		const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
		if (!at(tx, ty) && direct_at<players::workers_at>(c, depth, p, tx, ty) >= 2) return false;
		if (!job_here(job_road, tx, ty) && !job_here(job_railroad, tx, ty)) return false;
		if (at(tx, ty)) {
			bx = tx, by = ty;
			return true;
		}
		if (from_unit(tx, ty, path_go, length) > 0) {
			int32_t len = plus(Field<int32_t>(c.mem, length.addr), 1);
			Field<int32_t>(c.mem, length.addr) = len;
			len = times(plus(direct_at<map::count_units_at>(c, depth, tx, ty, 2, 0xc, -1, -1), 1), len);
			Field<int32_t>(c.mem, length.addr) = len;
			if (len < best) by = ty, bx = tx, best = len;
		}
		return false;
	});
	if (in_map(map, bx, by)) {
		if (at(bx, by)) {
			const bool rail = job_here(job_railroad, last_x & 0xFFFF, last_y & 0xFFFF);
			u.ai_city() = -1;
			escortee_none();
			state(rail ? job_state(job_railroad) : job_state(job_road));
			return;
		}
		u.ai_city() = -1;
		go_to(bx, by);
		return;
	}

	// Home: an AI's joins its city, a person's stays; else it goes there,
	// or waits, and fortifies.
	if (at(cx(), cy())) {
		if (!human(c, owner)) {
			if (direct_at<cities::not_capped_or_starving>(c, depth, city)) {
				direct_at<join_city>(c, depth, u, city);
				return;
			}
			direct_at<disband>(c, depth, u);
			return;
		}
		u.ai_city() = -1;
	} else {
		if (from_unit(cx(), cy(), path_go, gaddr<int32_t>(0u)) > 0) {
			u.ai_city() = city.id();
			go_to(cx(), cy());
			return;
		}
		escortee_none();
		state(state_wait);
		if (orders() || u.state() != 0) {
			u.ai_city() = -1;
			return;
		}
		u.ai_city() = -1;
	}
	escortee_none();
	state(state_fortify);
	method_at(c, depth, civ3_unit_skip_turn, u.addr);
}

} // namespace civ3::units

CIV3_ADAPTER(city_ai_terraform_pays, civ3::cities::terraform_pays);
CIV3_ADAPTER(city_ai_prefers_irrigation, civ3::cities::prefers_irrigation);
CIV3_ADAPTER(city_instruct_worker, civ3::cities::instruct_worker);
CIV3_ADAPTER(city_best_worker_tile, civ3::cities::best_worker_tile);
CIV3_ADAPTER(player_workers_at, civ3::players::workers_at);
CIV3_ADAPTER(player_route_workers_to, civ3::players::route_workers_to);
CIV3_ADAPTER(player_route_workers_to_city_on, civ3::players::route_workers_to_city_on);
CIV3_ADAPTER(unit_ai_move_terraformer, civ3::units::ai_move_terraformer);

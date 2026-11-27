// The workers' automation (#215): the
// city's choice of a worker's job on a tile (its slot 0x3c) and of the tile
// to work (slot 0x40), whether irrigating a tile pays more than mining it
// and whether changing its terrain pays, the player's counts of workers
// bound for a tile, and the terraformers' move function (strategy bit 12),
// which the AI's workers and a person's automated ones go through.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. The offsets that neighbor_offset
// gives and the length that the path search gives stay at the original's
// places below the entry esp, and the calls go below them.

#include "civ3/guest/bytes.h"
#include "civ3/game/map_yields.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/map_queries.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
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

#include <climits>

namespace {
namespace source_literals {

CIV3_LITERAL(float_1_commerce, float, 0x1.0000000000000p+0f);
CIV3_LITERAL(float_4_irrigation, float, 0x1.0000000000000p+2f);
CIV3_LITERAL(float_4_mining, float, 0x1.0000000000000p+2f);

} // namespace source_literals
} // namespace

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(map_neighbor_index);
CIV3_HAND_WRITTEN(map_near_fresh_water);
CIV3_HAND_WRITTEN(map_colony_blocked);
CIV3_HAND_WRITTEN(tile_road_bonus);
CIV3_HAND_WRITTEN(trade_net_tile_connected);
CIV3_HAND_WRITTEN(city_reaches_capital);
CIV3_HAND_WRITTEN(unit_set_escortee);
CIV3_HAND_WRITTEN(unit_can_build_railroad_at);
CIV3_HAND_WRITTEN(unit_skip_turn);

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

// The TFRM jobs (biq::WorkerJob) and the unit's state for a job.
enum Job : int32_t {
	job_mine = biq::WorkerJob::mine, job_irrigate = biq::WorkerJob::irrigation, job_fortress = biq::WorkerJob::fortress,
	job_road = biq::WorkerJob::road, job_railroad = biq::WorkerJob::railroad, job_clean = biq::WorkerJob::clear_damage,
	job_radar_tower = biq::WorkerJob::radar_tower, job_barricade = biq::WorkerJob::barricade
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
                   can_clear_forest = 1u << 7, can_clear_wetlands = 1u << 8, can_clean = 1u << 10,
                   can_radar_tower = 1u << 14,
                   can_barricade = 1u << 16;
// The city's area: its 21 tiles, by map_neighbor_index.
constexpr int32_t area = 21;
// The flags of the enemy scan of the workers.
constexpr uint32_t scan_worker = 0x31;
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
bool human_id(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
bool human(const Cpu& c, int32_t q) { return human_id(c, civ3::player(c, u32(q)).id()); }
Player player_at(int32_t q, const Cpu& c) { return civ3::player(c, u32(q)); }
int32_t index_of(const Map map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(times(map.width() >> 1, y)) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
biq::Terrain terrain(const Cpu& c, int32_t t) { return civ3::the_scenario(c).terrains()[u32(t)]; }
biq::Resource good(const Cpu& c, int32_t g) { return civ3::the_scenario(c).resources()[u32(g)]; }
biq::UnitType type_of(const Cpu& c, int32_t t) { return civ3::the_scenario(c).unit_types()[u32(t)]; }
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
int32_t terrain_kind(Cpu& c, Tile t) { return static_cast<int32_t>(t.terrain_type(c)); }

} // namespace

namespace civ3::cities {

// Whether changing a tile's terrain from `kind` to `to` pays: with `exact`,
// where what the tile yields after it (the new terrain's food, shields,
// commerce, its best of irrigation and mining and its road, and grassland's
// extra shield from feature 16) beats what it yields now (as the tile's methods give it),
// or equals it with more food and irrigation; else where it doubles it.
bool terraform_pays(Cpu& c, City, int32_t x, int32_t y, int32_t kind, int32_t to, bool exact) {
	const Map map = the_map(c);
	const int32_t index = index_of(map, x, y);
	const auto tile = [&] { return direct<map::tile>(c, map, index); };
	const Tile t = tile();
	int32_t grassland_shield = kind == Tile::grassland && static_cast<uint8_t>(tile().has_feature_16(c)) ? 1 : 0;
	const int32_t mining = civ3::direct<civ3::tile::mining_bonus>(c, t);
	int32_t best;
	if (direct<tile::irrigation_bonus>(c, t) > mining) best = direct<tile::irrigation_bonus>(c, t);
	else best = civ3::direct<civ3::tile::mining_bonus>(c, t);
	int32_t now = civ3::direct<civ3::tile::road_bonus>(c, t);
	now = plus(now, civ3::direct<civ3::tile::base_commerce>(c, t));
	int32_t sum = plus(civ3::direct<civ3::tile::base_shields>(c, t), best);
	sum = plus(sum, now);
	now = plus(plus(civ3::direct<civ3::tile::base_food>(c, t), sum), grassland_shield);
	grassland_shield = to == Tile::grassland && static_cast<uint8_t>(tile().has_feature_16(c)) ? 1 : 0;
	const biq::Terrain r = terrain(c, to);
	const int32_t irrigation = r.irrigation_bonus();
	const int32_t better = irrigation > r.mining_bonus() ? irrigation : r.mining_bonus();
	const int32_t after = plus(plus(plus(plus(plus(r.commerce(), r.shields()), r.road_bonus()), r.food()), better), grassland_shield);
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
	int32_t irrigation = civ3::ftol(static_cast<double>(direct<tile::irrigation_bonus>(c, t)) *
	                                static_cast<double>(::source_literals::float_4_irrigation.get()));
	int32_t food_extra = irrigation;
	const uint8_t owner = city.owner();
	if (!static_cast<uint8_t>(t.has_irrigation(c, 0)) &&
	    !direct<players::can_do_worker_job>(c, player_at(owner, c), job_irrigate, x, y, false))
		food_extra = 0, irrigation = 0;
	const int32_t mining =
		civ3::ftol(static_cast<double>(civ3::direct<civ3::tile::mining_bonus>(c,
			t)) *
		           static_cast<double>(::source_literals::float_4_mining.get()));
	if (irrigation <= 0) return false;
	if (irrigation > mining) return true;
	if (irrigation != mining) return false;
	if (static_cast<uint8_t>(t.has_mine(c, 0))) return false;
	if (static_cast<uint8_t>(t.has_irrigation(c, 0))) return true;
	const int32_t resource = static_cast<int32_t>(t.get_resource(c));
	int32_t food = civ3::direct<civ3::tile::base_food>(c, t);
	if (resource != -1) food = plus(food, good(c, resource).food());
	int32_t shields = civ3::direct<civ3::tile::base_shields>(c, t);
	if (resource != -1) shields = plus(shields, good(c, resource).shields());
	if (terrain_kind(c, direct<map::tile>(c, map, index_of(map, x, y))) == Tile::grassland &&
	    static_cast<uint8_t>(direct<map::tile>(c, map, index_of(map, x, y)).has_feature_16(c)))
		++shields;
	const int32_t government = civ3::player(c, u32(int32_t{city.owner()})).government();
	if (civ3::the_scenario(c).governments()[u32(government)].tile_penalty() != 0 && food <= 2 &&
	    plus(food, food_extra) > 2) {
		if (shields > 2) return false;
		if (plus(shields, mining) <= 2) return false;
	}
	const int32_t eaten = civ3::the_scenario(c).rules().food_per_citizen();
	if (food > eaten) return false;
	if (food < eaten) return true;
	if (shields > 1 || (y & 1)) return true;
	int32_t agree = 0;
	const bool wraps_x = map.wrap_flags() & Map::wraps_x, wraps_y = map.wrap_flags() & Map::wraps_y;
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t nx = wrapped(plus(::civ3::source_literals::diagonal_dx.get()[k], x), map.width(), wraps_x);
		const int32_t ny = wrapped(plus(::civ3::source_literals::diagonal_dy.get()[k], y), map.height(), wraps_y);
		if (!in_map(map, nx, ny)) continue;
		int32_t there = terrain_kind(c, direct<map::tile>(c, map, index_of(map, nx, ny)));
		const int32_t to = static_cast<int32_t>(direct<map::tile>(c, map, index_of(map, nx, ny)).terrain_rule_70(c));
		if (to != -1 && direct<terraform_pays>(c, city, nx, ny, there, to, static_cast<uint8_t>(exact) != 0)) there = to;
		if (direct<prefers_irrigation>(c, city, nx, ny, there, exact)) ++agree;
	}
	return agree < 3;
}

// The job a worker should do on (x, y) in the city's area, as the unit's
// state (job + 2), or 0 for none: by the unit's type's worker actions (all
// for no unit), an AI's radar tower, the pollution's clean-up, a
// change of terrain that pays, a road, a railroad, and irrigation or a mine
// by prefers_irrigation, a draw of 1 in 3 where it can do either and has
// neither.
int32_t instruct_worker(Cpu& c, City city, int32_t x, int32_t y, uint32_t exact, Unit unit) {
	const uint32_t actions = unit ? type_of(c, unit.type()).actions()[biq::UnitType::worker_actions] : ~0u;
	const auto can = [&](uint32_t a) { return (actions & a) != 0; };
	const Map map = the_map(c);
	const auto tile = [&] { return direct<map::tile>(c, map, index_of(map, x, y)); };
	if (static_cast<uint8_t>(tile().is_water(c))) return 0;
	if (direct<tile::has_city>(c, tile())) return 0;
	if (civ3::direct<civ3::map::neighbor_index>(c, civ3::the_map(c),
		int32_t{city.x()}, int32_t{city.y()}, x, y, area) == -1)
		return 0;
	if (static_cast<uint8_t>(tile().get_territory(c)) != city.owner()) return 0;
	const int32_t owner = city.owner();
	const auto job = [&](int32_t j) { return direct<players::can_do_worker_job>(c, player_at(int32_t{city.owner()}, c), j, x, y, false); };
	if (!human(c, owner) && can(can_radar_tower)) {
		bool skip = false;
		if (owner >= 0 && owner < 32 &&
		    (direct<map::tile>(c, map, index_of(map, int32_t{city.x()}, int32_t{city.y()})).radar_cover() & bit(owner)))
			skip = true;
		else if (static_cast<uint8_t>(tile().has_building(c)))
			skip = true;
		else if (int32_t o = city.owner(); o >= 0 && o < 32 && (tile().radar_cover() & bit(o)))
			skip = true;
		if (!skip && job(job_radar_tower)) return job_state(job_radar_tower);
	}
	if (can(can_clean) && static_cast<uint8_t>(tile().has_pollution_or_craters(c, 0)) && job(job_clean))
		return job_state(job_clean);
	const int32_t kind = terrain_kind(c, tile());
	const int32_t to = static_cast<int32_t>(tile().terrain_rule_70(c));
	if (to != -1 && direct<terraform_pays>(c, city, x, y, kind, to, static_cast<uint8_t>(exact) != 0)) {
		bool may;
		if (kind == Tile::forest) may = can(can_clear_forest);
		else if (kind >= Tile::jungle && kind <= Tile::marsh) may = can(can_clear_wetlands);
		else may = !unit;
		const int32_t change = terrain(c, kind).worker_job();
		if (job(change) && may) return job_state(change);
	}
	if (job(job_road) && can(can_road)) return job_state(job_road);
	if (job(job_railroad) && can(can_railroad)) return job_state(job_railroad);
	const Tile t = tile();
	const bool irrigable = job(job_irrigate) && can(can_irrigate);
	const bool minable = job(job_mine) && can(can_mine);
	const bool irrigated = static_cast<uint8_t>(t.has_irrigation(c, 0)) != 0;
	const bool mined = static_cast<uint8_t>(t.has_mine(c, 0)) != 0;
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
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	const Map map = the_map(c);
	const int32_t owner = city.owner();
	direct_at<map::tile>(c, depth, map, index_of(map, int32_t{city.x()}, int32_t{city.y()})).get_landmass(c);
	int32_t best = 0, choice = 0;
	for (int32_t i = 1; i < area; ++i) {
		direct_at<map::neighbor_offset>(c, depth, i, dx, dy);
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{city.x()}, civ3::deref(c, dx)));
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{city.y()}, civ3::deref(c, dy)));
		const Player p = player_at(int32_t{city.owner()}, c);
		if (unit && !(unit.x() == x && unit.y() == y) && !(unit.goto_x() == x && unit.goto_y() == y) &&
		    direct_at<players::workers_at>(c, depth, p, x, y) > 1)
			continue;
		if (static_cast<uint8_t>(direct_at<civ3::players::find_enemy_near>(c, depth, player_at(int32_t{city.owner()}, c),
		                                           u32(x), u32(y), true, true, false, true, false, scan_worker, gaddr<int32_t>(nullptr))))
			continue;
		const int32_t job = static_cast<int32_t>(city.instruct_worker_at(c, depth, x, y, exact, unit));
		if (job == 0) continue;
		if (job == job_state(job_clean)) return i;
		const int32_t index = index_of(map, x, y);
		int32_t kind = terrain_kind(c, direct_at<map::tile>(c, depth, map, index));
		const int32_t to = static_cast<int32_t>(direct_at<map::tile>(c, depth, map, index).terrain_rule_70(c));
		if (to != -1 && direct_at<terraform_pays>(c, depth, city, x, y, kind, to, static_cast<uint8_t>(exact) != 0)) kind = to;
		const bool irrigate = direct_at<prefers_irrigation>(c, depth, city, x, y, kind, exact);
		const bool mine = !irrigate && direct_at<tile::mining_bonus>(c, depth, direct_at<map::tile>(c, depth, map, index)) > 0;
		int32_t v = 0;
		if (job == job_state(job_radar_tower)) {
			int32_t defence = plus(terrain(c, kind).defence_bonus(), 1000);
			if (static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index).has_river(c)))
				defence = plus(defence, civ3::the_scenario(c).rules().river_defence_bonus());
			int32_t radars = 1;
			const bool wraps_x = map.wrap_flags() & Map::wraps_x, wraps_y = map.wrap_flags() & Map::wraps_y;
			for (int32_t k = 0; k < 0x51; ++k) {
				direct_at<map::neighbor_offset>(c, depth, k, dx, dy);
				const int32_t rx = wrapped(plus(x, civ3::deref(c, dx)), map.width(), wraps_x);
				const int32_t ry = wrapped(plus(y, civ3::deref(c, dy)), map.height(), wraps_y);
				if (!in_map(map, rx, ry)) continue;
				const Tile r = direct_at<map::tile>(c, depth, map, index_of(map, rx, ry));
				if (!static_cast<uint8_t>(r.has_radar(c, 0))) continue;
				if (static_cast<int32_t>(direct_at<map::tile>(c, depth, map, index_of(map, rx, ry)).building_owner(c)) !=
				    int32_t{city.owner()})
					continue;
				radars = plus(radars, k < 0x31 ? 4 : 1);
			}
			v = quotient(c, defence, radars, "city_best_worker_tile");
		}
		const auto weighted = [](int32_t yield, float first, float second, int32_t base) {
			const double weight = static_cast<double>(yield) * first * second;
			return civ3::ftol(weight + static_cast<double>(base));
		};
		const int32_t food = direct_at<map::food_yield_at>(c, depth, map, x, y, kind, owner, irrigate, city);
		v = weighted(food, ::source_literals::float_4_irrigation, ::civ3::source_literals::float_1_4, v);
		const int32_t shields = direct_at<map::shield_yield_at>(c, depth, map, x, y, kind, owner, mine, city);
		v = weighted(shields, ::source_literals::float_4_mining, ::civ3::source_literals::float_1_1, v);
		const int32_t commerce = direct_at<map::commerce_yield_at>(c, depth, map, x, y, kind, owner, 1, city);
		v = weighted(commerce, ::source_literals::float_1_commerce, 1.0f, v);
		if (irrigate && !static_cast<uint8_t>(civ3::direct_at<civ3::map::near_fresh_water>(c, depth,
			civ3::the_map(c), int32_t{city.x()}, int32_t{city.y()}, true))) {
			if (civ3::direct_at<civ3::map::near_fresh_water>(c, depth,
				civ3::the_map(c), x, y, true) ||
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
		const Unit u = find_unit(list, i);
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
		const Unit u = find_unit(list, i);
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
		const Unit u = find_unit(list, i);
		if (!u || u.owner() != p.id() || !(type_of(c, u.type()).ai_strategies() & (1u << 12))) continue;
		const int32_t s = u.state();
		if (s != state_road_to && s != state_railroad_to && s != 0x15) continue;
		const City city = direct<map::city_at>(c, u.goto_x(), u.goto_y());
		if (!city || u32(city.owner()) != owner) continue;
		if (int32_t{direct<map::tile>(c, map, index_of(map, int32_t{city.x()}, int32_t{city.y()})).get_landmass(c)} == landmass) ++n;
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
// radar tower on the best defended tile with the fewest radar towers
// near; a road to a tradable resource; staying; a barricade [guess] where
// the land has feature 23 and units; a road or railroad on any tile; and
// last to go to its city and join it (an AI's), or to fortify.
void ai_move_terraformer(Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x54;
	civ3::storage_t<int32_t> length_storage{};
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr(), length = civ3::local_view<int32_t>(length_storage).ptr();
	const Map map = the_map(c);
	const TradeNet net = civ3::the_trade_net(c);
	const int32_t owner = u.owner();
	const Player p = player_at(owner, c);
	const int16_t home = direct_at<map::tile_at>(c, depth, u.x(), u.y()).get_landmass(c);
	const auto escortee_none = [&] { civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1); };
	const auto state = [&](int32_t s) { direct_at<set_state>(c, depth, u, s); };
	const auto orders = [&] { return static_cast<uint8_t>(u.carry_out_orders_at(c, depth)) != 0; };
	const auto path = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t flags, gaddr<int32_t> len) {
		return direct_at<trade_net::set_unit_path>(c, depth, net, x0, y0, x1, y1, u, owner, flags, len);
	};
	const auto from_unit = [&](int32_t x1, int32_t y1, uint32_t flags, gaddr<int32_t> len) {
		return path(u.x(), u.y(), x1, y1, flags, len);
	};
	const auto at = [&](int32_t x, int32_t y) { return u.x() == x && u.y() == y; };
	const auto tile = [&](int32_t x, int32_t y) { return direct_at<map::tile>(c, depth, map, index_of(map, x, y)); };
	const auto territory = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(tile(x, y).get_territory(c)) == u32(u.owner());
	};
	const auto go_to = [&](int32_t x, int32_t y) {
		escortee_none();
		state(state_goto);
		u.goto_x() = x, u.goto_y() = y;
	};
	const auto job_tech = [&](int32_t job) {
		return direct_at<players::has_tech>(c, depth, p, civ3::the_scenario(c).worker_jobs()[u32(job)].required_tech());
	};
	const auto job_resources = [&](int32_t job, int32_t x, int32_t y) {
		return direct_at<players::has_resources_for_job>(c, depth, p, job, x, y);
	};
	const auto job_here = [&](int32_t job, int32_t x, int32_t y) {
		return direct_at<players::can_do_worker_job>(c, depth, p, job, x, y, false);
	};
	const auto connected = [&](City city, int32_t x, int32_t y) {
		return static_cast<uint8_t>(civ3::direct_at<civ3::trade_net::tile_connected>(c, depth,
			civ3::the_trade_net(c), city, x, y)) != 0;
	};
	const auto neighbour = [&](int32_t n, int32_t x, int32_t y, int32_t& nx, int32_t& ny) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		nx = wrapped(plus(civ3::deref(c, dx), x), map.width(), map.wrap_flags() & Map::wraps_x);
		ny = wrapped(plus(civ3::deref(c, dy), y), map.height(), map.wrap_flags() & Map::wraps_y);
	};
	const auto visible_resource = [&](int32_t x, int32_t y) {
		return civ3::direct_at<civ3::tile::resource_visible_to>(c, depth,
			tile(x, y), u.owner());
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
			if (tile(x, y).get_landmass(c) != home) continue;
			if (visit(x, y)) break;
		}
	};

	// An enemy near: an AI's worker outside its territory, far from its
	// cities, disbands; else it waits and fortifies.
	// The original pushes its `sete cl` over what has_ability left in the
	// rest of ecx, which the scan does not read.
	const bool defends = direct_at<has_ability>(c, depth, u, biq::UnitType::hidden_nationality);
	const bool without = !defends;
	if (static_cast<uint8_t>(direct_at<civ3::players::find_enemy_near>(c, depth, p,
		                                           u32(u.x()), u32(u.y()), true, without, false, true, false, scan_worker, gaddr<int32_t>(nullptr)))) {
		if (!human(c, owner) && !territory(u.x(), u.y())) {
			civ3::direct_at<civ3::map::nearest_city>(c, depth, u.x(), u.y(), u.owner(), int32_t{home}, -1, -1,
				civ3::City(c, 0));
			const int32_t reach = u.race() != civ3::player(c, u32(u.owner())).race() ? 4 : 6;
			if (civ3::map::nearest_city_steps(c) > reach) {
				direct_at<disband>(c, depth, u);
				return;
			}
		}
		civ3::direct_at<civ3::units::set_escortee>(c, depth, u, -1);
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
	City city{c, the_city_list(c).object(u.ai_city()).as<City>()};
	if (!city) {
		city = (civ3::direct_at<civ3::map::nearest_city>(c, depth, u.x(), u.y(), u.owner(),
			int32_t{home}, -1, -1, civ3::City(c, 0)));
		if (!city) {
			u.ai_city() = -1;
			if (human(c, owner) || civ3::player(c, u32(u.owner())).city_count() < 1) {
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
		const int32_t side = plus(times(city.culture_level(), 2), 1);
		return times(side, side);
	};
	for (int32_t i = 1; i < reach(); ++i) {
		direct_at<map::neighbor_offset>(c, depth, i, dx, dy);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{city.x()}, civ3::deref(c, dx)));
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{city.y()}, civ3::deref(c, dy)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (!direct_at<map::in_bounds>(c, depth, map, x, y)) continue;
		if (direct_at<map::tile_at>(c, depth, x, y).get_landmass(c) != home) continue;
		if (static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index_of(map, wx, wy)).get_territory(c)) != u32(u.owner()))
			continue;
		if (connected(city, x, y)) continue;
		const int32_t r = direct_at<tile::resource_visible_to>(c, depth, direct_at<map::tile>(c, depth, map, index_of(map, wx, wy)), u.owner());
		if (r == -1 || !direct_at<biq::resource::is_tradable>(c, depth, good(c, r)) || direct_at<cities::has_resource>(c, depth, city, r)) continue;
		if (direct_at<players::route_workers_to>(c, depth, p, x, y) != 0) continue;
		if (path(cx(), cy(), x, y, path_road, length) > 0 && civ3::deref(c, length) < best)
			best = civ3::deref(c, length), bx = x, by = y;
	}
	if (direct_at<map::in_bounds>(c, depth, map, bx, by)) {
		if (may_road(city, true)) {
			if (at(bx, by) &&
			    ((job_tech(job_road) && job_resources(job_road, bx, by)) || (job_tech(job_railroad) && job_resources(job_railroad, bx, by))) &&
			    from_unit(cx(), cy(), path_route, gaddr<int32_t>(nullptr)) > 0) {
				const int32_t s = job_tech(job_railroad) && job_resources(job_railroad, bx, by) ? state_railroad_to : state_road_to;
				u.ai_city() = city.id();
				escortee_none();
				state(s);
				u.goto_x() = cx(), u.goto_y() = cy();
				return;
			}
			if (connected(city, u.x(), u.y()) && from_unit(bx, by, path_route, gaddr<int32_t>(nullptr)) > 0) {
				const int32_t s = rail_or_road(city);
				u.ai_city() = city.id();
				escortee_none();
				state(s);
				u.goto_x() = bx, u.goto_y() = by;
				return;
			}
			if (!civ3::direct_at<civ3::net::is_multiplayer>(c, depth) && from_unit(cx(), cy(), path_go, gaddr<int32_t>(nullptr)) > 0) {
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
	    !static_cast<uint8_t>(civ3::direct_at<civ3::map::near_fresh_water>(c, depth, civ3::the_map(c),
	        cx(), cy(), true)) &&
	    !(u.status() & status_keep_terrain)) {
		const int32_t was = u.ai_city();
		u.ai_city() = city.id();
		escortee_none();
		state(state_irrigate_to);
		if (orders() || u.state() != 0) return;
		u.ai_city() = was;
	}
	if (static_cast<uint8_t>(city.has_polluted_tile_at(c, depth))) {
		escortee_none();
		state(state_stay);
		if (orders() || u.state() != 0) {
			u.ai_city() = -1;
			return;
		}
	}

	// The city's best tile, unless it is a free one of no pollution that
	// the city cannot work yet.
	const int32_t mine = city.best_worker_tile_at(c, depth, u, terrain_flag(u));
	bool skip = false;
	if (mine != 0) {
		direct_at<map::neighbor_offset>(c, depth, mine, dx, dy);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{city.x()}, civ3::deref(c, dx)));
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{city.y()}, civ3::deref(c, dy)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x < map.width() && y < map.height()) {
			const int32_t index = index_of(map, wx, wy);
			if (direct_at<map::tile>(c, depth, map, index).city_area() == -1 &&
			    !static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index).has_pollution_or_craters(c, 0))) {
				const int32_t size = city.population().size(), id = city.id();
				const int32_t capital = civ3::player(c, u32(int32_t{city.owner()})).capital();
				const int32_t workable = city.tiles_without_jobs_at(c, depth, terrain_flag(u));
				if (plus(plus(id == capital ? 1 : 0, 1), size) < workable) skip = true;
			}
			if (!skip) {
				if (at(x, y)) {
					u.ai_city() = city.id();
					escortee_none();
					state(city.instruct_worker_at(c, depth, u.x(), u.y(), terrain_flag(u), Unit::none(c)));
					return;
				}
				if (from_unit(x, y, path_go, gaddr<int32_t>(nullptr)) > 0) {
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
		if (r == -1 || !direct_at<biq::resource::is_tradable>(c, depth, good(c, r))) return false;
		if (direct_at<players::route_workers_to>(c, depth, p, tx, ty) != 0) return false;
		if (path(cx(), cy(), tx, ty, path_road, length) <= 0) return false;
		if (!direct_at<cities::has_resource>(c, depth, city, r)) civ3::deref(c, length) = civ3::deref(c, length) / 2;
		if (civ3::deref(c, length) < best) bx = tx, by = ty, best = civ3::deref(c, length);
		return false;
	});
	if (in_map(map, bx, by) && may_road(city, true)) {
		if (connected(city, u.x(), u.y()) && from_unit(bx, by, path_route, gaddr<int32_t>(nullptr)) > 0) {
			const int32_t s = job_tech(job_railroad) && job_resources(job_railroad, cx(), cy()) ? state_railroad_to : state_road_to;
			u.ai_city() = -1;
			escortee_none();
			state(s);
			u.goto_x() = bx, u.goto_y() = by;
			return;
		}
		if (from_unit(cx(), cy(), path_go, gaddr<int32_t>(nullptr)) > 0) {
			u.ai_city() = city.id();
			go_to(cx(), cy());
			return;
		}
	}

	// A road to another of its owner's cities on the landmass that is not
	// connected to its own, else to a foreign one at peace whose capital is
	// not connected to its owner's.
	best = 9999;
	City target{c, 0};
	const IdList cities = the_city_list(c);
	const auto connected_city = [&](City a) {
		return int32_t{direct_at<map::tile>(c, depth, map, index_of(map, int32_t{a.x()}, int32_t{a.y()})).connected_city()[u32(u.owner())]};
	};
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City other = find_city(cities, i);
		if (!other) continue;
		if (direct_at<map::tile>(c, depth, map, index_of(map, int32_t{other.x()}, int32_t{other.y()})).get_landmass(c) != home) continue;
		if (other == city || other.owner() != u32(u.owner())) continue;
		if (connected_city(city) == connected_city(other)) continue;
		if (direct_at<players::route_workers_to>(c, depth, p, int32_t{other.x()}, int32_t{other.y()}) != 0) continue;
		if (path(cx(), cy(), int32_t{other.x()}, int32_t{other.y()}, path_road, length) > 0 && civ3::deref(c, length) < best)
			best = civ3::deref(c, length), target = other;
	}
	if (!target) {
		for (int32_t i = 0; i <= cities.last(); ++i) {
			const City other = find_city(cities, i);
			if (!other) continue;
			if (direct_at<map::tile>(c, depth, map, index_of(map, int32_t{other.x()}, int32_t{other.y()})).get_landmass(c) != home) continue;
			if (other == city || other.owner() == u32(u.owner())) continue;
			if (connected_city(city) == connected_city(other)) continue;
			if (!civ3::direct_at<civ3::cities::reaches_capital>(c, depth,
				city)) continue;
			if (!civ3::direct_at<civ3::cities::reaches_capital>(c, depth,
				other)) continue;
			const uint32_t theirs = other.owner();
			if (civ3::player(c, u32(u.owner())).at_war()[u32(theirs)]) continue;
			if (civ3::player(c, u32(u.owner())).contact()[u32(theirs)] & 0x20) continue;
			const City a{c, cities.object(civ3::player(c, u32(static_cast<int32_t>(theirs))).capital()).as<City>()};
			const City b{c, cities.object(civ3::player(c, u32(u.owner())).capital()).as<City>()};
			if (direct_at<trade_net::connected>(c, depth, net, b, a, -1)) continue;
			if (direct_at<players::route_workers_to_city_on>(c, depth, p, theirs, int32_t{home}) != 0) continue;
			if (path(cx(), cy(), int32_t{other.x()}, int32_t{other.y()}, path_route, length) > 0 && civ3::deref(c, length) < best)
				best = civ3::deref(c, length), target = other;
		}
	}
	if (target && may_road(city, true)) {
		if (connected(city, u.x(), u.y()) && from_unit(int32_t{target.x()}, int32_t{target.y()}, path_route, gaddr<int32_t>(nullptr)) > 0) {
			const int32_t s = job_tech(job_railroad) && job_resources(job_railroad, cx(), cy()) ? state_railroad_to : state_road_to;
			u.ai_city() = -1;
			escortee_none();
			state(s);
			u.goto_x() = int32_t{target.x()}, u.goto_y() = int32_t{target.y()};
			return;
		}
		if (from_unit(cx(), cy(), path_go, gaddr<int32_t>(nullptr)) > 0) {
			u.ai_city() = city.id();
			go_to(cx(), cy());
			return;
		}
	}

	// The best tile of another of its owner's cities with fewer than three
	// units of its own.
	best = 9999, bx = -1, by = -1;
	target = City{c, 0};
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City other = find_city(cities, i);
		if (!other || other.owner() != u32(u.owner())) continue;
		if (direct_at<map::tile>(c, depth, map, index_of(map, int32_t{other.x()}, int32_t{other.y()})).get_landmass(c) != home) continue;
		if (other == city) continue;
		if (static_cast<int32_t>(other.supported_units_at(c, depth)) >= 3) continue;
		const int32_t n = other.best_worker_tile_at(c, depth, u, terrain_flag(u));
		if (n == 0) continue;
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t wx = direct_at<map::wrap_x>(c, depth, map, plus(int32_t{other.x()}, civ3::deref(c, dx)));
		const int32_t wy = direct_at<map::wrap_y>(c, depth, map, plus(int32_t{other.y()}, civ3::deref(c, dy)));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map.width() || y >= map.height()) continue;
		if (mine != 0) {
			const int32_t index = index_of(map, wx, wy);
			if (direct_at<map::tile>(c, depth, map, index).city_area() == -1 &&
			    !static_cast<uint8_t>(direct_at<map::tile>(c, depth, map, index).has_pollution_or_craters(c, 0))) {
				const int32_t size = other.population().size();
				if (size <= other.tiles_without_jobs_at(c, depth, terrain_flag(u))) continue;
			}
		}
		if (from_unit(x, y, path_road, length) <= 0) continue;
		const int32_t len = times(plus(static_cast<int32_t>(other.supported_units_at(c, depth)), 1),
		                          civ3::deref(c, length));
		civ3::deref(c, length) = len;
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
		return civ3::player(c, u32(u.owner())).cities_on_landmass()[u32(int32_t{home})];
	};
	if (!human(c, owner) && on_landmass() > 1 && static_cast<uint8_t>(civ3::direct_at<civ3::cities::reaches_capital>(c,
		depth, city))) {
		best = 9999, bx = -1, by = -1;
		each_tile([&](int32_t x, int32_t y) {
			if (tile(x, y).get_features(c) & (1u << 17)) return false;
			const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
			if (static_cast<uint32_t>(civ3::direct_at<civ3::map::colony_blocked>(c, depth, civ3::the_map(c), tx, ty, u.owner())) != 0) return false;
			const int32_t r = visible_resource(x, y);
			if (r == -1 || !direct_at<biq::resource::is_strategic>(c, depth, good(c, r)) || direct_at<cities::has_resource>(c, depth, city, r)) return false;
			if (direct_at<players::route_workers_to>(c, depth, p, tx, ty) != 0) return false;
			if (path(cx(), cy(), tx, ty, path_road, length) > 0 && civ3::deref(c, length) < best)
				best = civ3::deref(c, length), by = ty, bx = tx;
			return false;
		});
		if (in_map(map, bx, by) &&
		    ((job_tech(job_road) && job_resources(job_road, cx(), cy())) ||
		     static_cast<uint8_t>(civ3::direct_at<civ3::units::can_build_railroad_at>(c, depth,
		         u, cx(), cy())))) {
			if (connected(city, u.x(), u.y()) && from_unit(bx, by, path_route, gaddr<int32_t>(nullptr)) > 0) {
				u.ai_city() = city.id();
				escortee_none();
				state(state_road_to_strategic);
				u.goto_x() = bx, u.goto_y() = by;
				return;
			}
			if (from_unit(cx(), cy(), path_go, gaddr<int32_t>(nullptr)) > 0) {
				u.ai_city() = city.id();
				go_to(cx(), cy());
				return;
			}
		}
	}

	// Its city's best tile again, where its owner has one city or the city
	// few units.
	if (mine != 0 &&
	    (civ3::player(c, u32(u.owner())).city_count() == 1 ||
	     static_cast<int32_t>(city.supported_units_at(c, depth)) < (u.ai_city() == city.id() ? 1 : 0) + 3)) {
		int32_t nx, ny;
		neighbour(mine, int32_t{city.x()}, int32_t{city.y()}, nx, ny);
		const int32_t x = nx & 0xFFFF, y = ny & 0xFFFF;
		if (x < map.width() && y < map.height()) {
			if (at(x, y)) {
				u.ai_city() = city.id();
				escortee_none();
				state(city.instruct_worker_at(c, depth, u.x(), u.y(), terrain_flag(u), Unit::none(c)));
				return;
			}
			if (from_unit(x, y, path_go, gaddr<int32_t>(nullptr)) > 0) {
				u.ai_city() = city.id();
				go_to(x, y);
				return;
			}
		}
	}

	// For an AI, a radar tower on the best defended tile of its
	// territory, the fewer of its radar towers near the better.
	if (!human(c, owner)) {
		int32_t value = 0;
		best = 9999, bx = -1, by = -1;
		each_tile([&](int32_t x, int32_t y) {
			if (!territory(x, y)) return false;
			if (static_cast<uint8_t>(tile(x, y).has_building(c))) return false;
			const int32_t o = u.owner();
			if (o >= 0 && o <= 31 && (tile(x, y).radar_cover() & bit(o))) return false;
			const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
			if (!job_here(job_radar_tower, tx, ty)) return false;
			if (!at(tx, ty) && direct_at<players::workers_at>(c, depth, p, tx, ty) != 0) return false;
			const Tile t = tile(x, y);
			int32_t defence = plus(direct_at<tile::defence_bonus>(c, depth, t), 1000);
			if (static_cast<uint8_t>(t.has_river(c)))
				defence = plus(defence, civ3::the_scenario(c).rules().river_defence_bonus());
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
				if (!static_cast<uint8_t>(tile(nx, ny).has_radar(c, 0))) continue;
				if (static_cast<int32_t>(tile(nx, ny).building_owner(c)) == u.owner())
					radars = plus(radars, k < 0x31 ? 4 : 1);
			}
			const int32_t v = quotient(c, defence, radars, "unit_ai_move_terraformer");
			if (value > v) return false;
			if (at(tx, ty)) {
				bx = tx, by = ty;
				return true;
			}
			if (from_unit(tx, ty, path_go, length) > 0 && (value < v || civ3::deref(c, length) < best))
				best = civ3::deref(c, length), bx = tx, by = ty, value = v;
			return false;
		});
		if (in_map(map, bx, by)) {
			u.ai_city() = -1;
			if (at(bx, by)) {
				escortee_none();
				state(job_state(job_radar_tower));
				return;
			}
			go_to(bx, by);
			return;
		}
	}

	// For an AI with more cities on the landmass, a road to a tradable
	// resource, eight times nearer where its city lacks it.
	if (!human(c, owner) && on_landmass() > 1 && static_cast<uint8_t>(civ3::direct_at<civ3::cities::reaches_capital>(c,
		depth, city))) {
		best = 9999, bx = -1, by = -1;
		each_tile([&](int32_t x, int32_t y) {
			if (tile(x, y).get_features(c) & (1u << 17)) return false;
			const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
			if (static_cast<uint32_t>(civ3::direct_at<civ3::map::colony_blocked>(c, depth, civ3::the_map(c), tx, ty, u.owner())) != 0) return false;
			const int32_t r = visible_resource(x, y);
			if (r == -1 || !direct_at<biq::resource::is_tradable>(c, depth, good(c, r))) return false;
			if (direct_at<players::route_workers_to>(c, depth, p, tx, ty) != 0) return false;
			if (path(cx(), cy(), tx, ty, path_road, length) <= 0) return false;
			if (!direct_at<cities::has_resource>(c, depth, city, r)) civ3::deref(c, length) = civ3::deref(c, length) / 8;
			if (civ3::deref(c, length) < best) by = ty, bx = tx, best = civ3::deref(c, length);
			return false;
		});
		if (in_map(map, bx, by) && may_road(city, true)) {
			if (connected(city, u.x(), u.y()) && from_unit(bx, by, path_route, gaddr<int32_t>(nullptr)) > 0) {
				u.ai_city() = city.id();
				escortee_none();
				state(state_road_to_strategic);
				u.goto_x() = bx, u.goto_y() = by;
				return;
			}
			if (from_unit(cx(), cy(), path_go, gaddr<int32_t>(nullptr)) > 0) {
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
		if (!static_cast<uint8_t>(tile(x, y).is_chokepoint(c))) return false;
		const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
		if (direct_at<map::count_units_at>(c, depth, tx, ty, 3, 1, -1, -1) == 0) return false;
		if (!at(tx, ty) && direct_at<players::workers_at>(c, depth, p, tx, ty) >= 2) return false;
		if (!job_here(job_fortress, tx, ty) && !(job_here(job_barricade, tx, ty) && (worker_actions & can_barricade))) return false;
		if (at(tx, ty)) {
			bx = tx, by = ty;
			return true;
		}
		if (from_unit(tx, ty, path_go, length) > 0) {
			int32_t len = plus(civ3::deref(c, length), 1);
			civ3::deref(c, length) = len;
			len = times(plus(direct_at<map::count_units_at>(c, depth, tx, ty, 2, 0xc, -1, -1), 1), len);
			civ3::deref(c, length) = len;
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
			int32_t len = plus(civ3::deref(c, length), 1);
			civ3::deref(c, length) = len;
			len = times(plus(direct_at<map::count_units_at>(c, depth, tx, ty, 2, 0xc, -1, -1), 1), len);
			civ3::deref(c, length) = len;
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
		if (from_unit(cx(), cy(), path_go, gaddr<int32_t>(nullptr)) > 0) {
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
	civ3::direct_at<civ3::units::skip_turn>(c, depth, u);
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

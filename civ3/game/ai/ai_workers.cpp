// Worker automation: the city's choice of a worker's job on a tile (its slot
// 0x3c) and of the tile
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

#include "civ3/game/map_yields.h"
#include "civ3/globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/map_queries.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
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
#include "civ3/game/state.h"

#include <climits>

namespace {
namespace source_literals {

CIV3_LITERAL(float_1_commerce, float, 0x1.0000000000000p+0f);
CIV3_LITERAL(float_4_irrigation, float, 0x1.0000000000000p+2f);
CIV3_LITERAL(float_4_mining, float, 0x1.0000000000000p+2f);

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TradeNet;
using civ3::Unit;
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

bool human(civ3::GameState& rules_state, int32_t q) { return civ3::game::player_is_human(rules_state, civ3::player(rules_state, q)->id); }
bool in_map(const Map* map, int32_t x, int32_t y) { return x >= 0 && x < map->width && y >= 0 && y < map->height; }
// The value the original pushes for a worker's freedom to change terrain:
// the unit's status shifted right by 4 with its low byte 1 where bit 4 is
// clear, else 0; its callees test the low byte.
uint32_t terrain_flag(Unit* u) {
	const uint32_t s = u->status >> 4;
	return (s & 0xFFFFFF00u) | ((~s) & 1);
}
int32_t terrain_kind(Tile* t) { return static_cast<int32_t>(t->terrain_type()); }

} // namespace

// Whether changing a tile's terrain from `kind` to `to` pays: with `exact`,
// where what the tile yields after it (the new terrain's food, shields,
// commerce, its best of irrigation and mining and its road, and grassland's
// extra shield from feature 16) beats what it yields now (as the tile's methods give it),
// or equals it with more food and irrigation; else where it doubles it.
bool civ3::City::terraform_pays(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t kind, int32_t to, bool exact) {
	Map* map = &rules_state.scenario.map;
	const int32_t index = map->tile_index(x, y);
	const auto tile = [&] { return map->tile(rules_state, index); };
	Tile* t = tile();
	int32_t grassland_shield = kind == Tile::grassland && static_cast<uint8_t>(tile()->has_feature_16()) ? 1 : 0;
	const int32_t mining = t->mining_bonus(rules_state);
	int32_t best;
	if (t->irrigation_bonus(rules_state) > mining) best = t->irrigation_bonus(rules_state);
	else best = t->mining_bonus(rules_state);
	int32_t now = t->road_bonus(rules_state);
	now = now + t->base_commerce(rules_state);
	int32_t sum = t->base_shields(rules_state) + best;
	sum = sum + now;
	now = t->base_food(rules_state) + sum + grassland_shield;
	grassland_shield = to == Tile::grassland && static_cast<uint8_t>(tile()->has_feature_16()) ? 1 : 0;
	biq::Terrain* r = civ3::scenario::terrain(rules_state, to);
	const int32_t irrigation = r->irrigation_bonus;
	const int32_t better = irrigation > r->mining_bonus ? irrigation : r->mining_bonus;
	const int32_t after = r->commerce + r->shields + r->road_bonus + r->food + better + grassland_shield;
	if (!exact) return after >= now * 2;
	if (after > now) return true;
	if (after != now) return false;
	biq::Terrain* was = civ3::scenario::terrain(rules_state, kind);
	return r->food + irrigation > was->food + was->irrigation_bonus;
}

// Whether irrigating (x, y) pays more than mining it, for the city's
// owner: the irrigation's and mining's food and shields (times the
// executable's 4.0, on the x87), a tile it may not irrigate counting none;
// where they are equal, by its mine or irrigation, the government's tile
// penalty, the food that a citizen eats and the tile's diagonal neighbours,
// whose own choice on a tile of even y it asks again. `kind` is not read.
bool civ3::City::prefers_irrigation(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t kind, uint32_t exact) {
	City* city = this;
	(void)kind;
	Map* map = &rules_state.scenario.map;
	Tile* t = map->tile_at(rules_state, x, y);
	int32_t irrigation = civ3::ftol(static_cast<double>(t->irrigation_bonus(rules_state)) *
	                                static_cast<double>(::source_literals::float_4_irrigation.get()));
	int32_t food_extra = irrigation;
	const uint8_t owner = city->owner;
	if (!static_cast<uint8_t>(t->has_irrigation(0)) &&
	    !civ3::player(rules_state, owner)->can_do_worker_job(rules_state, job_irrigate, x, y, false))
		food_extra = 0, irrigation = 0;
	const int32_t mining =
		civ3::ftol(static_cast<double>(t->mining_bonus(rules_state)) *
		           static_cast<double>(::source_literals::float_4_mining.get()));
	if (irrigation <= 0) return false;
	if (irrigation > mining) return true;
	if (irrigation != mining) return false;
	if (static_cast<uint8_t>(t->has_mine(0))) return false;
	if (static_cast<uint8_t>(t->has_irrigation(0))) return true;
	const int32_t resource = static_cast<int32_t>(t->get_resource());
	int32_t food = t->base_food(rules_state);
	if (resource != -1) food = food + civ3::scenario::resource(rules_state, resource)->food;
	int32_t shields = t->base_shields(rules_state);
	if (resource != -1) shields = shields + civ3::scenario::resource(rules_state, resource)->shields;
	if (terrain_kind(map->tile_at(rules_state, x, y)) == Tile::grassland &&
	    static_cast<uint8_t>(map->tile_at(rules_state, x, y)->has_feature_16()))
		++shields;
	const int32_t government = civ3::player(rules_state, int32_t{city->owner})->government;
	if (rules_state.scenario.governments[government].tile_penalty != 0 && food <= 2 &&
	    food + food_extra > 2) {
		if (shields > 2) return false;
		if (shields + mining <= 2) return false;
	}
	const int32_t eaten = rules_state.scenario.rules.food_per_citizen;
	if (food > eaten) return false;
	if (food < eaten) return true;
	if (shields > 1 || (y & 1)) return true;
	int32_t agree = 0;
	const bool wraps_x = map->wrap_flags & Map::wraps_x, wraps_y = map->wrap_flags & Map::wraps_y;
	for (uint32_t k = 0; k < 4; ++k) {
		const int32_t nx = civ3::map::wrap_coord(::civ3::source_literals::diagonal_dx.get()[k] + x, map->width, wraps_x);
		const int32_t ny = civ3::map::wrap_coord(::civ3::source_literals::diagonal_dy.get()[k] + y, map->height, wraps_y);
		if (!in_map(map, nx, ny)) continue;
		int32_t there = terrain_kind(map->tile_at(rules_state, nx, ny));
		const int32_t to = static_cast<int32_t>(map->tile_at(rules_state, nx, ny)->terrain_rule_70(rules_state));
		if (to != -1 && city->terraform_pays(rules_state, nx, ny, there, to, static_cast<uint8_t>(exact) != 0)) there = to;
		if (city->prefers_irrigation(rules_state, nx, ny, there, exact)) ++agree;
	}
	return agree < 3;
}

// The job a worker should do on (x, y) in the city's area, as the unit's
// state (job + 2), or 0 for none: by the unit's type's worker actions (all
// for no unit), an AI's radar tower, the pollution's clean-up, a
// change of terrain that pays, a road, a railroad, and irrigation or a mine
// by prefers_irrigation, a draw of 1 in 3 where it can do either and has
// neither.
int32_t civ3::City::instruct_worker(civ3::GameState& rules_state, int32_t x, int32_t y, uint32_t exact, Unit* unit) {
	City* city = this;
	const uint32_t actions = unit ? civ3::scenario::unit_type(rules_state, unit->type)->actions[biq::UnitType::worker_actions] : ~0u;
	const auto can = [&](uint32_t a) { return (actions & a) != 0; };
	Map* map = &rules_state.scenario.map;
	const auto tile = [&] { return map->tile_at(rules_state, x, y); };
	if (static_cast<uint8_t>(tile()->is_water())) return 0;
	if (tile()->has_city()) return 0;
	if (rules_state.scenario.map.neighbor_index(int32_t{city->x}, int32_t{city->y}, x, y, area) == -1)
		return 0;
	if (static_cast<uint8_t>(tile()->get_territory()) != city->owner) return 0;
	const int32_t owner = city->owner;
	const auto job = [&](int32_t j) { return civ3::player(rules_state, int32_t{city->owner})->can_do_worker_job(rules_state, j, x, y, false); };
	if (!human(rules_state, owner) && can(can_radar_tower)) {
		bool skip = false;
		if (owner >= 0 && owner < 32 &&
		    (map->tile_at(rules_state, int32_t{city->x}, int32_t{city->y})->radar_cover & civ3::bit(owner)))
			skip = true;
		else if (static_cast<uint8_t>(tile()->has_building()))
			skip = true;
		else if (int32_t o = city->owner; o >= 0 && o < 32 && (tile()->radar_cover & civ3::bit(o)))
			skip = true;
		if (!skip && job(job_radar_tower)) return job_state(job_radar_tower);
	}
	if (can(can_clean) && static_cast<uint8_t>(tile()->has_pollution_or_craters(0)) && job(job_clean))
		return job_state(job_clean);
	const int32_t kind = terrain_kind(tile());
	const int32_t to = static_cast<int32_t>(tile()->terrain_rule_70(rules_state));
	if (to != -1 && city->terraform_pays(rules_state, x, y, kind, to, static_cast<uint8_t>(exact) != 0)) {
		bool may;
		if (kind == Tile::forest) may = can(can_clear_forest);
		else if (kind >= Tile::jungle && kind <= Tile::marsh) may = can(can_clear_wetlands);
		else may = !unit;
		const int32_t change = civ3::scenario::terrain(rules_state, kind)->worker_job;
		if (job(change) && may) return job_state(change);
	}
	if (job(job_road) && can(can_road)) return job_state(job_road);
	if (job(job_railroad) && can(can_railroad)) return job_state(job_railroad);
	Tile* t = tile();
	const bool irrigable = job(job_irrigate) && can(can_irrigate);
	const bool minable = job(job_mine) && can(can_mine);
	const bool irrigated = static_cast<uint8_t>(t->has_irrigation(0)) != 0;
	const bool mined = static_cast<uint8_t>(t->has_mine(0)) != 0;
	// Without `exact` it leaves a tile irrigated or mined as it is.
	if (!static_cast<uint8_t>(exact) && (irrigated || mined)) return 0;
	if ((irrigable || irrigated) && (minable || mined)) {
		if (city->prefers_irrigation(rules_state, x, y, kind, exact)) return irrigated ? 0 : job_state(job_irrigate);
		return mined ? 0 : job_state(job_mine);
	}
	const int32_t draw = rules_state.game.random.draw(3) & 0xFFFF;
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
int32_t civ3::City::best_worker_tile(civ3::GameState& rules_state, Unit* unit, uint32_t exact) {
	City* city = this;
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage;
	Map* map = &rules_state.scenario.map;
	const int32_t owner = city->owner;
	map->tile_at(rules_state, int32_t{city->x}, int32_t{city->y})->get_landmass();
	int32_t best = 0, choice = 0;
	for (int32_t i = 1; i < area; ++i) {
		map::neighbor_offset(i, dx, dy);
		const int32_t x = map->wrap_x(int32_t{city->x} + (*dx));
		const int32_t y = map->wrap_y(int32_t{city->y} + (*dy));
		Player* p = civ3::player(rules_state, int32_t{city->owner});
		if (unit && !(unit->x == x && unit->y == y) && !(unit->goto_x == x && unit->goto_y == y) &&
		    p->workers_at(rules_state, x, y) > 1)
			continue;
		if (static_cast<uint8_t>(civ3::player(rules_state, int32_t{city->owner})->find_enemy_near(rules_state, static_cast<uint32_t>(x), static_cast<uint32_t>(y), true, true, false, true, false, scan_worker, static_cast<int32_t*>(nullptr))))
			continue;
		const int32_t job = static_cast<int32_t>(city->instruct_worker(rules_state, x, y, exact, unit));
		if (job == 0) continue;
		if (job == job_state(job_clean)) return i;
		const int32_t index = map->tile_index(x, y);
		int32_t kind = terrain_kind(map->tile(rules_state, index));
		const int32_t to = static_cast<int32_t>(map->tile(rules_state, index)->terrain_rule_70(rules_state));
		if (to != -1 && city->terraform_pays(rules_state, x, y, kind, to, static_cast<uint8_t>(exact) != 0)) kind = to;
		const bool irrigate = city->prefers_irrigation(rules_state, x, y, kind, exact);
		const bool mine = !irrigate && map->tile(rules_state, index)->mining_bonus(rules_state) > 0;
		int32_t v = 0;
		if (job == job_state(job_radar_tower)) {
			int32_t defence = civ3::scenario::terrain(rules_state, kind)->defence_bonus + 1000;
			if (static_cast<uint8_t>(map->tile(rules_state, index)->has_river()))
				defence = defence + rules_state.scenario.rules.river_defence_bonus;
			int32_t radars = 1;
			const bool wraps_x = map->wrap_flags & Map::wraps_x, wraps_y = map->wrap_flags & Map::wraps_y;
			for (int32_t k = 0; k < 0x51; ++k) {
				map::neighbor_offset(k, dx, dy);
				const int32_t rx = civ3::map::wrap_coord(x + (*dx), map->width, wraps_x);
				const int32_t ry = civ3::map::wrap_coord(y + (*dy), map->height, wraps_y);
				if (!in_map(map, rx, ry)) continue;
				Tile* r = map->tile_at(rules_state, rx, ry);
				if (!static_cast<uint8_t>(r->has_radar(0))) continue;
				if (static_cast<int32_t>(map->tile_at(rules_state, rx, ry)->building_owner(rules_state)) !=
				    int32_t{city->owner})
					continue;
				radars = radars + (k < 0x31 ? 4 : 1);
			}
			v = civ3::checked_div(defence, radars, "City::best_worker_tile");
		}
		const auto weighted = [](int32_t yield, float first, float second, int32_t base) {
			const double weight = static_cast<double>(yield) * first * second;
			return civ3::ftol(weight + static_cast<double>(base));
		};
		const int32_t food = map->food_yield_at(rules_state, x, y, kind, owner, irrigate, city);
		v = weighted(food, ::source_literals::float_4_irrigation, ::civ3::source_literals::float_1_4, v);
		const int32_t shields = map->shield_yield_at(rules_state, x, y, kind, owner, mine, city);
		v = weighted(shields, ::source_literals::float_4_mining, ::civ3::source_literals::float_1_1, v);
		const int32_t commerce = map->commerce_yield_at(rules_state, x, y, kind, owner, 1, city);
		v = weighted(commerce, ::source_literals::float_1_commerce, 1.0f, v);
		if (irrigate && !static_cast<uint8_t>(rules_state.scenario.map.near_fresh_water(int32_t{city->x}, int32_t{city->y}, true))) {
			if (rules_state.scenario.map.near_fresh_water(x, y, true) ||
			    civ3::player(rules_state, int32_t{city->owner})->knows_tech_with_flags(rules_state, tech_flag_irrigation))
				v = v + v;
		}
		if (v > best) best = v, choice = i;
	}
	return choice;
}

// Its terraformers on (x, y) or bound for it by the go-to (states 0x10 and
// 0x16 to 0x19).
int32_t civ3::Player::workers_at(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	IdList* list = &rules_state.unit_list;
	int32_t n = 0;
	for (int32_t i = 0; i <= list->last; ++i) {
		Unit* u = find_unit(list, i);
		if (!u || u->owner != p->id || !(civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & (1u << 12))) continue;
		const int32_t s = u->state;
		if ((u->x == x && u->y == y) ||
		    ((s == state_goto || s == 0x16 || s == 0x17 || s == 0x18 || s == 0x19) && u->goto_x == x && u->goto_y == y))
			++n;
	}
	return n;
}

// Its terraformers, or units of worker action 2 [guess: road], building a
// route to (x, y) (states 0x11 to 0x13 and 0x15).
int32_t civ3::Player::route_workers_to(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Player* p = this;
	IdList* list = &rules_state.unit_list;
	int32_t n = 0;
	for (int32_t i = 0; i <= list->last; ++i) {
		Unit* u = find_unit(list, i);
		if (!u || u->owner != p->id) continue;
		biq::UnitType* t = civ3::scenario::unit_type(rules_state, u->type);
		if (!(t->ai_strategies & (1u << 12)) && !(t->actions[2] & can_road)) continue;
		const int32_t s = u->state;
		if ((s == state_road_to || s == state_railroad_to || s == state_road_to_strategic || s == 0x15) &&
		    u->goto_x == x && u->goto_y == y)
			++n;
	}
	return n;
}

// Its terraformers building a road or railroad (states 0x11, 0x12, 0x15)
// to a city of `owner` on the landmass.
int32_t civ3::Player::route_workers_to_city_on(civ3::GameState& rules_state, uint32_t owner, int32_t landmass) {
	Player* p = this;
	IdList* list = &rules_state.unit_list;
	Map* map = &rules_state.scenario.map;
	int32_t n = 0;
	for (int32_t i = 0; i <= list->last; ++i) {
		Unit* u = find_unit(list, i);
		if (!u || u->owner != p->id || !(civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & (1u << 12))) continue;
		const int32_t s = u->state;
		if (s != state_road_to && s != state_railroad_to && s != 0x15) continue;
		City* city = map::city_at(rules_state, u->goto_x, u->goto_y);
		if (!city || static_cast<uint32_t>(city->owner) != owner) continue;
		if (int32_t{map->tile_at(rules_state, int32_t{city->x}, int32_t{city->y})->get_landmass()} == landmass) ++n;
	}
	return n;
}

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
void civ3::Unit::ai_move_terraformer(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t length_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t* const dx = &dx_storage, *dy = &dy_storage, *length = &length_storage;
	Map* map = &rules_state.scenario.map;
	TradeNet* net = &rules_state.trade_net;
	const int32_t owner = u->owner;
	Player* p = civ3::player(rules_state, owner);
	const int16_t home = map::tile_at(rules_state, u->x, u->y)->get_landmass();
	const auto escortee_none = [&] { u->set_escortee(rules_state, -1); };
	const auto state = [&](int32_t s) { u->set_state(rules_state, s); };
	const auto orders = [&] { return static_cast<uint8_t>(u->carry_out_orders(rules_state)) != 0; };
	const auto path = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint32_t flags, int32_t* len) {
		return net->set_unit_path(rules_state, x0, y0, x1, y1, u, owner, flags, len);
	};
	const auto from_unit = [&](int32_t x1, int32_t y1, uint32_t flags, int32_t* len) {
		return path(u->x, u->y, x1, y1, flags, len);
	};
	const auto at = [&](int32_t x, int32_t y) { return u->x == x && u->y == y; };
	const auto tile = [&](int32_t x, int32_t y) { return map->tile_at(rules_state, x, y); };
	const auto territory = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(tile(x, y)->get_territory()) == static_cast<uint32_t>(u->owner);
	};
	const auto go_to = [&](int32_t x, int32_t y) {
		escortee_none();
		state(state_goto);
		u->goto_x = x, u->goto_y = y;
	};
	const auto job_tech = [&](int32_t job) {
		return p->has_tech(rules_state, rules_state.scenario.worker_jobs[job].required_tech);
	};
	const auto job_resources = [&](int32_t job, int32_t x, int32_t y) {
		return p->has_resources_for_job(rules_state, job, x, y);
	};
	const auto job_here = [&](int32_t job, int32_t x, int32_t y) {
		return p->can_do_worker_job(rules_state, job, x, y, false);
	};
	const auto connected = [&](City* city, int32_t x, int32_t y) {
		return static_cast<uint8_t>(rules_state.trade_net.tile_connected(rules_state, city, x, y)) != 0;
	};
	const auto neighbour = [&](int32_t n, int32_t x, int32_t y, int32_t& nx, int32_t& ny) {
		map::neighbor_offset(n, dx, dy);
		nx = civ3::map::wrap_coord((*dx) + x, map->width, map->wrap_flags & Map::wraps_x);
		ny = civ3::map::wrap_coord((*dy) + y, map->height, map->wrap_flags & Map::wraps_y);
	};
	const auto visible_resource = [&](int32_t x, int32_t y) {
		return tile(x, y)->resource_visible_to(rules_state, u->owner);
	};
	const auto may_road = [&](City* city, bool rail_too) {
		const int32_t cx = city->x, cy = city->y;
		if (job_tech(job_road) && job_resources(job_road, cx, cy)) return true;
		return rail_too && job_tech(job_railroad) && job_resources(job_railroad, cx, cy);
	};
	const auto rail_or_road = [&](City* city) {
		return job_tech(job_railroad) && job_resources(job_railroad, int32_t{city->x}, int32_t{city->y}) ? state_railroad_to : state_road_to;
	};
	// A scan of the map's tiles of its landmass.
	const auto each_tile = [&](auto&& visit) {
		const int32_t count = static_cast<uint16_t>(map->tile_count);
		for (int32_t i = 0; i < count; ++i) {
			const int32_t half = map->width >> 1;
			if (half == 0) divide_error("Unit::ai_move_terraformer");
			const int32_t y = static_cast<int32_t>(static_cast<int64_t>(i) / half);
			const int32_t x = static_cast<int32_t>((static_cast<int64_t>(i) % half) * 2 + (y & 1));
			if (tile(x, y)->get_landmass() != home) continue;
			if (visit(x, y)) break;
		}
	};

	// An enemy near: an AI's worker outside its territory, far from its
	// cities, disbands; else it waits and fortifies.
	// The original pushes its `sete cl` over what has_ability left in the
	// rest of ecx, which the scan does not read.
	const bool defends = u->has_ability(rules_state, biq::UnitType::hidden_nationality);
	const bool without = !defends;
	if (static_cast<uint8_t>(p->find_enemy_near(rules_state, static_cast<uint32_t>(u->x), static_cast<uint32_t>(u->y), true, without, false, true, false, scan_worker, static_cast<int32_t*>(nullptr)))) {
		if (!human(rules_state, owner) && !territory(u->x, u->y)) {
			civ3::map::nearest_city(rules_state, u->x, u->y, u->owner, int32_t{home}, -1, -1, nullptr);
			const int32_t reach = u->race != civ3::player(rules_state, u->owner)->race ? 4 : 6;
			if (rules_state.nearest_city_steps > reach) {
				u->disband(rules_state);
				return;
			}
		}
		u->set_escortee(rules_state, -1);
		state(state_wait);
		if (orders() || u->state != 0) {
			u->ai_city = -1;
			return;
		}
		u->ai_city = -1;
		escortee_none();
		state(state_fortify);
		return;
	}
	City* city{static_cast<City*>(rules_state.city_list.object(u->ai_city))};
	if (!city) {
		city = (civ3::map::nearest_city(rules_state, u->x, u->y, u->owner, int32_t{home}, -1, -1, nullptr));
		if (!city) {
			u->ai_city = -1;
			if (human(rules_state, owner) || civ3::player(rules_state, u->owner)->city_count < 1) {
				u->ai_city = -1;
				escortee_none();
				state(state_fortify);
				return;
			}
			u->disband(rules_state);
			return;
		}
	}
	const auto cx = [&] { return int32_t{city->x}; };
	const auto cy = [&] { return int32_t{city->y}; };
	int32_t best = 9999, bx = -1, by = -1;

	// A road from the city to a tradable resource it lacks in its reach.
	const auto reach = [&] {
		const int32_t side = city->culture_level * 2 + 1;
		return side * side;
	};
	for (int32_t i = 1; i < reach(); ++i) {
		map::neighbor_offset(i, dx, dy);
		const int32_t wx = map->wrap_x(int32_t{city->x} + (*dx));
		const int32_t wy = map->wrap_y(int32_t{city->y} + (*dy));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (!map->in_bounds(x, y)) continue;
		if (map::tile_at(rules_state, x, y)->get_landmass() != home) continue;
		if (static_cast<uint8_t>(map->tile_at(rules_state, wx, wy)->get_territory()) != static_cast<uint32_t>(u->owner))
			continue;
		if (connected(city, x, y)) continue;
		const int32_t r = map->tile_at(rules_state, wx, wy)->resource_visible_to(rules_state, u->owner);
		if (r == -1 || !civ3::scenario::resource(rules_state, r)->is_tradable() || city->has_resource(rules_state, r)) continue;
		if (p->route_workers_to(rules_state, x, y) != 0) continue;
		if (path(cx(), cy(), x, y, path_road, length) > 0 && (*length) < best)
			best = (*length), bx = x, by = y;
	}
	if (map->in_bounds(bx, by)) {
		if (may_road(city, true)) {
			if (at(bx, by) &&
			    ((job_tech(job_road) && job_resources(job_road, bx, by)) || (job_tech(job_railroad) && job_resources(job_railroad, bx, by))) &&
			    from_unit(cx(), cy(), path_route, static_cast<int32_t*>(nullptr)) > 0) {
				const int32_t s = job_tech(job_railroad) && job_resources(job_railroad, bx, by) ? state_railroad_to : state_road_to;
				u->ai_city = city->id;
				escortee_none();
				state(s);
				u->goto_x = cx(), u->goto_y = cy();
				return;
			}
			if (connected(city, u->x, u->y) && from_unit(bx, by, path_route, static_cast<int32_t*>(nullptr)) > 0) {
				const int32_t s = rail_or_road(city);
				u->ai_city = city->id;
				escortee_none();
				state(s);
				u->goto_x = bx, u->goto_y = by;
				return;
			}
			if (!civ3::net::is_multiplayer() && from_unit(cx(), cy(), path_go, static_cast<int32_t*>(nullptr)) > 0) {
				u->ai_city = city->id;
				go_to(cx(), cy());
				return;
			}
		}
	}

	// Irrigation toward water for a city short of food, where irrigation
	// needs water and the worker may change terrain.
	if (!p->knows_tech_with_flags(rules_state, tech_flag_irrigation) &&
	    city->yields[City::food_surplus] < food_surplus_low && city->requires_improvement_to_grow(rules_state) == -1 &&
	    !static_cast<uint8_t>(rules_state.scenario.map.near_fresh_water(cx(), cy(), true)) &&
	    !(u->status & status_keep_terrain)) {
		const int32_t was = u->ai_city;
		u->ai_city = city->id;
		escortee_none();
		state(state_irrigate_to);
		if (orders() || u->state != 0) return;
		u->ai_city = was;
	}
	if (static_cast<uint8_t>(city->has_polluted_tile(rules_state))) {
		escortee_none();
		state(state_stay);
		if (orders() || u->state != 0) {
			u->ai_city = -1;
			return;
		}
	}

	// The city's best tile, unless it is a free one of no pollution that
	// the city cannot work yet.
	const int32_t mine = city->best_worker_tile(rules_state, u, terrain_flag(u));
	bool skip = false;
	if (mine != 0) {
		map::neighbor_offset(mine, dx, dy);
		const int32_t wx = map->wrap_x(int32_t{city->x} + (*dx));
		const int32_t wy = map->wrap_y(int32_t{city->y} + (*dy));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x < map->width && y < map->height) {
			const int32_t index = map->tile_index(wx, wy);
			if (map->tile(rules_state, index)->city_area == -1 &&
			    !static_cast<uint8_t>(map->tile(rules_state, index)->has_pollution_or_craters(0))) {
				const int32_t size = city->population.size, id = city->id;
				const int32_t capital = civ3::player(rules_state, int32_t{city->owner})->capital;
				const int32_t workable = city->tiles_without_jobs(rules_state, terrain_flag(u));
				if ((id == capital ? 1 : 0) + 1 + size < workable) skip = true;
			}
			if (!skip) {
				if (at(x, y)) {
					u->ai_city = city->id;
					escortee_none();
					state(city->instruct_worker(rules_state, u->x, u->y, terrain_flag(u), nullptr));
					return;
				}
				if (from_unit(x, y, path_go, static_cast<int32_t*>(nullptr)) > 0) {
					u->ai_city = city->id;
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
		if (r == -1 || !civ3::scenario::resource(rules_state, r)->is_tradable()) return false;
		if (p->route_workers_to(rules_state, tx, ty) != 0) return false;
		if (path(cx(), cy(), tx, ty, path_road, length) <= 0) return false;
		if (!city->has_resource(rules_state, r)) (*length) = (*length) / 2;
		if ((*length) < best) bx = tx, by = ty, best = (*length);
		return false;
	});
	if (in_map(map, bx, by) && may_road(city, true)) {
		if (connected(city, u->x, u->y) && from_unit(bx, by, path_route, static_cast<int32_t*>(nullptr)) > 0) {
			const int32_t s = job_tech(job_railroad) && job_resources(job_railroad, cx(), cy()) ? state_railroad_to : state_road_to;
			u->ai_city = -1;
			escortee_none();
			state(s);
			u->goto_x = bx, u->goto_y = by;
			return;
		}
		if (from_unit(cx(), cy(), path_go, static_cast<int32_t*>(nullptr)) > 0) {
			u->ai_city = city->id;
			go_to(cx(), cy());
			return;
		}
	}

	// A road to another of its owner's cities on the landmass that is not
	// connected to its own, else to a foreign one at peace whose capital is
	// not connected to its owner's.
	best = 9999;
	City* target = nullptr;
	IdList* cities = &rules_state.city_list;
	const auto connected_city = [&](City* a) {
		return int32_t{map->tile_at(rules_state, int32_t{a->x}, int32_t{a->y})->connected_city[u->owner]};
	};
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* other = find_city(cities, i);
		if (!other) continue;
		if (map->tile_at(rules_state, int32_t{other->x}, int32_t{other->y})->get_landmass() != home) continue;
		if (other == city || other->owner != static_cast<uint32_t>(u->owner)) continue;
		if (connected_city(city) == connected_city(other)) continue;
		if (p->route_workers_to(rules_state, int32_t{other->x}, int32_t{other->y}) != 0) continue;
		if (path(cx(), cy(), int32_t{other->x}, int32_t{other->y}, path_road, length) > 0 && (*length) < best)
			best = (*length), target = other;
	}
	if (!target) {
		for (int32_t i = 0; i <= cities->last; ++i) {
			City* other = find_city(cities, i);
			if (!other) continue;
			if (map->tile_at(rules_state, int32_t{other->x}, int32_t{other->y})->get_landmass() != home) continue;
			if (other == city || other->owner == static_cast<uint32_t>(u->owner)) continue;
			if (connected_city(city) == connected_city(other)) continue;
			if (!city->reaches_capital(rules_state)) continue;
			if (!other->reaches_capital(rules_state)) continue;
			const uint32_t theirs = other->owner;
			if (civ3::player(rules_state, u->owner)->at_war[static_cast<int32_t>(theirs)]) continue;
			if (civ3::player(rules_state, u->owner)->contact[static_cast<int32_t>(theirs)] & 0x20) continue;
			City* a{static_cast<City*>(cities->object(civ3::player(rules_state, static_cast<int32_t>(theirs))->capital))};
			City* b{static_cast<City*>(cities->object(civ3::player(rules_state, u->owner)->capital))};
			if (net->connected(b, a, -1)) continue;
			if (p->route_workers_to_city_on(rules_state, theirs, int32_t{home}) != 0) continue;
			if (path(cx(), cy(), int32_t{other->x}, int32_t{other->y}, path_route, length) > 0 && (*length) < best)
				best = (*length), target = other;
		}
	}
	if (target && may_road(city, true)) {
		if (connected(city, u->x, u->y) && from_unit(int32_t{target->x}, int32_t{target->y}, path_route, static_cast<int32_t*>(nullptr)) > 0) {
			const int32_t s = job_tech(job_railroad) && job_resources(job_railroad, cx(), cy()) ? state_railroad_to : state_road_to;
			u->ai_city = -1;
			escortee_none();
			state(s);
			u->goto_x = int32_t{target->x}, u->goto_y = int32_t{target->y};
			return;
		}
		if (from_unit(cx(), cy(), path_go, static_cast<int32_t*>(nullptr)) > 0) {
			u->ai_city = city->id;
			go_to(cx(), cy());
			return;
		}
	}

	// The best tile of another of its owner's cities with fewer than three
	// units of its own.
	best = 9999, bx = -1, by = -1;
	target = nullptr;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* other = find_city(cities, i);
		if (!other || other->owner != static_cast<uint32_t>(u->owner)) continue;
		if (map->tile_at(rules_state, int32_t{other->x}, int32_t{other->y})->get_landmass() != home) continue;
		if (other == city) continue;
		if (static_cast<int32_t>(other->supported_units(rules_state)) >= 3) continue;
		const int32_t n = other->best_worker_tile(rules_state, u, terrain_flag(u));
		if (n == 0) continue;
		map::neighbor_offset(n, dx, dy);
		const int32_t wx = map->wrap_x(int32_t{other->x} + (*dx));
		const int32_t wy = map->wrap_y(int32_t{other->y} + (*dy));
		const int32_t x = wx & 0xFFFF, y = wy & 0xFFFF;
		if (x >= map->width || y >= map->height) continue;
		if (mine != 0) {
			const int32_t index = map->tile_index(wx, wy);
			if (map->tile(rules_state, index)->city_area == -1 &&
			    !static_cast<uint8_t>(map->tile(rules_state, index)->has_pollution_or_craters(0))) {
				const int32_t size = other->population.size;
				if (size <= other->tiles_without_jobs(rules_state, terrain_flag(u))) continue;
			}
		}
		if (from_unit(x, y, path_road, length) <= 0) continue;
		const int32_t len = ((static_cast<int32_t>(other->supported_units(rules_state))) + 1) * (*length);
		(*length) = len;
		if (len < best) bx = x, by = y, best = len, target = other;
	}
	if (target) {
		u->ai_city = target->id;
		go_to(bx, by);
		return;
	}

	// For an AI with more cities on the landmass, a road to a strategic
	// resource its city lacks.
	const auto on_landmass = [&] {
		return civ3::player(rules_state, u->owner)->cities_on_landmass[int32_t{home}];
	};
	if (!human(rules_state, owner) && on_landmass() > 1 && static_cast<uint8_t>(city->reaches_capital(rules_state))) {
		best = 9999, bx = -1, by = -1;
		each_tile([&](int32_t x, int32_t y) {
			if (tile(x, y)->get_features() & (1u << 17)) return false;
			const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
			if (static_cast<uint32_t>(rules_state.scenario.map.colony_blocked(rules_state, tx, ty, u->owner)) != 0) return false;
			const int32_t r = visible_resource(x, y);
			if (r == -1 || !civ3::scenario::resource(rules_state, r)->is_strategic() || city->has_resource(rules_state, r)) return false;
			if (p->route_workers_to(rules_state, tx, ty) != 0) return false;
			if (path(cx(), cy(), tx, ty, path_road, length) > 0 && (*length) < best)
				best = (*length), by = ty, bx = tx;
			return false;
		});
		if (in_map(map, bx, by) &&
		    ((job_tech(job_road) && job_resources(job_road, cx(), cy())) ||
		     static_cast<uint8_t>(u->can_build_railroad_at(rules_state, cx(), cy())))) {
			if (connected(city, u->x, u->y) && from_unit(bx, by, path_route, static_cast<int32_t*>(nullptr)) > 0) {
				u->ai_city = city->id;
				escortee_none();
				state(state_road_to_strategic);
				u->goto_x = bx, u->goto_y = by;
				return;
			}
			if (from_unit(cx(), cy(), path_go, static_cast<int32_t*>(nullptr)) > 0) {
				u->ai_city = city->id;
				go_to(cx(), cy());
				return;
			}
		}
	}

	// Its city's best tile again, where its owner has one city or the city
	// few units.
	if (mine != 0 &&
	    (civ3::player(rules_state, u->owner)->city_count == 1 ||
	     static_cast<int32_t>(city->supported_units(rules_state)) < (u->ai_city == city->id ? 1 : 0) + 3)) {
		int32_t nx, ny;
		neighbour(mine, int32_t{city->x}, int32_t{city->y}, nx, ny);
		const int32_t x = nx & 0xFFFF, y = ny & 0xFFFF;
		if (x < map->width && y < map->height) {
			if (at(x, y)) {
				u->ai_city = city->id;
				escortee_none();
				state(city->instruct_worker(rules_state, u->x, u->y, terrain_flag(u), nullptr));
				return;
			}
			if (from_unit(x, y, path_go, static_cast<int32_t*>(nullptr)) > 0) {
				u->ai_city = city->id;
				go_to(x, y);
				return;
			}
		}
	}

	// For an AI, a radar tower on the best defended tile of its
	// territory, the fewer of its radar towers near the better.
	if (!human(rules_state, owner)) {
		int32_t value = 0;
		best = 9999, bx = -1, by = -1;
		each_tile([&](int32_t x, int32_t y) {
			if (!territory(x, y)) return false;
			if (static_cast<uint8_t>(tile(x, y)->has_building())) return false;
			const int32_t o = u->owner;
			if (o >= 0 && o <= 31 && (tile(x, y)->radar_cover & civ3::bit(o))) return false;
			const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
			if (!job_here(job_radar_tower, tx, ty)) return false;
			if (!at(tx, ty) && p->workers_at(rules_state, tx, ty) != 0) return false;
			Tile* t = tile(x, y);
			int32_t defence = t->defence_bonus(rules_state) + 1000;
			if (static_cast<uint8_t>(t->has_river()))
				defence = defence + rules_state.scenario.rules.river_defence_bonus;
			for (int32_t k = 1; k < 9; ++k) {
				int32_t nx, ny;
				neighbour(k, tx, ty, nx, ny);
				if (in_map(map, nx, ny) && !territory(nx, ny)) defence = defence + 100;
			}
			int32_t radars = 1;
			for (int32_t k = 0; k < 0x51; ++k) {
				int32_t nx, ny;
				neighbour(k, tx, ty, nx, ny);
				if (!in_map(map, nx, ny)) continue;
				if (!static_cast<uint8_t>(tile(nx, ny)->has_radar(0))) continue;
				if (static_cast<int32_t>(tile(nx, ny)->building_owner(rules_state)) == u->owner)
					radars = radars + (k < 0x31 ? 4 : 1);
			}
			const int32_t v = civ3::checked_div(defence, radars, "Unit::ai_move_terraformer");
			if (value > v) return false;
			if (at(tx, ty)) {
				bx = tx, by = ty;
				return true;
			}
			if (from_unit(tx, ty, path_go, length) > 0 && (value < v || (*length) < best))
				best = (*length), bx = tx, by = ty, value = v;
			return false;
		});
		if (in_map(map, bx, by)) {
			u->ai_city = -1;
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
	if (!human(rules_state, owner) && on_landmass() > 1 && static_cast<uint8_t>(city->reaches_capital(rules_state))) {
		best = 9999, bx = -1, by = -1;
		each_tile([&](int32_t x, int32_t y) {
			if (tile(x, y)->get_features() & (1u << 17)) return false;
			const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
			if (static_cast<uint32_t>(rules_state.scenario.map.colony_blocked(rules_state, tx, ty, u->owner)) != 0) return false;
			const int32_t r = visible_resource(x, y);
			if (r == -1 || !civ3::scenario::resource(rules_state, r)->is_tradable()) return false;
			if (p->route_workers_to(rules_state, tx, ty) != 0) return false;
			if (path(cx(), cy(), tx, ty, path_road, length) <= 0) return false;
			if (!city->has_resource(rules_state, r)) (*length) = (*length) / 8;
			if ((*length) < best) by = ty, bx = tx, best = (*length);
			return false;
		});
		if (in_map(map, bx, by) && may_road(city, true)) {
			if (connected(city, u->x, u->y) && from_unit(bx, by, path_route, static_cast<int32_t*>(nullptr)) > 0) {
				u->ai_city = city->id;
				escortee_none();
				state(state_road_to_strategic);
				u->goto_x = bx, u->goto_y = by;
				return;
			}
			if (from_unit(cx(), cy(), path_go, static_cast<int32_t*>(nullptr)) > 0) {
				u->ai_city = city->id;
				go_to(cx(), cy());
				return;
			}
		}
	}

	escortee_none();
	state(state_stay);
	if (orders() || u->state != 0) {
		u->ai_city = -1;
		return;
	}

	// A barricade [guess] on its land of feature 23 where units stand, or a
	// fortress, the nearest, less where workers are at work already.
	const uint32_t worker_actions = civ3::scenario::unit_type(rules_state, u->type)->actions[2];
	best = 9999, bx = -1, by = -1;
	each_tile([&](int32_t x, int32_t y) {
		if (!territory(x, y)) return false;
		if (!static_cast<uint8_t>(tile(x, y)->is_chokepoint())) return false;
		const int32_t tx = x & 0xFFFF, ty = y & 0xFFFF;
		if (map::count_units_at(rules_state, tx, ty, 3, 1, -1, -1) == 0) return false;
		if (!at(tx, ty) && p->workers_at(rules_state, tx, ty) >= 2) return false;
		if (!job_here(job_fortress, tx, ty) && !(job_here(job_barricade, tx, ty) && (worker_actions & can_barricade))) return false;
		if (at(tx, ty)) {
			bx = tx, by = ty;
			return true;
		}
		if (from_unit(tx, ty, path_go, length) > 0) {
			int32_t len = (*length) + 1;
			(*length) = len;
			len = (map::count_units_at(rules_state, tx, ty, 2, 0xc, -1, -1) + 1) * len;
			(*length) = len;
			if (len < best) by = ty, bx = tx, best = len;
		}
		return false;
	});
	if (in_map(map, bx, by)) {
		u->ai_city = -1;
		escortee_none();
		if (!at(bx, by)) {
			state(state_goto);
			u->goto_y = by, u->goto_x = bx;
			return;
		}
		if (job_here(job_barricade, bx, by) && (civ3::scenario::unit_type(rules_state, u->type)->actions[2] & can_barricade)) state(job_state(job_barricade));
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
		if (!at(tx, ty) && p->workers_at(rules_state, tx, ty) >= 2) return false;
		if (!job_here(job_road, tx, ty) && !job_here(job_railroad, tx, ty)) return false;
		if (at(tx, ty)) {
			bx = tx, by = ty;
			return true;
		}
		if (from_unit(tx, ty, path_go, length) > 0) {
			int32_t len = (*length) + 1;
			(*length) = len;
			len = (map::count_units_at(rules_state, tx, ty, 2, 0xc, -1, -1) + 1) * len;
			(*length) = len;
			if (len < best) by = ty, bx = tx, best = len;
		}
		return false;
	});
	if (in_map(map, bx, by)) {
		if (at(bx, by)) {
			const bool rail = job_here(job_railroad, last_x & 0xFFFF, last_y & 0xFFFF);
			u->ai_city = -1;
			escortee_none();
			state(rail ? job_state(job_railroad) : job_state(job_road));
			return;
		}
		u->ai_city = -1;
		go_to(bx, by);
		return;
	}

	// Home: an AI's joins its city, a person's stays; else it goes there,
	// or waits, and fortifies.
	if (at(cx(), cy())) {
		if (!human(rules_state, owner)) {
			if (city->not_capped_or_starving(rules_state)) {
				u->join_city(rules_state, city);
				return;
			}
			u->disband(rules_state);
			return;
		}
		u->ai_city = -1;
	} else {
		if (from_unit(cx(), cy(), path_go, static_cast<int32_t*>(nullptr)) > 0) {
			u->ai_city = city->id;
			go_to(cx(), cy());
			return;
		}
		escortee_none();
		state(state_wait);
		if (orders() || u->state != 0) {
			u->ai_city = -1;
			return;
		}
		u->ai_city = -1;
	}
	escortee_none();
	state(state_fortify);
	u->skip_turn(rules_state);
}


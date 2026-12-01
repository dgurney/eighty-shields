// Automated worker and AI tactical unit orders (irrigate, trade routes, clear, heal, flee, raid, explore).

#include "civ3/game/ai.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::City;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TradeNet;
using civ3::Unit;
using civ3::biq::UnitType;
constexpr uint32_t M32 = 0xFFFFFFFFu;
constexpr int32_t no_orders = Unit::no_orders;
constexpr int32_t irrigation_job = civ3::biq::WorkerJob::irrigation,
                  road_job = civ3::biq::WorkerJob::road, railroad_job = civ3::biq::WorkerJob::railroad,
                  clear_forest_job = civ3::biq::WorkerJob::clear_forest,
                  clear_swamp_job = civ3::biq::WorkerJob::clear_wetlands,
                  clear_pollution_job = civ3::biq::WorkerJob::clear_damage;
constexpr int32_t hills = 5, mountains = 6, forest = 7, jungle = 8, marsh = 9, sea_terrain = 12, ocean_terrain = 13;
constexpr uint32_t clear_flags = 0x21;
constexpr uint32_t site_flags = 0x31, to_site_flags = 0x121, to_city_flags = 0x133;
constexpr uint32_t route_flags = 0x23, to_target_flags = 0x123, to_nearest_flags = 0x101, home_flags = 0x123,
                   abroad_flags = 0x143;
constexpr uint32_t heal_flags = 1, enemy_near_flags = 0x31;
constexpr uint32_t raid_flags = 0x81, pillage_action = 1u << 3;
constexpr uint32_t victory_location_victory = 0x2000, offence_strategy = 0, defence_strategy = 1;
constexpr uint32_t explore_land_flags = 0x21, explore_flags = 1, camp_flags = 0xa1;
constexpr uint32_t sea_tech = 0x2000, ocean_tech = 0x4000, sea_wonder = 1;
constexpr uint32_t irrigates_anywhere = 2;
constexpr int32_t most_points = 9999;

int32_t moves_left_now(civ3::GameState& rules_state, Unit* u) {
	const int32_t v = u->max_move_points(rules_state) - u->moves_used;
	return v < 0 ? 0 : v > most_points ? most_points : v;
}
bool alive_now(civ3::GameState& rules_state, Unit* u) {
	return u->max_hit_points(rules_state) - u->damage > 0;
}
void give_orders(civ3::GameState& rules_state, Unit* u, int32_t state) {
	u->set_state(rules_state, state);
}

Tile* tile_there_unchecked(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	const auto index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return map->tile(rules_state, index);
}

bool can_do_job(civ3::GameState& rules_state, Unit* u, int32_t job, int32_t x, int32_t y) {
	return civ3::player(rules_state, u->owner)->can_do_worker_job(rules_state, job, x, y, false);
}

void step_on(civ3::GameState& rules_state, Unit* u, int32_t step) {
	if (step > 0) {
		if (static_cast<int32_t>(u->step(rules_state, step, false)) == 0) return;
		if (!alive_now(rules_state, u)) return;
	}
	give_orders(rules_state, u, no_orders);
}

int32_t turns_for(civ3::GameState& rules_state, Unit* u, int32_t length) {
	if (length <= 0) return 0;
	const int32_t left = moves_left_now(rules_state, u);
	const int32_t past = length - left + u->max_move_points(rules_state) - 1;
	return past / u->max_move_points(rules_state) + 1;
}

bool holding_place(civ3::GameState& rules_state, Unit* u, bool places) {
	using namespace civ3;
	if (!tile_there_unchecked(rules_state, u->x, u->y)->has_city() &&
	    !(places && static_cast<uint8_t>(tile_there_unchecked(rules_state, u->x, u->y)->has_victory_location())))
		return false;
	if (civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & (1u << defence_strategy)) return units::count_at(rules_state, u, 3, 1, -1, -1) <= 1;
	const int32_t defenders = units::count_at(rules_state, u, 3, 1, -1, -1);
	const int32_t artillery = units::count_at(rules_state, u, 3, 4, -1, -1);
	return static_cast<int32_t>(static_cast<uint32_t>(artillery) + static_cast<uint32_t>(defenders) * 2 + static_cast<uint32_t>(units::count_at(rules_state, u, 3, 0, -1, -1))) <= 2;
}

int32_t path_to(civ3::GameState& rules_state, Unit* u, int32_t x, int32_t y, uint32_t flags) {
	return rules_state.trade_net.set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, flags, static_cast<int32_t*>(nullptr));
}

template <class Kind>
void auto_clear(civ3::GameState& rules_state, Unit* u, Kind kind, int32_t job) {
	int32_t length{};
	Map* map = &rules_state.scenario.map;
	const auto tile_of = [&](int32_t x, int32_t y) { return tile_there_unchecked(rules_state, x, y); };
	const auto landmass = int32_t{static_cast<int16_t>(tile_of(u->x, u->y)->get_landmass())};
	const auto owned = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(tile_of(x, y)->get_territory()) == u->owner;
	};
	if (kind(tile_of(u->x, u->y)) && owned(u->x, u->y)) {
		u->goto_x = -1;
		u->goto_y = -1;
		return u->work_simple_job(rules_state, job);
	}
	if (const int32_t step = static_cast<int8_t>(u->pop_next_move(rules_state))) return step_on(rules_state, u, step);
	TradeNet* net = &rules_state.trade_net;
	for (const bool few_workers : {true, false}) {
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
			const int32_t half = map->width >> 1;
			const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
			const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
			if (int32_t{static_cast<int16_t>(tile_of(x, y)->get_landmass())} != landmass) continue;
			if (!owned(x, y)) continue;
			if (few_workers && !(u->x == x && u->y == y) && !(u->goto_x == x && u->goto_y == y) &&
			    civ3::player(rules_state, u->owner)->workers_at(rules_state, x, y) > 1)
				continue;
			if (!kind(tile_of(x, y))) continue;
			if (net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, clear_flags, &length) <= 0)
				continue;
			const int32_t got = length + 1;
			const int32_t units = civ3::map::count_units_at(rules_state, x, y, 2, 0xc, -1, -1);
			const auto score = static_cast<int32_t>(static_cast<uint32_t>(units + 1) * static_cast<uint32_t>(got));
			length = score;
			if (score >= best) continue;
			best = score;
			bx = x;
			by = y;
		}
		if (bx < 0 || bx >= map->width || by < 0 || by >= map->height) continue;
		u->goto_x = bx;
		u->goto_y = by;
		const int32_t step = path_to(rules_state, u, bx, by, to_site_flags);
		if (step != 0) return step_on(rules_state, u, step);
	}
	give_orders(rules_state, u, no_orders);
}

} // namespace

void civ3::Unit::auto_irrigate(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t length{};
	const auto landmass = int32_t{static_cast<int16_t>(map::tile_at(rules_state, u->x, u->y)->get_landmass())};
	City* city = find_city(&rules_state.city_list, u->ai_city);
	if (!city || city->requires_improvement_to_grow(rules_state) != -1) return give_orders(rules_state, u, no_orders);
	const int32_t cx = city->x, cy = city->y;
	if (!civ3::player(rules_state, u->owner)->knows_tech_with_flags(rules_state, irrigates_anywhere) &&
	    !static_cast<uint8_t>(rules_state.scenario.map.near_fresh_water(cx, cy, true)))
		return give_orders(rules_state, u, no_orders);
	Map* map = &rules_state.scenario.map;
	if (!map->in_bounds(u->goto_x, u->goto_y)) {
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
			const int32_t half = map->width >> 1;
			const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
			const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
			if (int32_t{static_cast<int16_t>(map::tile_at(rules_state, x, y)->get_landmass())} != landmass)
				continue;
			if (!can_do_job(rules_state, u, irrigation_job, x, y)) continue;
			if (rules_state.trade_net.set_unit_path(rules_state, cx, cy, x, y, u, u->owner, site_flags, &length) <= 0)
				continue;
			const int32_t got = length;
			if (got >= best) continue;
			best = got;
			bx = x;
			by = y;
		}
		if (bx < 0 || bx >= map->width || by < 0 || by >= map->height) return give_orders(rules_state, u, no_orders);
		u->goto_x = bx;
		u->goto_y = by;
	}
	if (can_do_job(rules_state, u, irrigation_job, u->x, u->y) || u->job == irrigation_job)
		return u->work_simple_job(rules_state, irrigation_job);
	auto step = static_cast<int32_t>(static_cast<int8_t>(u->pop_next_move(rules_state)));
	if (step == 0) {
		bool to_city = false;
		if (u->x != cx || u->y != cy) {
			Tile* here = tile_there_unchecked(rules_state, u->x, u->y);
			to_city = static_cast<uint8_t>(here->has_irrigation(0)) ||
			          (tile_there_unchecked(rules_state, u->x, u->y)->has_city() &&
			           static_cast<uint8_t>(rules_state.scenario.map.near_fresh_water(u->x, u->y, true)));
		}
		step = to_city ? path_to(rules_state, u, cx, cy, to_city_flags) : path_to(rules_state, u, u->goto_x, u->goto_y, to_site_flags);
	}
	step_on(rules_state, u, step);
}

// First passes skip targets another worker is routing to (0x0046298f, 0x00462bec);
// fallback passes repeat without that filter (0x00462e2b, 0x0046306b).
void civ3::Unit::auto_trade_routes(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t length{};
	Map* map = &rules_state.scenario.map;
	TradeNet* net = &rules_state.trade_net;
	const auto landmass = int32_t{static_cast<int16_t>(map::tile_at(rules_state, u->x, u->y)->get_landmass())};
	if (map->in_bounds(u->goto_x, u->goto_y)) {
		if (can_do_job(rules_state, u, road_job, u->x, u->y) || u->job == road_job)
			return u->work_simple_job(rules_state, road_job);
		if (can_do_job(rules_state, u, railroad_job, u->x, u->y) || u->job == railroad_job)
			return u->work_simple_job(rules_state, railroad_job);
	}
	City* city = civ3::map::nearest_city(rules_state, u->x, u->y, u->owner, landmass, static_cast<int32_t>(M32), static_cast<int32_t>(M32), nullptr);
	if (!city) return give_orders(rules_state, u, no_orders);
	const int32_t cx = city->x, cy = city->y;
	const auto connected = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(net->tile_connected(rules_state, city, x, y)) != 0;
	};
	const auto search = [&](int32_t x, int32_t y, int32_t tx, int32_t ty, uint32_t flags, int32_t* out) {
		return net->set_unit_path(rules_state, x, y, tx, ty, u, u->owner, flags, static_cast<int32_t*>(out));
	};
	const auto go = [&](int32_t tx, int32_t ty) {
		if (connected(u->x, u->y)) {
			u->goto_x = tx;
			u->goto_y = ty;
			return search(u->x, u->y, tx, ty, to_target_flags, 0);
		}
		u->goto_x = -1;
		u->goto_y = -1;
		return search(u->x, u->y, cx, cy, to_nearest_flags, 0);
	};
	const auto no_worker_goes = [&](int32_t x, int32_t y) {
		return civ3::player(rules_state, u->owner)->route_workers_to(rules_state, x, y) == 0;
	};
	const auto resource_target = [&](bool unrouted) -> int32_t {
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
			const int32_t half = map->width >> 1;
			const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
			const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
			if (int32_t{static_cast<int16_t>(map::tile_at(rules_state, x, y)->get_landmass())} != landmass)
				continue;
			if (static_cast<uint8_t>(tile_there_unchecked(rules_state, x, y)->get_territory()) != u->owner)
				continue;
			if (connected(x, y)) continue;
			const auto resource = tile_there_unchecked(rules_state, x, y)->resource_visible_to(rules_state, u->owner);
			if (resource == -1) continue;
			biq::Resource* good = &rules_state.scenario.resources[resource];
			if (!good->is_tradable()) continue;
			if (unrouted && !no_worker_goes(x, y)) continue;
			if (search(cx, cy, x, y, route_flags, &length) <= 0) continue;
			int32_t got = length;
			if (!city->has_resource(rules_state, resource)) {
				got /= 2;
				length = got;
			}
			if (got >= best) continue;
			best = got;
			bx = x;
			by = y;
		}
		if (!map->in_bounds(bx, by)) return 0;
		return go(bx, by);
	};
	const auto city_target = [&](bool unrouted) -> int32_t {
		IdList* cities = &rules_state.city_list;
		int32_t best = most_points;
		City* found = nullptr;
		for (int32_t id = 0; id <= cities->last; ++id) {
			City* other = find_city(cities, id);
			if (!other) continue;
			if (int32_t{static_cast<int16_t>(tile_there_unchecked(rules_state, other->x, other->y)->get_landmass())} != landmass)
				continue;
			if (other == city || int32_t{other->owner} != u->owner) continue;
			const int16_t here = tile_there_unchecked(rules_state, cx, cy)->connected_city[u->owner];
			if (here == tile_there_unchecked(rules_state, other->x, other->y)->connected_city[u->owner]) continue;
			if (unrouted && !no_worker_goes(other->x, other->y)) continue;
			if (search(cx, cy, other->x, other->y, route_flags, &length) <= 0) continue;
			const int32_t got = length;
			if (got >= best) continue;
			best = got;
			found = other;
		}
		if (!found) return 0;
		return go(found->x, found->y);
	};
	int32_t step = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (step == 0 && map->in_bounds(u->goto_x, u->goto_y)) {
		const bool home = static_cast<uint8_t>(tile_there_unchecked(rules_state, u->goto_x, u->goto_y)->get_territory()) == u->owner;
		step = search(u->x, u->y, u->goto_x, u->goto_y, home ? home_flags : abroad_flags, 0);
	}
	if (step == 0) step = resource_target(true);
	if (step == 0) step = city_target(true);
	if (step == 0) step = resource_target(false);
	if (step == 0) step = city_target(false);
	step_on(rules_state, u, step);
}

void civ3::Unit::auto_clear_forest(civ3::GameState& rules_state) {
	Unit* u = this;
	auto_clear(rules_state, u, [](Tile* t) { return t->terrain_type() == forest; }, clear_forest_job);
}

void civ3::Unit::auto_clear_swamp(civ3::GameState& rules_state) {
	Unit* u = this;
	auto_clear(rules_state, u, [](Tile* t) { return t->terrain_type() == jungle || t->terrain_type() == marsh; }, clear_swamp_job);
}

void civ3::Unit::auto_clear_pollution(civ3::GameState& rules_state) {
	Unit* u = this;
	auto_clear(rules_state, u, [](Tile* t) {
		           return static_cast<uint8_t>(t->has_pollution_or_craters(0)) != 0;
	           }, clear_pollution_job);
}

void civ3::Unit::auto_city_tiles(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t dx{};
	int32_t dy{};
	City* city = find_city(&rules_state.city_list, u->ai_city);
	if (!city) return give_orders(rules_state, u, no_orders);
	const auto exact = [&] {
		const uint32_t shifted = u->status >> 4;
		return (shifted & ~0xffu) | (~shifted & 1);
	};
	const auto slot = city->best_worker_tile(rules_state, u, exact());
	if (slot == 0) return give_orders(rules_state, u, no_orders);
	map::neighbor_offset(slot, &dx, &dy);
	Map* map = &rules_state.scenario.map;
	const int32_t x = map->wrap_x(int32_t{city->x} + dx);
	const int32_t y = map->wrap_y(int32_t{city->y} + dy);
	if (x < 0 || x >= map->width || y < 0 || y >= map->height) return give_orders(rules_state, u, no_orders);
	if (u->x == x && u->y == y) {
		u->goto_x = -1;
		u->goto_y = -1;
		const auto state = city->instruct_worker(rules_state, u->x, u->y, exact(), nullptr);
		return u->work_simple_job(rules_state, state - 2);
	}
	int32_t step = static_cast<int8_t>(u->pop_next_move(rules_state));
	if (step == 0) {
		u->goto_x = x;
		u->goto_y = y;
		step = path_to(rules_state, u, x, y, to_site_flags);
	}
	step_on(rules_state, u, step);
}

void civ3::Unit::go_heal(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t length{};
	int32_t dx{};
	int32_t dy{};
	Map* map = &rules_state.scenario.map;
	TradeNet* net = &rules_state.trade_net;
	tile_there_unchecked(rules_state, u->x, u->y)->get_landmass();
	const auto heals = [&](int32_t x, int32_t y) { return u->can_heal_at(rules_state, x, y); };
	if (heals(u->x, u->y) && tile_there_unchecked(rules_state, u->x, u->y)->has_city())
		return give_orders(rules_state, u, fortified);
	if (const int32_t step = static_cast<int8_t>(u->pop_next_move(rules_state))) return step_on(rules_state, u, step);
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, int32_t* out) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, flags, static_cast<int32_t*>(out));
	};
	const bool urgent = u->damage > 1 ||
	                    static_cast<uint8_t>(civ3::player(rules_state, u->owner)->find_enemy_near(rules_state, static_cast<uint32_t>(u->x), static_cast<uint32_t>(u->y), true, true, false, true, true, static_cast<int32_t>(enemy_near_flags), nullptr));
	{
		IdList* cities = &rules_state.city_list;
		int32_t best = most_points;
		City* found = nullptr;
		for (int32_t id = 0; id <= cities->last; ++id) {
			City* city = find_city(cities, id);
			if (!city || int32_t{city->owner} != u->owner) continue;
			if (search(city->x, city->y, heal_flags, &length) <= 0) continue;
			const int32_t limit = urgent ? u->damage : 0;
			const int32_t got = length;
			if (turns_for(rules_state, u, got) > limit || got >= best) continue;
			best = got;
			found = city;
		}
		if (found) {
			if (const int32_t step = search(found->x, found->y, to_nearest_flags, 0)) return step_on(rules_state, u, step);
		}
	}
	if (heals(u->x, u->y)) return give_orders(rules_state, u, fortified);
	const auto go_best = [&](auto each) {
		int32_t best = most_points, bx = -1, by = -1;
		each([&](int32_t x, int32_t y) {
			if (!heals(x, y) || search(x, y, heal_flags, &length) <= 0) return;
			const int32_t got = length;
			if (got >= best) return;
			best = got;
			bx = x;
			by = y;
		});
		if (bx < 0 || bx >= map->width || by < 0 || by >= map->height) return 0;
		return search(bx, by, to_nearest_flags, 0);
	};
	int32_t step = go_best([&](auto visit) {
		for (int32_t k = 1; k < 0x51; ++k) {
			map::neighbor_offset(k, &dx, &dy);
			const int32_t x = civ3::map::wrap_coord(u->x + dx, map->width, map->wrap_flags & Map::wraps_x) & 0xFFFF;
			const int32_t y = civ3::map::wrap_coord(u->y + dy, map->height, map->wrap_flags & Map::wraps_y) & 0xFFFF;
			if (x < map->width && y < map->height) visit(x, y);
		}
	});
	if (step == 0)
		step = go_best([&](auto visit) {
			for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
				const int32_t half = map->width >> 1;
				const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
				visit((column * 2 + (row & 1)) & 0xFFFF, row & 0xFFFF);
			}
		});
	step_on(rules_state, u, step);
}

void civ3::Unit::flee(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t length{};
	Map* map = &rules_state.scenario.map;
	TradeNet* net = &rules_state.trade_net;
	const auto in_city = [&] { return tile_there_unchecked(rules_state, u->x, u->y)->has_city(); };
	if (in_city() && (u->defence_strength(rules_state) > 0 || units::count_at(rules_state, u, 6, -1, 0, -1) > 0))
		return give_orders(rules_state, u, fortified);
	if (const int32_t step = static_cast<int8_t>(u->pop_next_move(rules_state))) return step_on(rules_state, u, step);
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, int32_t* out) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, flags, static_cast<int32_t*>(out));
	};
	const auto go_city = [&](bool defended, uint32_t flags, bool within_turn) -> int32_t {
		IdList* cities = &rules_state.city_list;
		int32_t best = most_points, bx = -1, by = -1;
		for (int32_t id = 0; id <= cities->last; ++id) {
			City* city = find_city(cities, id);
			if (!city || int32_t{city->owner} != u->owner) continue;
			if (defended && u->defence_strength(rules_state) == 0 &&
			    map::count_units_at(rules_state, city->x, city->y, 6, -1, 0, -1) == 0)
				continue;
			if (search(city->x, city->y, flags, &length) <= 0) continue;
			const int32_t got = length;
			if (within_turn && turns_for(rules_state, u, got) > 1) continue;
			if (got >= best) continue;
			best = got;
			bx = city->x;
			by = city->y;
		}
		if (within_turn ? !map->in_bounds(bx, by)
		                : bx < 0 || bx >= map->width || by < 0 || by >= map->height)
			return 0;
		return search(bx, by, flags | 0x100, 0);
	};
	int32_t step = go_city(true, 0x201, true);
	if (step == 0) step = go_city(true, 0x801, false);
	if (step == 0) step = go_city(true, 0x201, false);
	if (step == 0) {
		if (in_city()) return give_orders(rules_state, u, fortified);
		step = go_city(false, 0x801, false);
		if (step == 0) step = go_city(false, 0x201, false);
	}
	step_on(rules_state, u, step);
}

void civ3::Unit::raid(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t length{};
	int32_t dx{};
	int32_t dy{};
	Map* map = &rules_state.scenario.map;
	TradeNet* net = &rules_state.trade_net;
	const auto landmass_of = [&](int32_t x, int32_t y) {
		return int32_t{static_cast<int16_t>(tile_there_unchecked(rules_state, x, y)->get_landmass())};
	};
	const int32_t landmass = landmass_of(u->x, u->y);
	if (const int32_t step = static_cast<int8_t>(u->pop_next_move(rules_state))) return step_on(rules_state, u, step);
	const bool places = (rules_state.game.flags & victory_location_victory) != 0;
	if (holding_place(rules_state, u, places)) return give_orders(rules_state, u, no_orders);
	if (const int32_t step = u->ai_seek_city(rules_state, 0u, 1)) return step_on(rules_state, u, step);
	if (places) {
		if (const int32_t step = u->ai_seek_victory_location(rules_state, 0u, 1)) return step_on(rules_state, u, step);
	}
	if (const int32_t step = u->seek_colony(rules_state, 0u, 1)) return step_on(rules_state, u, step);
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, int32_t* out) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, flags, static_cast<int32_t*>(out));
	};
	const auto enemy = [&](int32_t player, bool by_contact) {
		return u->is_enemy_of_player(rules_state, player, by_contact) != 0;
	};
	for (int32_t k = 1; k < 0x51; ++k) {
		map::neighbor_offset(k, &dx, &dy);
		const int32_t x = map->wrap_x(u->x + dx) & 0xFFFF;
		const int32_t y = map->wrap_y(u->y + dy) & 0xFFFF;
		if (x >= map->width || y >= map->height) continue;
		if (landmass_of(x, y) != landmass) continue;
		const int32_t holder = map::holder_at(rules_state, x, y, u->owner, true);
		if (holder == -1 || !enemy(holder, false)) continue;
		if (rules_state.scenario.fighter.eval_tile_vulnerability(rules_state, u, x, y) != 0x400) continue;
		if (search(x, y, raid_flags, &length) <= 0) continue;
		if (turns_for(rules_state, u, length) > 1) continue;
		if (const int32_t step = search(x, y, raid_flags | 0x100, 0)) return step_on(rules_state, u, step);
		break;
	}
	int32_t best = most_points, bx = -1, by = -1;
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		const int32_t half = map->width >> 1;
		const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
		const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
		if (landmass_of(x, y) != landmass) continue;
		Tile* tile = tile_there_unchecked(rules_state, x, y);
		int32_t holder = static_cast<uint8_t>(tile->get_territory());
		if (holder == 0) {
			if (!tile_there_unchecked(rules_state, x, y)->has_colony()) continue;
			holder = map::building_owner_at(rules_state, x, y);
		}
		if (holder == -1 || !enemy(holder, true)) continue;
		const auto resource = tile_there_unchecked(rules_state, x, y)->resource_visible_to(rules_state, holder);
		if (resource == -1) continue;
		if (resource != tile_there_unchecked(rules_state, x, y)->resource_visible_to(rules_state, u->owner))
			continue;
		biq::Resource* good = &rules_state.scenario.resources[resource];
		if (!good->is_tradable()) continue;
		if (tile_there_unchecked(rules_state, x, y)->connected_city[holder] == -1) continue;
		const int32_t occupier = map::combat_occupier_at(rules_state, x, y, u->owner, true);
		if (occupier != -1 && occupier != u->owner) continue;
		if (u->x == x && u->y == y) {
			bx = x;
			by = y;
			break;
		}
		if (search(x, y, raid_flags, &length) <= 0) continue;
		int32_t got = length;
		if (rules_state.scenario.resources[resource].is_luxury()) {
			got = static_cast<int32_t>(static_cast<uint32_t>(got) * 4);
			length = got;
		}
		if (got >= best) continue;
		best = got;
		bx = x;
		by = y;
	}
	if (bx < 0 || bx >= map->width || by < 0 || by >= map->height) return give_orders(rules_state, u, no_orders);
	if (u->x == bx && u->y == by) {
		if ((civ3::scenario::unit_type(rules_state, u->type)->actions[UnitType::special_actions] & pillage_action) &&
		    u->can_pillage(rules_state, u->x, u->y) && u->ai_pillage_value(rules_state, u->x, u->y) > 0) {
			u->set_escortee(rules_state, -1);
			return u->attack_tile(rules_state, u->x, u->y, false);
		}
		return give_orders(rules_state, u, no_orders);
	}
	const int32_t hp = u->max_hit_points(rules_state) - u->damage;
	if (hp <= 1) return give_orders(rules_state, u, no_orders);
	step_on(rules_state, u, search(bx, by, raid_flags | 0x100, 0));
}

void civ3::Unit::explore_turn(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t dx{};
	int32_t dy{};
	int32_t length{};
	Map* map = &rules_state.scenario.map;
	TradeNet* net = &rules_state.trade_net;
	UnitType* type = civ3::scenario::unit_type(rules_state, u->type);
	Player* owner = civ3::player(rules_state, u->owner);
	const auto landmass_of = [&](int32_t x, int32_t y) {
		return int32_t{static_cast<int16_t>(tile_there_unchecked(rules_state, x, y)->get_landmass())};
	};
	int32_t landmass;
	City* port = type->unit_class == UnitType::sea ? map::city_at(rules_state, u->x, u->y) : nullptr;
	if (port) landmass = port->largest_adjacent_sea(rules_state);
	else landmass = landmass_of(u->x, u->y);
	const bool person = civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id);
	const uint32_t s = type->ai_strategies;
	if (!person && (s & (1u << offence_strategy | 1u << defence_strategy)) && (owner->unknown_1600[landmass] & 3))
		return give_orders(rules_state, u, no_orders);
	const bool fearless = u->has_ability(rules_state, 0x11);
	if (static_cast<uint8_t>(owner->find_enemy_near(rules_state, static_cast<uint32_t>(u->x), static_cast<uint32_t>(u->y), false, (static_cast<uint8_t>(fearless ? 0u : 1u) != 0), false, false, static_cast<bool>(person), 9, nullptr)))
		return give_orders(rules_state, u, no_orders);
	if (u->damage > 0) {
		if (u->can_heal_at(rules_state, u->x, u->y)) return u->skip_turn(rules_state);
		if (!person) return give_orders(rules_state, u, no_orders);
	}
	int32_t step = static_cast<int8_t>(u->pop_next_move(rules_state));
	const bool attacker = !person && u->attack_strength(rules_state) > 0 && type->unit_class == UnitType::land;
	const auto search = [&](int32_t x, int32_t y, uint32_t flags, int32_t* out) {
		return net->set_unit_path(rules_state, u->x, u->y, x, y, u, u->owner, flags, static_cast<int32_t*>(out));
	};
	const auto explored = [&](int32_t x, int32_t y) {
		return (tile_there_unchecked(rules_state, x, y)->explored & civ3::bit(owner->id)) != 0;
	};
	const auto around = [&](int32_t k, int32_t from_x, int32_t from_y, int32_t& x, int32_t& y) {
		map::neighbor_offset(k, &dx, &dy);
		x = map->wrap_x(from_x + dx);
		y = map->wrap_y(from_y + dy);
	};
	if (attacker && step == 0) {
		const bool places = (rules_state.game.flags & victory_location_victory) != 0;
		if (u->defence_strength(rules_state) > 0 && holding_place(rules_state, u, places)) return give_orders(rules_state, u, no_orders);
		if (places) step = u->ai_seek_victory_location(rules_state, 0u, 0x12);
		if (step == 0) step = u->ai_seek_city(rules_state, 0u, 0xc);
		if (step == 0) step = u->seek_colony(rules_state, 0u, 6);
		if (step == 0 && (s & (1u << offence_strategy | 1u << defence_strategy)) && u->seek_escortee(rules_state, 0xd, 0u, 0u, 0u))
			return;
		for (int32_t k = 1; step == 0 && k < 0x51; ++k) {
			int32_t x, y;
			around(k, u->x, u->y, x, y);
			x &= 0xFFFF;
			y &= 0xFFFF;
			if (x >= map->width || y >= map->height || landmass_of(x, y) != landmass) continue;
			const int32_t holder = map::holder_at(rules_state, x, y, u->owner, true);
			if (holder == -1 || !static_cast<uint8_t>(u->is_enemy_of_player(rules_state, holder, false)))
				continue;
			if (rules_state.scenario.fighter.eval_tile_vulnerability(rules_state, u, x, y) != 0x400) continue;
			if (search(x, y, raid_flags, &length) <= 0) continue;
			if (turns_for(rules_state, u, length) > 1) continue;
			step = search(x, y, raid_flags | 0x100, 0);
			break;
		}
		if (step == 0) {
			int32_t best = 0, bx = -1, by = -1;
			for (int32_t k = 1; k < 0x51; ++k) {
				int32_t x, y;
				around(k, u->x, u->y, x, y);
				x &= 0xFFFF;
				y &= 0xFFFF;
				if (x >= map->width || y >= map->height || landmass_of(x, y) != landmass) continue;
				if (!static_cast<uint8_t>(tile_there_unchecked(rules_state, x, y)->has_camp(0))) continue;
				const int32_t value = rules_state.scenario.fighter.eval_tile_vulnerability(rules_state, u, x, y);
				biq::Civilization* civ =
				    &rules_state.scenario.civilizations[owner->race];
				const auto aggression = civ->effective_aggression(rules_state);
				if (value < static_cast<int32_t>(static_cast<uint32_t>(aggression) * 8 + 0x100) || value <= best) continue;
				if (search(x, y, camp_flags, &length) <= 0) continue;
				if (turns_for(rules_state, u, length) > 4) continue;
				best = value;
				bx = x;
				by = y;
			}
			if (bx >= 0 && bx < map->width && by >= 0 && by < map->height) step = search(bx, by, camp_flags | 0x100, 0);
		}
	}
	if (step != 0) return step_on(rules_state, u, step);
	const bool land = type->unit_class == UnitType::land;
	const uint32_t flags = land ? explore_land_flags : explore_flags;
	const auto may_explore = [&](int32_t x, int32_t y) {
		if (map::holder_at(rules_state, x, y, -1, true) != -1 || !explored(x, y)) return false;
		const auto terrain = [&] {
			return static_cast<int32_t>(tile_there_unchecked(rules_state, x, y)->terrain_type());
		};
		if (u->has_ability(rules_state, UnitType::sinks_at_sea) && !owner->knows_tech_with_flags(rules_state, sea_tech) &&
		    owner->count_wonders_with_flag(rules_state, sea_wonder, nullptr) == 0 && terrain() == sea_terrain)
			return false;
		if (u->has_ability(rules_state, UnitType::sinks_in_ocean) &&
		    !owner->knows_tech_with_flags(rules_state, ocean_tech) && terrain() == ocean_terrain)
			return false;
		const int32_t territory = static_cast<uint8_t>(tile_there_unchecked(rules_state, x, y)->get_territory());
		return territory <= 0 || territory == u->owner;
	};
	{
		int32_t best = 0, bx = -1, by = -1;
		for (int32_t k = 1; k < 0x31; ++k) {
			int32_t x, y;
			around(k, u->x, u->y, x, y);
			x &= 0xFFFF;
			y &= 0xFFFF;
			if (x >= map->width || y >= map->height || landmass_of(x, y) != landmass || !may_explore(x, y)) continue;
			int32_t score = 0;
			if (land && static_cast<uint8_t>(tile_there_unchecked(rules_state, x, y)->has_goody_hut(0)))
				score = 0x100;
			for (int32_t j = 1; j < 9; ++j) {
				int32_t nx, ny;
				around(j, x, y, nx, ny);
				if (nx < 0 || nx >= map->width || ny < 0 || ny >= map->height) continue;
				if (land && static_cast<uint8_t>(tile_there_unchecked(rules_state, nx, ny)->has_goody_hut(0)))
					score += 0x20;
				if (!explored(nx, ny)) ++score;
			}
			if (score > 0) {
				score += rules_state.game.random.draw(4) & 0xFFFF;
				const auto terrain = [&] {
					return static_cast<int32_t>(tile_there_unchecked(rules_state, x, y)->terrain_type());
				};
				if (terrain() == hills) score += 1;
				if (terrain() == mountains) score += 2;
				if (rules_state.scenario.map.sea_direction(rules_state, x, y, static_cast<int32_t>(M32), nullptr, nullptr)) score += 4;
				if (k < 9) score += 0x10;
				else if (k < 0x19) score += 8;
			}
			if (score <= best) continue;
			if (search(x, y, flags, &length) <= 0) continue;
			if (turns_for(rules_state, u, length) > 1) continue;
			best = score;
			bx = x;
			by = y;
		}
		if (bx >= 0 && bx < map->width && by >= 0 && by < map->height) {
			if (const int32_t next = search(bx, by, flags | 0x100, 0)) return step_on(rules_state, u, next);
		}
	}
	int32_t best = most_points, bx = -1, by = -1;
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		const int32_t half = map->width >> 1;
		const int32_t row = (i & 0xFFFF) / half, column = (i & 0xFFFF) % half;
		const int32_t y = row & 0xFFFF, x = (column * 2 + (row & 1)) & 0xFFFF;
		if (landmass_of(x, y) != landmass || !may_explore(x, y)) continue;
		bool frontier = false;
		for (int32_t j = 1; j < 0x19; ++j) {
			map::neighbor_offset(j, &dx, &dy);
			const int32_t nx = civ3::map::wrap_coord(x + dx, map->width, map->wrap_flags & Map::wraps_x);
			const int32_t ny = civ3::map::wrap_coord(y + dy, map->height, map->wrap_flags & Map::wraps_y);
			if (nx < 0 || nx >= map->width || ny < 0 || ny >= map->height || explored(nx, ny)) continue;
			if (tile_there_unchecked(rules_state, x, y)->sight_mask & (1u << j)) frontier = true;
		}
		if (!frontier) continue;
		if (search(x, y, flags, &length) <= 0) continue;
		const int32_t got = length;
		if (got >= best) continue;
		best = got;
		bx = x;
		by = y;
	}
	if (bx >= 0 && bx < map->width && by >= 0 && by < map->height) return step_on(rules_state, u, search(bx, by, flags | 0x100, 0));
	owner->unknown_1604[landmass] |= 1;
	if (!land) {
		if (!u->has_ability(rules_state, UnitType::sinks_at_sea) || owner->knows_tech_with_flags(rules_state, sea_tech) ||
		    owner->count_wonders_with_flag(rules_state, sea_wonder, nullptr) != 0)
			owner->unknown_1604[landmass] |= 2;
		if (u->has_ability(rules_state, UnitType::sinks_in_ocean) && !owner->knows_tech_with_flags(rules_state, ocean_tech))
			return give_orders(rules_state, u, no_orders);
		owner->unknown_1604[landmass] |= 4;
	}
	give_orders(rules_state, u, no_orders);
}


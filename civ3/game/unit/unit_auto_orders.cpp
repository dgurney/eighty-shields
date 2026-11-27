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
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"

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
constexpr int32_t no_orders = Unit::no_orders, fortified = Unit::fortified;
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

UnitType type_of(int32_t type) { return civ3::the_scenario().unit_types()[u32(type)]; }
Player player_of(int32_t p) { return civ3::player(u32(p)); }
bool human(int32_t p) {
	return (civ3::the_game().human_players() & bit(civ3::player(u32(p)).id())) != 0;
}

int32_t moves_left_now(const Unit& u) {
	const int32_t v = minus(civ3::units::max_move_points(u), u.moves_used());
	return v < 0 ? 0 : v > most_points ? most_points : v;
}
bool alive_now(const Unit& u) {
	return minus(civ3::units::max_hit_points(u), u.damage()) > 0;
}
void give_orders(const Unit& u, int32_t state) {
	civ3::units::set_state(u, state);
}

int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	if (v < 0) return v + size;
	return v >= size ? v - size : v;
}

Tile tile_there_unchecked(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::map::tile(map, index);
}

bool can_do_job(const Unit& u, int32_t job, int32_t x, int32_t y) {
	return civ3::players::can_do_worker_job(player_of(u.owner()), job, x, y, false);
}

void step_on(const Unit& u, int32_t step) {
	if (step > 0) {
		if (static_cast<int32_t>(u.step(step, false)) == 0) return;
		if (!alive_now(u)) return;
	}
	give_orders(u, no_orders);
}

int32_t turns_for(const Unit& u, int32_t length) {
	if (length <= 0) return 0;
	const int32_t left = moves_left_now(u);
	const int32_t past = length - left + civ3::units::max_move_points(u) - 1;
	return past / civ3::units::max_move_points(u) + 1;
}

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

template <class Kind>
void auto_clear(Unit u, Kind kind, int32_t job) {
	civ3::storage_t<int32_t> length_storage{};
	civ3::Local<int32_t> length = civ3::local_view<int32_t>(length_storage);
	const Map map = civ3::the_map();
	const auto tile_of = [&](int32_t x, int32_t y) { return tile_there_unchecked(x, y); };
	const auto landmass = int32_t{static_cast<int16_t>(tile_of(u.x(), u.y()).get_landmass())};
	const auto owned = [&](int32_t x, int32_t y) {
		return static_cast<uint8_t>(tile_of(x, y).get_territory()) == u.owner();
	};
	if (kind(tile_of(u.x(), u.y())) && owned(u.x(), u.y())) {
		u.goto_x() = -1;
		u.goto_y() = -1;
		return civ3::units::work_simple_job(u, job);
	}
	if (const int32_t step = static_cast<int8_t>(civ3::units::pop_next_move(u))) return step_on(u, step);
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
			    civ3::players::workers_at(player_of(u.owner()), x, y) > 1)
				continue;
			if (!kind(tile_of(x, y))) continue;
			if (civ3::trade_net::set_unit_path(net, u.x(), u.y(), x, y, u, u.owner(), clear_flags, length.ptr()) <= 0)
				continue;
			const int32_t got = length.get() + 1;
			const int32_t units = civ3::map::count_units_at(x, y, 2, 0xc, -1, -1);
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

} // namespace

namespace civ3::units {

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

// First passes skip targets another worker is routing to (0x0046298f, 0x00462bec);
// fallback passes repeat without that filter (0x00462e2b, 0x0046306b).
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
			if (static_cast<uint8_t>(tile_there_unchecked(x, y).get_territory()) != u.owner())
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

} // namespace civ3::units

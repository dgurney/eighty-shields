// A city's razing and losses (civ3/include/civ3/game/city.h, trade_net.h): a
// city razed (C3X's City_raze),
// its ships and aircraft lost with it, the trade network's routes through it
// recomputed, its citizens taken (C3X's City_remove_population) and a
// building sold (C3X's City_sell_improvement).
//
// The original reads the players' fields through the players_ globals of
// the first player's where it indexes them by a player, and through a
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. The offsets of neighbor_offset stay
// in frames of their own, which nothing reads after, and the calls are
// below them, as are the
// order's type and id that the sale asks of the city.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/territory.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/game_popup.h"

#include <utility>

CIV3_HAND_WRITTEN(city_add_or_remove_tile_yield);
CIV3_HAND_WRITTEN(city_tile_in_area);
CIV3_HAND_WRITTEN(city_update_food_consumption);
CIV3_HAND_WRITTEN(city_get_order);
CIV3_HAND_WRITTEN(deferred_delete);
CIV3_HAND_WRITTEN(find_nearest_city);
CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_HAND_WRITTEN(map_view_refresh);
CIV3_HAND_WRITTEN(player_food_cost_factor);
CIV3_HAND_WRITTEN(player_improvement_cost);
CIV3_HAND_WRITTEN(player_improvement_is_plain);
CIV3_HAND_WRITTEN(player_recompute_landmasses);
CIV3_HAND_WRITTEN(player_remove_unit_strategies);
CIV3_HAND_WRITTEN(player_unit_cost);
CIV3_HAND_WRITTEN(race_player);
CIV3_HAND_WRITTEN(replay_add);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(trade_net_recompute_player_connections);
CIV3_HAND_WRITTEN(trade_net_recompute_resources);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(main_screen_show_tile);

namespace {

using civ3::City;
using civ3::Citizen;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::TradeNet;
using civ3::Unit;
using civ3::gaddr;
using civ3::biq::Building;
using civ3::biq::Civilization;
using civ3::biq::UnitType;
using civ3::biq::WorkerJob;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
// The tiles of a city's area (neighbor_offset's first 21), and the
// features' bit of a tile in one (Tile::Flags' 2) [guess: what it means].
constexpr int32_t area_tiles = 21;
constexpr uint32_t features = 2, area_feature = 0x20000;
// The overlays a razed city's tile loses: the road, and the railroad, where
// its owner lacks their worker jobs' techs; and all the overlays a city
// keeps.
constexpr uint32_t overlays = 0, road = 1, railroad = 2, city_overlays = 0x1000001f;
constexpr int32_t road_job = 3, railroad_job = 4;
// The replay's kinds of a city razed: in its owner's territory, or not.
constexpr uint32_t replay_razed_own = 3, replay_razed = 2;
// The unit classes of the units a city's loss despawns: its ships and its
// aircraft.
constexpr int32_t sea = 1, air = 2;
// The size of a player's relations with another (Player::relations); the
// 17th of them counts the citizens of its nation that the other's cities
// lose [guess: what it means].
constexpr uint32_t relation_size = 0x4c;
// The tech flag of the techs that let a sale's gold go into the production
// [guess: what the flag is], and the status bit a sale may set
// [guess: what it means].
constexpr uint32_t sale_tech = 0x40, sold = 0x10;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
template <class T> Field<T> of_player(const Cpu& c, uint32_t first, int32_t p) {
	return {c.mem, first + u32(p) * player_size};
}
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
Building building(const Cpu& c, int32_t b) { return Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)]; }
int32_t building_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
UnitType type_of(const Cpu& c, int32_t t) { return Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)]; }
int32_t level_size(const Cpu& c, uint32_t k) {
	return Field<int32_t>(c.mem, civ3::globals::scenario_city_level_max_size + 4 * k);
}
// The city's level, as the original inlines city_size_level.
int32_t inlined_size_level(const Cpu& c, const City& city) {
	const int32_t size = city.population().size();
	return size > level_size(c, 1) ? 2 : size > level_size(c, 0) ? 1 : 0;
}
// One less, but not below 0.
int32_t less_one(int32_t v) {
	const int32_t w = minus(v, 1);
	return w < 0 ? 0 : w;
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }
// The n-th tile around (x, y), by neighbor_offset's offsets at dx and dy,
// through map::wrap_x and wrap_y.
std::pair<int32_t, int32_t> around(Cpu& c, uint32_t depth, uint32_t dx, uint32_t dy, int32_t n, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
	const int32_t nx = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(x, Field<int32_t>(c.mem, dx)));
	const int32_t ny = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(y, Field<int32_t>(c.mem, dy)));
	return {nx, ny};
}
// A coordinate plus an offset, wrapped once around a size, as the original
// inlines map::wrap_x and wrap_y.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	return v < 0 ? plus(v, size) : v >= size ? minus(v, size) : v;
}

// A slot of a list freed: its object handed to the deferred deletion and the
// slot put first on the free list.
void free_slot(Cpu& c, uint32_t depth, const IdList& list, int32_t id) {
	if (!list.slots().get() || id < 0 || id > list.last() || !list.slots()[u32(id)].item()) return;
	civ3::method_at(c, depth, civ3_deferred_delete, list.slots()[u32(id)].item());
	list.slots()[u32(id)].item() = 0;
	list.slots()[u32(id)].next_free() = list.free_head();
	list.free_head() = id;
	list.free_count() += 1;
}

void set_gold(Cpu& c, uint32_t depth, const Player& p, int32_t total) {
	civ3::players::split_treasury(c, depth, p.gold_key(), p.gold_rest(), total);
}

// idiv's: a divide error for none and for the one quotient that does not fit.
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

} // namespace

namespace civ3::cities {

// neighbor_offset's offsets are at -0x28 and -0x24 for the tiles around the
// city, and at -0x10 and -0x14 for those around the others.
void raze(rc::Cpu& c, City city, int32_t player, bool ending) {
	constexpr uint32_t depth = 0x28;
	const uint32_t dx = c.esp - 0x28, dy = c.esp - 0x24, other_dx = c.esp - 0x10, other_dy = c.esp - 0x14;
	const int32_t level = city.culture_level();
	const int32_t id = city.id();
	const int32_t x = city.x(), y = city.y();
	const int32_t landmass =
		static_cast<int16_t>(virtual_at(c, depth, direct_at<map::tile_at>(c, depth, x, y).addr, Tile::get_landmass_slot));
	const int32_t owner = city.owner();
	const Map map = the_map(c);
	const Game game = the_game(c);
	const auto here = [&] { return tile_there(c, depth, x, y); };
	{
		const Tile t = here();
		virtual_at(c, depth, t.addr, Tile::has_railroad_slot, {0});
		virtual_at(c, depth, t.addr, Tile::has_road_slot, {0});
	}
	// Its unhappiness of the draft, of rushing and of propaganda, which the
	// nearest of its owner's cities takes where the owner razes it.
	const int32_t draft = city.draft_unhappy_turns(), rush = city.rush_unhappy_turns();
	const int32_t propaganda = city.propaganda_unhappy();
	direct_at<remove_population>(c, depth, city, city.population().size(), -1, false);

	// Its order no longer counts among its owner's.
	const int32_t order_type = city.order().type(), order_id = city.order().id();
	if (order_type == City::improvement) {
		Field<int16_t>(c.mem, of_player<uint32_t>(c, globals::players_improvements_ordered, owner) + 2 * u32(order_id)) -= 1;
	} else if (order_type == City::unit) {
		Field<int16_t>(c.mem, of_player<uint32_t>(c, globals::players_units_ordered, owner) + 2 * u32(order_id)) -= 1;
		method_at(c, depth, civ3_player_remove_unit_strategies, player_of(c, owner).addr, {u32(order_id), 1});
	}
	direct_at<despawn_sea_and_air_units>(c, depth, city, player);

	// The players' cities by landmass that it was, and the units whose city
	// it was.
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player q = civ3::player(c, k);
		if (!(game.player_bits() & bit(q.id()))) continue;
		if (q.unknown_1608()[u32(landmass)] == id) q.unknown_1608()[u32(landmass)] = -1;
		if (q.unknown_160c()[u32(landmass)] == id) q.unknown_160c()[u32(landmass)] = -1;
	}
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (u && u.ai_city() == id) u.ai_city() = -1;
	}

	// The capital: the spaceship lost, the owner's new capital.
	if (city.id() == of_player<int32_t>(c, globals::players_capital, city.owner())) {
		direct_at<players::lose_spaceship>(c, depth, player_of(c, owner), player);
		direct_at<players::choose_capital>(c, depth, player_of(c, owner), city);
	}
	for (int32_t b = 0; b < building_count(c); ++b)
		if (direct_at<has_improvement>(c, depth, city, b, false))
			direct_at<add_or_remove_improvement>(c, depth, city, b, 0u, 0u);
	virtual_at(c, depth, here().addr, Tile::set_city_slot, {none});

	// The tiles of its area: out of a city's area where no other city is
	// around them, and no longer its.
	for (int32_t k = 0; k < area_tiles; ++k) {
		const auto [ax, ay] = around(c, depth, dx, dy, k, x, y);
		if (!on_map(map, ax, ay)) continue;
		bool alone = true;
		for (int32_t j = 0; j < area_tiles; ++j) {
			const auto [bx, by] = around(c, depth, dx, dy, j, ax, ay);
			if (on_map(map, bx, by) && direct_at<tile::has_city>(c, depth, tile_there(c, depth, bx, by))) alone = false;
		}
		if (alone) virtual_at(c, depth, tile_there(c, depth, ax, ay).addr, Tile::clear_flags_slot, {features, area_feature, none, none});
		if (tile_there(c, depth, ax, ay).city_area() == id) tile_there(c, depth, ax, ay).city_area() = -1;
	}

	// The counts of cities, its tile's, and its slot of the list.
	of_player<int32_t>(c, globals::players_city_count, owner) -= 1;
	player_of(c, owner).cities_on_landmass()[u32(landmass)] -= 1;
	game.city_count() -= 1;
	game.per_continent()[u32(landmass)] -= 1;
	virtual_at(c, depth, here().addr, Tile::set_unknown_24_slot, {1});
	free_slot(c, depth, the_city_list(c), id);
	direct_at<trade_net::remove_city>(c, depth, TradeNet(c, globals::trade_net), id, owner);

	// Its tile's road and railroad where the owner lacks their techs.
	const Player p = player_of(c, owner);
	const auto jobs = Ptr<WorkerJob>(c.mem, globals::scenario_worker_jobs);
	if (!direct_at<players::has_tech>(c, depth, p, jobs[road_job].required_tech()))
		virtual_at(c, depth, here().addr, Tile::clear_flags_slot, {overlays, road, u32(x), u32(y)});
	if (!direct_at<players::has_tech>(c, depth, p, jobs[railroad_job].required_tech()))
		virtual_at(c, depth, here().addr, Tile::clear_flags_slot, {overlays, railroad, u32(x), u32(y)});

	direct_at<territory::recompute_borders>(c, depth, map);
	method_at(c, depth, civ3_map_view_refresh, globals::map_view,
	          {u32(int32_t{city.x()}), u32(int32_t{city.y()}), u32(plus(level, 1))});
	const uint32_t territory = virtual_at(c, depth, tile_there(c, depth, city.x(), city.y()).addr, Tile::get_territory_slot) & 0xff;
	method_at(c, depth, civ3_replay_add, globals::replay,
	          {static_cast<int32_t>(territory) == owner ? replay_razed_own : replay_razed, u32(int32_t{city.owner()}),
	           u32(int32_t{city.x()}), u32(int32_t{city.y()}), city.name().addr, 0});

	// Every city's area marked again.
	const IdList cities = the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City other = find_city(cities, i);
		if (!other) continue;
		for (int32_t k = 0; k < area_tiles; ++k) {
			const auto [ax, ay] = around(c, depth, other_dx, other_dy, k, other.x(), other.y());
			if (on_map(map, ax, ay))
				virtual_at(c, depth, tile_there(c, depth, ax, ay).addr, Tile::set_flags_slot, {features, area_feature, none, none});
		}
	}

	// Razed by its owner: the nearest of its cities takes its unhappiness.
	if (owner == player) {
		const City near{c.mem, call_at(c, depth, civ3_find_nearest_city, {u32(x), u32(y), u32(owner), none, none, none, 0})};
		if (near) {
			near.draft_unhappy_turns() += draft;
			near.rush_unhappy_turns() += rush;
			near.propaganda_unhappy() += propaganda;
		}
	}
	{
		const Tile t = here();
		virtual_at(c, depth, t.addr, Tile::clear_flags_slot, {overlays, city_overlays, u32(x), u32(y)});
		virtual_at(c, depth, t.addr, Tile::has_railroad_slot, {0});
		virtual_at(c, depth, t.addr, Tile::has_road_slot, {0});
	}
	if (!ending) direct_at<players::check_elimination>(c, depth, p, landmass, player, false);
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player q = civ3::player(c, k);
		if (game.player_bits() & bit(q.id())) method_at(c, depth, civ3_player_recompute_landmasses, q.addr, {1});
	}

	// The map redrawn where the screen player has explored a tile of its
	// area, and always in a player's end.
	for (int32_t k = 0; k < area_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const int32_t ax = wrapped(plus(city.x(), Field<int32_t>(c.mem, dx)), map.width(), map.wrap_flags() & Map::wraps_x);
		const int32_t ay = wrapped(plus(city.y(), Field<int32_t>(c.mem, dy)), map.height(), map.wrap_flags() & Map::wraps_y);
		if (!on_map(map, ax, ay)) continue;
		const int32_t viewer = of_player<int32_t>(c, globals::players_id, screen_player(c));
		if (tile_there(c, depth, ax, ay).explored() & bit(viewer)) {
			Field<uint8_t>(c.mem, globals::map_redraw) = 1;
			return;
		}
	}
	if (ending) Field<uint8_t>(c.mem, globals::map_redraw) = 1;
}

// The offsets of a citizen's tile are at -0x14 and -0x10, those of the
// city's own at -8 and -4.
int32_t remove_population(rc::Cpu& c, City city, int32_t count, int32_t race, bool count_nationals) {
	constexpr uint32_t depth = 0x14;
	const uint32_t dx = c.esp - 0x14, dy = c.esp - 0x10, own_dx = c.esp - 8, own_dy = c.esp - 4;
	if (count <= 0) return 0;
	int32_t removed = 0;
	const IdList zs = city.citizens();
	const Map map = the_map(c);
	for (int32_t n = count; n != 0; --n) {
		// A citizen of the race (any for -1), from one drawn at random on.
		bool specialist = false, resisting = false;
		const int32_t start = direct_at<random::draw>(c, depth, the_game(c).random(), u32(plus(zs.last(), 1))) & 0xffff;
		if (zs.last() < 0) continue;
		const int32_t span = plus(zs.last(), 1);
		Citizen z{c.mem, 0};
		for (int32_t i = 0; i <= zs.last(); ++i) {
			const Citizen at{c.mem, zs.object((i + start) % span)};
			if (at && (race == -1 || at.race() == race)) {
				z = at;
				break;
			}
		}
		if (!z) continue;

		if (count_nationals) {
			const Civilization civ = Ptr<Civilization>(c.mem, globals::scenario_civilizations)[u32(z.race())];
			const int32_t nation = static_cast<int32_t>(method_at(c, depth, civ3_race_player, civ.addr));
			if (nation != int32_t{city.owner()})
				Field<int32_t>(c.mem, (globals::players_relations + 4 * 17) + u32(nation) * player_size +
				                          u32(int32_t{city.owner()}) * relation_size) += 1;
		}
		// The tile it worked.
		const int32_t worked = z.tile();
		if (worked) {
			const auto [wx, wy] = around(c, depth, dx, dy, worked, city.x(), city.y());
			if (direct_at<map::in_bounds>(c, depth, map, wx, wy)) {
				direct_at<map::tile_at>(c, depth, wx, wy).city_area() = -1;
				method_at(c, depth, civ3_city_add_or_remove_tile_yield, city.addr, {u32(worked), 0});
			}
		}
		if (z.worker_type() != the_scenario(c).default_citizen()) specialist = true;
		if (z.status()) resisting = true;
		const int32_t index = z.index();
		free_slot(c, depth, zs, index);
		removed = plus(removed, 1);

		const int32_t level = inlined_size_level(c, city);
		city.population().size() = less_one(city.population().size());
		if (specialist) city.population().specialists() = less_one(city.population().specialists());
		if (resisting && int32_t{city.owner()} == screen_player(c)) {
			int32_t left = 0;
			for (int32_t i = 0; zs.last() >= 0 && i <= zs.last(); ++i) {
				const Citizen other{c.mem, direct_at<id_list::object>(c, depth, zs, i)};
				if (other && other.status()) ++left;
			}
			if (!left) {
				call_at(c, depth, civ3_text_param_string, {0, city.name().addr, none, none});
				method_at(c, depth, civ3_main_screen_map_message, globals::main_screen,
				          {u32(int32_t{city.x()}), u32(int32_t{city.y()}), globals::str_resistanceends, 1});
			}
		}
		// A city of another level keeps the food a building that doubles its
		// growth lets it keep, else none.
		if (inlined_size_level(c, city) != level) {
			int32_t granaries = 0;
			for (int32_t b = 0; b < building_count(c); ++b) {
				if (!direct_at<has_improvement>(c, depth, city, b, true)) continue;
				if (direct_at<improvement_obsolete>(c, depth, city, b)) continue;
				if (building(c, b).flags() & Building::doubles_city_growth) ++granaries;
			}
			if (granaries > 0) {
				const int32_t factor = static_cast<int32_t>(
					method_at(c, depth, civ3_player_food_cost_factor, player_of(c, city.owner()).addr, {0}));
				const int32_t at = direct_at<cities::size_level>(c, depth, city);
				const int32_t kept = static_cast<int32_t>(u32(factor) * u32(plus(at, 1)) << 1) / 2;
				city.food() = city.food() < kept ? city.food().get() : kept;
			} else {
				city.food() = 0;
			}
		}

		// Its tiles' yields anew.
		for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
		const auto [ox, oy] = around(c, depth, own_dx, own_dy, 0, city.x(), city.y());
		if (direct_at<map::in_bounds>(c, depth, map, ox, oy)) {
			for (int32_t k = 0; k < 3; ++k) {
				const int32_t yield = direct_at<tile_yield_at>(c, depth, city, k, ox, oy);
				city.tile_yields()[u32(k)] += yield;
			}
		}
		for (int32_t t = 1; t < area_tiles; ++t)
			if (static_cast<uint8_t>(method_at(c, depth, civ3_city_tile_in_area, city.addr, {u32(t)})))
				method_at(c, depth, civ3_city_add_or_remove_tile_yield, city.addr, {u32(t), 1});
		method_at(c, depth, civ3_city_update_food_consumption, city.addr);
		direct_at<recompute_production>(c, depth, city);
		direct_at<recompute_commerce>(c, depth, city);
		direct_at<recompute_happiness>(c, depth, city);
		virtual_at(c, depth, city.addr, City::assign_citizens_slot, {1});
	}
	return removed;
}

// The order's type and id are at -4 and -8. The cost of an order of no known
// type is the original's local that its inlined city_order_cost leaves
// unset, the argument slot of `set_status`: its whole dword.
void sell_improvement(rc::Cpu& c, City city, int32_t building_id, uint32_t set_status) {
	constexpr uint32_t depth = 8;
	const uint32_t type_at = c.esp - 4, id_at = c.esp - 8;
	const auto owner = [&] { return player_of(c, city.owner()); };
	const auto cost = [&](int32_t b) {
		return static_cast<int32_t>(method_at(c, depth, civ3_player_improvement_cost, owner().addr, {u32(b), 0}));
	};
	const auto plain = [&](int32_t b) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_player_improvement_is_plain, owner().addr, {u32(b)})) != 0;
	};
	// The cost of its order, as the original inlines city_order_cost.
	const auto order_cost = [&] {
		const int32_t id = city.order().id();
		switch (city.order().type()) {
		case City::nothing: return 0;
		case City::improvement: return cost(id);
		case City::unit:
			return static_cast<int32_t>(method_at(c, depth, civ3_player_unit_cost, owner().addr, {u32(id), 0}));
		default: return static_cast<int32_t>(set_status);
		}
	};

	// The gold: its cost over the RULE's shield cost in gold.
	const int32_t gold = quotient(c, cost(building_id), Field<int32_t>(c.mem, globals::scenario_shield_cost_in_gold),
	                              "city_sell_improvement");
	set_gold(c, depth, owner(), plus(plus(owner().gold_rest(), owner().gold_key()), gold));

	// With a tech of the flag, a quarter of its cost goes into the production
	// of an order that is no improvement other than a plain one.
	const bool into_production = [&] {
		if (city.order().type() == City::improvement && !plain(city.order().id())) return false;
		if (!direct_at<players::knows_tech_with_flags>(c, depth, owner(), sale_tech)) return false;
		method_at(c, depth, civ3_city_get_order, city.addr, {type_at, id_at});
		if (Field<int32_t>(c.mem, type_at) == City::improvement && !plain(Field<int32_t>(c.mem, id_at))) return false;
		return true;
	}();
	if (into_production) {
		const int32_t shields = cost(building_id) / 4;
		if (shields > 0) {
			if (static_cast<uint8_t>(set_status)) city.status() |= sold;
			const int32_t total = plus(city.shields(), shields);
			city.shields() = total < order_cost() ? total : order_cost();
		}
	}
	direct_at<add_or_remove_improvement>(c, depth, city, building_id, 0u, 0u);
}

// Its shields toward its order set to `shields`, at most the order's cost
// (city_order_cost inlined, asked again for the cap): the cost of an order
// of no known type is `shields`, the original's argument slot there.
void set_shields(rc::Cpu& c, City city, int32_t shields) {
	constexpr uint32_t depth = 8;
	const auto cost = [&] {
		const uint32_t owner = player_of(c, city.owner()).addr;
		const int32_t id = city.order().id();
		switch (city.order().type()) {
		case City::nothing: return 0;
		case City::improvement:
			return static_cast<int32_t>(method_at(c, depth, civ3_player_improvement_cost, owner, {u32(id), 0}));
		case City::unit: return static_cast<int32_t>(method_at(c, depth, civ3_player_unit_cost, owner, {u32(id), 0}));
		default: return shields;
		}
	};
	city.shields() = shields < cost() ? shields : cost();
}

// One of its improvements lost, from a draw of a place to start among them:
// the first it has (not counting those it gets everywhere) that is not a
// wonder, small wonder, palace, aqueduct or hospital. To another `player` it
// is destroyed, and the screen's player told; to its owner, the first of
// those with a maintenance is sold for want of gold, its gold and (where the
// order can take them) its shields gained, and the screen's player told so
// on a game popup on the frame, or the other players in a network game.
// False where none goes.
bool destroy_building(rc::Cpu& c, City city, int32_t player) {
	constexpr uint32_t depth = 0x26d8, popup_at = 0x26c0;
	constexpr uint32_t mp_request_sale = 0x20;
	const uint32_t popup = c.esp - popup_at;
	const auto building = [&](int32_t b) { return Ptr<civ3::biq::Building>(c.mem, globals::scenario_buildings)[u32(b)]; };
	const auto lost = [&](int32_t b) {
		const civ3::biq::Building bldg = building(b);
		if (bldg.characteristics() & (civ3::biq::Building::wonder | civ3::biq::Building::small_wonder)) return false;
		return !(bldg.flags() & (civ3::biq::Building::center_of_empire | civ3::biq::Building::allows_city_level_2 |
		                         civ3::biq::Building::allows_city_level_3));
	};
	const auto text = [&](uint32_t k, uint32_t s) { call_at(c, depth, civ3_text_param_string, {k, s, none, none}); };
	const int32_t from = static_cast<int32_t>(direct_at<civ3::random::draw>(c, depth, the_game(c).random(), building_count(c)) & 0xFFFF);
	for (int32_t i = 0; i < building_count(c); ++i) {
		const int32_t b = (i + from) % building_count(c);
		if (!direct_at<has_improvement>(c, depth, city, b, false) || !lost(b)) continue;
		const int32_t owner = city.owner();
		if (player != owner) {
			direct_at<add_or_remove_improvement>(c, depth, city, b, 0u, 0u);
			if (player == screen_player(c) || owner == screen_player(c)) {
				text(0, city.name().addr);
				text(1, building(b).name().addr);
				method_at(c, depth, civ3_main_screen_map_message, globals::main_screen,
				          {u32(int32_t{city.x()}), u32(int32_t{city.y()}), globals::str_facility_destroyed, 0});
			}
			return true;
		}
		if (!direct_at<improvement_maintenance>(c, depth, city, b)) continue;
		const Player p = player_of(c, owner);
		const int32_t gold = direct_at<improvement_gold>(c, depth, city, b);
		direct_at<civ3::players::set_treasury>(c, depth, p, plus(plus(gold, p.gold_rest()), p.gold_key()));
		if (direct_at<can_take_outside_shields>(c, depth, city, 0)) {
			const int32_t shields = direct_at<improvement_shields>(c, depth, city, b);
			if (shields > 0) direct_at<set_shields>(c, depth, city, plus(city.shields(), shields));
		}
		direct_at<add_or_remove_improvement>(c, depth, city, b, 0u, 0u);
		if (int32_t{city.owner()} != screen_player(c)) return true;
		if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
			const uint32_t r = globals::mp_deferred_popup;
			rc::wr32(c.mem, r, mp_request_sale);
			rc::wr32(c.mem, r + 4, u32(b));
			rc::wr32(c.mem, r + 8, u32(city.id()));
			rc::wr32(c.mem, r + 0xc, none);
			rc::wr32(c.mem, r + 0x10, none);
			return true;
		}
		civ3::ui::construct_game_popup(c, depth, civ3::GamePopup(c, popup));
		text(0, building(b).name().addr);
		text(1, city.name().addr);
		virtual_at(c, depth, popup, civ3::Popup::text_slot, {globals::script_path, globals::str_maintshort, none, 0, 0, 0});
		method_at(c, depth, civ3_main_screen_show_tile, globals::main_screen, {u32(int32_t{city.x()}), u32(int32_t{city.y()})});
		if (static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0})) == 1)
			direct_at<civ3::ui::civilopedia_open>(c, depth, civ3::Civilopedia(c, globals::civilopedia), globals::str_gcon_treasury, 1);
		civ3::ui::destroy_game_popup(c, depth, civ3::GamePopup(c, popup));
		return true;
	}
	return false;
}

void despawn_sea_and_air_units(rc::Cpu& c, City city, int32_t player) {
	constexpr uint32_t depth = 0;
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (!u || u.x() != city.x() || u.y() != city.y()) continue;
		const int32_t kind = type_of(c, u.type()).unit_class();
		if (kind != air && kind != sea) continue;
		if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)))
			direct_at<net::despawn>(c, depth, the_mp_object(c), u.id(), player, 0, 0, 0, 0);
		else
			direct_at<units::despawn>(c, depth, u, player, false, false, false, false, false, false);
	}
}

} // namespace civ3::cities

namespace civ3::trade_net {

// The connections are the game's trade network's, whatever `net` is; the
// resources are `net`'s.
void remove_city(rc::Cpu& c, TradeNet net, int32_t city, int32_t player) {
	constexpr uint32_t depth = 0;
	const Game game = the_game(c);
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player q = civ3::player(c, k);
		if (!(game.player_bits() & bit(q.id())) && player != static_cast<int32_t>(k)) continue;
		if (q.at_war()[u32(player)]) continue;
		method_at(c, depth, civ3_trade_net_recompute_player_connections, globals::trade_net, {k, 1, 0, u32(city)});
	}
	method_at(c, depth, civ3_trade_net_recompute_resources, net.addr, {0});
}

// A city added: the connections of each player in the game that is not at
// war with its owner recomputed from the city its tile connects to for the
// player, or from the city itself, then `net`'s resources.
void add_city(rc::Cpu& c, TradeNet net, City city) {
	constexpr uint32_t depth = 0x14;
	const Game game = the_game(c);
	for (uint32_t k = 1; k < Player::count; ++k) {
		const Player q = civ3::player(c, k);
		if (!(game.player_bits() & bit(q.id()))) continue;
		if (q.at_war()[u32(city.owner())]) continue;
		int32_t from = tile_there(c, depth, city.x(), city.y()).connected_city()[k];
		if (from == -1) from = city.id();
		method_at(c, depth, civ3_trade_net_recompute_player_connections, globals::trade_net, {k, 1, 0, u32(from)});
	}
	method_at(c, 0, civ3_trade_net_recompute_resources, net.addr, {0});
}

} // namespace civ3::trade_net

CIV3_ADAPTER(trade_net_add_city, civ3::trade_net::add_city);
CIV3_ADAPTER(city_raze, civ3::cities::raze);
CIV3_ADAPTER(city_remove_population, civ3::cities::remove_population);
CIV3_ADAPTER(city_sell_improvement, civ3::cities::sell_improvement);
CIV3_ADAPTER(city_set_shields, civ3::cities::set_shields);
CIV3_ADAPTER(city_destroy_building, civ3::cities::destroy_building);
CIV3_ADAPTER(city_despawn_sea_and_air_units, civ3::cities::despawn_sea_and_air_units);
CIV3_ADAPTER(trade_net_remove_city, civ3::trade_net::remove_city);

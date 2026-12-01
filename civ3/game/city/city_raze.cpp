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

#include "civ3/game/replay.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/globals.h"
#include "civ3/engine/snippets.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map_queries.h"
#include "civ3/source_literals.h"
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
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

#include <utility>

namespace {

using civ3::City;
using civ3::Citizen;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::TradeNet;
using civ3::Unit;
using civ3::biq::Building;
using civ3::biq::Civilization;
using civ3::biq::UnitType;
using civ3::biq::WorkerJob;
constexpr uint32_t none = 0xFFFFFFFFu;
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
// The tech flag of the techs that let a sale's gold go into the production
// [guess: what the flag is], and the status bit a sale may set
// [guess: what it means].
constexpr uint32_t sale_tech = 0x40, sold = 0x10;

int32_t less_one(int32_t v) {
	const int32_t w = v - 1;
	return w < 0 ? 0 : w;
}

// The tile's index, as the original inlines tile_at's: unchecked.
// The n-th tile around (x, y), by neighbor_offset's offsets at dx and dy,
// through map::wrap_x and wrap_y.
std::pair<int32_t, int32_t> around(civ3::GameState& rules_state, int32_t& dx, int32_t& dy, int32_t n, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	civ3::map::neighbor_offset(n, &dx, &dy);
	const int32_t nx = map->wrap_x(x + dx);
	const int32_t ny = map->wrap_y(y + dy);
	return {nx, ny};
}
// A coordinate plus an offset, wrapped once around a size, as the original
// inlines map::wrap_x and wrap_y.

// A slot of a list freed: its object handed to the deferred deletion and the
// slot put first on the free list.
void free_slot(civ3::GameState& rules_state, IdList* list, int32_t id) {
	if (!list->slots || id < 0 || id > list->last || !list->slots[id].item) return;
	civ3::id_list::deferred_delete(rules_state, list->slots[id].item);
	list->slots[id].item = 0;
	list->slots[id].next_free = list->free_head;
	list->free_head = id;
	list->free_count += 1;
}

// idiv's: a divide error for none and for the one quotient that does not fit.

} // namespace

// neighbor_offset's offsets are at -0x28 and -0x24 for the tiles around the
// city, and at -0x10 and -0x14 for those around the others.
void civ3::City::raze(civ3::GameState& rules_state, int32_t player, bool ending) {
	City* city = this;
	int32_t other_dy_storage{};
	int32_t other_dx_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage, &other_dx = other_dx_storage, &other_dy = other_dy_storage;
	const int32_t level = city->culture_level;
	const int32_t id = city->id;
	const int32_t x = city->x, y = city->y;
	const int32_t landmass =
		static_cast<int16_t>(map::tile_at(rules_state, x, y)->get_landmass());
	const int32_t owner = city->owner;
	Map* map = &rules_state.scenario.map;
	Game* game = &rules_state.game;
	const auto here = [&] { return civ3::map::tile_at(rules_state, x, y); };
	{
		Tile* t = here();
		t->has_railroad(rules_state, 0);
		t->has_road(rules_state, 0);
	}
	// Its unhappiness of the draft, of rushing and of propaganda, which the
	// nearest of its owner's cities takes where the owner razes it.
	const int32_t draft = city->draft_unhappy_turns, rush = city->rush_unhappy_turns;
	const int32_t propaganda = city->propaganda_unhappy;
	city->remove_population(rules_state, city->population.size, -1, false);

	// Its order no longer counts among its owner's.
	const int32_t order_type = city->order.type, order_id = city->order.id;
	if (order_type == City::improvement) {
		civ3::player(rules_state, owner)->improvements_ordered[order_id] -= 1;
	} else if (order_type == City::unit) {
		civ3::player(rules_state, owner)->units_ordered[order_id] -= 1;
		civ3::player(rules_state, owner)->remove_unit_strategies(rules_state, order_id, 1);
	}
	city->despawn_sea_and_air_units(rules_state, player);

	// The players' cities by landmass that it was, and the units whose city
	// it was.
	for (uint32_t k = 1; k < Player::count; ++k) {
		Player* q = civ3::player(rules_state, k);
		if (!(game->player_bits & civ3::bit(q->id))) continue;
		if (q->unknown_1608[landmass] == id) q->unknown_1608[landmass] = -1;
		if (q->unknown_160c[landmass] == id) q->unknown_160c[landmass] = -1;
	}
	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (u && u->ai_city == id) u->ai_city = -1;
	}

	// The capital: the spaceship lost, the owner's new capital.
	if (city->id == civ3::player(rules_state, city->owner)->capital) {
		civ3::player(rules_state, owner)->lose_spaceship(rules_state, player);
		civ3::player(rules_state, owner)->choose_capital(rules_state, city);
	}
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b)
		if (city->has_improvement(rules_state, b, false))
			city->add_or_remove_improvement(rules_state, b, 0u, 0u);
	here()->set_city(-1);

	// The tiles of its area: out of a city's area where no other city is
	// around them, and no longer its.
	for (int32_t k = 0; k < area_tiles; ++k) {
		const auto [ax, ay] = around(rules_state, dx, dy, k, x, y);
		if (!map->in_bounds(ax, ay)) continue;
		bool alone = true;
		for (int32_t j = 0; j < area_tiles; ++j) {
			const auto [bx, by] = around(rules_state, dx, dy, j, ax, ay);
			if (map->in_bounds(bx, by) && civ3::map::tile_at(rules_state, bx, by)->has_city()) alone = false;
		}
		if (alone) civ3::map::tile_at(rules_state, ax, ay)->clear_flags(rules_state, static_cast<int32_t>(features), area_feature, static_cast<int32_t>(none), static_cast<int32_t>(none));
		if (civ3::map::tile_at(rules_state, ax, ay)->city_area == id) civ3::map::tile_at(rules_state, ax, ay)->city_area = -1;
	}

	// The counts of cities, its tile's, and its slot of the list.
	civ3::player(rules_state, owner)->city_count -= 1;
	civ3::player(rules_state, owner)->cities_on_landmass[landmass] -= 1;
	game->city_count -= 1;
	game->per_continent[landmass] -= 1;
	here()->set_unknown_24(1);
	free_slot(rules_state, &rules_state.city_list, id);
	rules_state.trade_net.remove_city(rules_state, id, owner);

	// Its tile's road and railroad where the owner lacks their techs.
	Player* p = civ3::player(rules_state, owner);
	const auto jobs = rules_state.scenario.worker_jobs;
	if (!p->has_tech(rules_state, jobs[road_job].required_tech))
		here()->clear_flags(rules_state, static_cast<int32_t>(overlays), road, x, y);
	if (!p->has_tech(rules_state, jobs[railroad_job].required_tech))
		here()->clear_flags(rules_state, static_cast<int32_t>(overlays), railroad, x, y);

	map->recompute_borders(rules_state);
	civ3::game::the_interface().refresh_map(int32_t{city->x}, int32_t{city->y}, level + 1);
	const uint32_t territory = static_cast<uint32_t>(civ3::map::tile_at(rules_state, city->x, city->y)->get_territory()) & 0xff;
	rules_state.replay.add(rules_state, static_cast<int32_t>(territory) == owner ? replay_razed_own : replay_razed, city->owner, static_cast<int16_t>(city->x), static_cast<int16_t>(city->y), city->name.ptr(), 0);

	// Every city's area marked again.
	IdList* cities = &rules_state.city_list;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* other = find_city(cities, i);
		if (!other) continue;
		for (int32_t k = 0; k < area_tiles; ++k) {
			const auto [ax, ay] = around(rules_state, other_dx, other_dy, k, other->x, other->y);
			if (map->in_bounds(ax, ay))
				civ3::map::tile_at(rules_state, ax, ay)->set_flags(rules_state, static_cast<int32_t>(features), area_feature, static_cast<int32_t>(none), static_cast<int32_t>(none));
		}
	}

	// Razed by its owner: the nearest of its cities takes its unhappiness.
	if (owner == player) {
		City* near = civ3::map::nearest_city(rules_state, x, y, owner, static_cast<int32_t>(none), static_cast<int32_t>(none), static_cast<int32_t>(none), nullptr);
		if (near) {
			near->draft_unhappy_turns += draft;
			near->rush_unhappy_turns += rush;
			near->propaganda_unhappy += propaganda;
		}
	}
	{
		Tile* t = here();
		t->clear_flags(rules_state, static_cast<int32_t>(overlays), city_overlays, x, y);
		t->has_railroad(rules_state, 0);
		t->has_road(rules_state, 0);
	}
	if (!ending) p->check_elimination(rules_state, landmass, player, false);
	for (uint32_t k = 1; k < Player::count; ++k) {
		Player* q = civ3::player(rules_state, k);
		if (game->player_bits & civ3::bit(q->id)) q->recompute_landmasses(rules_state, true);
	}

	// The map redrawn where the screen player has explored a tile of its
	// area, and always in a player's end.
	for (int32_t k = 0; k < area_tiles; ++k) {
		map::neighbor_offset(k, &dx, &dy);
		const int32_t ax = civ3::map::wrap_coord(city->x + dx, map->width, map->wrap_flags & Map::wraps_x);
		const int32_t ay = civ3::map::wrap_coord(city->y + dy, map->height, map->wrap_flags & Map::wraps_y);
		if (!map->in_bounds(ax, ay)) continue;
		const int32_t viewer = civ3::player(rules_state, civ3::game::the_interface().screen_player())->id;
		if (civ3::map::tile_at(rules_state, ax, ay)->explored & civ3::bit(viewer)) {
			civ3::game::the_interface().redraw_map();
			return;
		}
	}
	if (ending) civ3::game::the_interface().redraw_map();
}

// The offsets of a citizen's tile are at -0x14 and -0x10, those of the
// city's own at -8 and -4.
int32_t civ3::City::remove_population(civ3::GameState& rules_state, int32_t count, int32_t race, bool count_nationals) {
	City* city = this;
	int32_t own_dy_storage{};
	int32_t own_dx_storage{};
	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage, &own_dx = own_dx_storage, &own_dy = own_dy_storage;
	if (count <= 0) return 0;
	int32_t removed = 0;
	IdList* zs = &city->citizens;
	Map* map = &rules_state.scenario.map;
	for (int32_t n = count; n != 0; --n) {
		// A citizen of the race (any for -1), from one drawn at random on.
		bool specialist = false, resisting = false;
		const int32_t start = rules_state.game.random.draw(static_cast<uint32_t>(zs->last + 1)) & 0xffff;
		if (zs->last < 0) continue;
		const int32_t span = zs->last + 1;
		Citizen* z = nullptr;
		for (int32_t i = 0; i <= zs->last; ++i) {
			Citizen* at{static_cast<Citizen*>((zs->object((i + start) % span)))};
			if (at && (race == -1 || at->race == race)) {
				z = at;
				break;
			}
		}
		if (!z) continue;

		if (count_nationals) {
			Civilization* civ = &rules_state.scenario.civilizations[z->race];
			const int32_t nation = civ->player(rules_state);
			if (nation != int32_t{city->owner})
				civ3::player(rules_state, nation)->relations[city->owner][Player::units_lost] += 1;
		}
		// The tile it worked.
		const int32_t worked = z->tile;
		if (worked) {
			const auto [wx, wy] = around(rules_state, dx, dy, worked, city->x, city->y);
			if (map->in_bounds(wx, wy)) {
				map::tile_at(rules_state, wx, wy)->city_area = -1;
				city->add_or_remove_tile_yield(rules_state, worked, false);
			}
		}
		if (z->worker_type != rules_state.scenario.default_citizen) specialist = true;
		if (z->status) resisting = true;
		const int32_t index = z->index;
		free_slot(rules_state, zs, index);
		removed = removed + 1;

		const int32_t level = city->size_level(rules_state);
		city->population.size = less_one(city->population.size);
		if (specialist) city->population.specialists = less_one(city->population.specialists);
		if (resisting && int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
			int32_t left = 0;
			for (int32_t i = 0; zs->last >= 0 && i <= zs->last; ++i) {
				Citizen* other(static_cast<Citizen*>(id_list::object(zs, i)));
				if (other && other->status) ++left;
			}
			if (!left) {
				civ3::engine::text_param_string(0, city->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
				civ3::game::the_interface().map_message(int32_t{city->x}, int32_t{city->y}, ::civ3::source_literals::str_resistanceends.ptr(), 1);
			}
		}
		// A city of another level keeps the food a building that doubles its
		// growth lets it keep, else none.
		if (city->size_level(rules_state) != level) {
			int32_t granaries = 0;
			for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
				if (!city->has_improvement(rules_state, b, true)) continue;
				if (city->improvement_obsolete(rules_state, b)) continue;
				if (civ3::scenario::building(rules_state, b)->flags & Building::doubles_city_growth) ++granaries;
			}
			if (granaries > 0) {
				const int32_t factor = static_cast<int32_t>(
					static_cast<uint32_t>(civ3::player(rules_state, city->owner)->food_cost_factor(rules_state, false)));
				const int32_t at = city->size_level(rules_state);
				const int32_t kept = static_cast<int32_t>(static_cast<uint32_t>(factor) * static_cast<uint32_t>(at + 1) << 1) / 2;
				city->food = city->food < kept ? city->food : kept;
			} else {
				city->food = 0;
			}
		}

		// Its tiles' yields anew.
		for (uint32_t k = 0; k < 3; ++k) city->tile_yields[k] = 0;
		const auto [ox, oy] = around(rules_state, own_dx, own_dy, 0, city->x, city->y);
		if (map->in_bounds(ox, oy)) {
			for (int32_t k = 0; k < 3; ++k) {
				const int32_t yield = city->tile_yield_at(rules_state, k, ox, oy);
				city->tile_yields[k] += yield;
			}
		}
		for (int32_t t = 1; t < area_tiles; ++t)
			if (city->tile_in_area(rules_state, t))
				city->add_or_remove_tile_yield(rules_state, t, true);
		city->update_food_consumption(rules_state);
		city->recompute_production(rules_state);
		city->recompute_commerce(rules_state);
		city->recompute_happiness(rules_state);
		city->assign_citizens(rules_state, 1);
	}
	return removed;
}

// The order's type and id are at -4 and -8. The cost of an order of no known
// type is the original's local that its inlined city_order_cost leaves
// unset, the argument slot of `set_status`: its whole dword.
void civ3::City::sell_improvement(civ3::GameState& rules_state, int32_t building_id, uint32_t set_status) {
	City* city = this;
	int32_t id_at_storage{};
	int32_t type_at_storage{};
	int32_t& type_at = type_at_storage, &id_at = id_at_storage;
	const auto owner = [&] { return civ3::player(rules_state, city->owner); };
	const auto cost = [&](int32_t b) {
		return owner()->improvement_cost(rules_state, b, false);
	};
	const auto plain = [&](int32_t b) {
		return static_cast<uint8_t>(owner()->improvement_is_plain(rules_state, b)) != 0;
	};
	// The cost of its order, as the original inlines city_order_cost.
	const auto order_cost = [&] {
		const int32_t id = city->order.id;
		switch (city->order.type) {
		case City::nothing: return 0;
		case City::improvement: return cost(id);
		case City::unit:
			return owner()->unit_cost(rules_state, id, false);
		default: return static_cast<int32_t>(set_status);
		}
	};

	// The gold: its cost over the RULE's shield cost in gold.
	const int32_t gold = civ3::checked_div(cost(building_id), rules_state.scenario.rules.shield_cost_in_gold, "City::sell_improvement");
	owner()->set_treasury(owner()->gold_rest + owner()->gold_key + gold);

	// With a tech of the flag, a quarter of its cost goes into the production
	// of an order that is no improvement other than a plain one.
	const bool into_production = [&] {
		if (city->order.type == City::improvement && !plain(city->order.id)) return false;
		if (!owner()->knows_tech_with_flags(rules_state, sale_tech)) return false;
		city->get_order(&type_at, &id_at);
		if (type_at == City::improvement && !plain(id_at)) return false;
		return true;
	}();
	if (into_production) {
		const int32_t shields = cost(building_id) / 4;
		if (shields > 0) {
			if (static_cast<uint8_t>(set_status)) city->status |= sold;
			const int32_t total = city->shields + shields;
			city->shields = total < order_cost() ? total : order_cost();
		}
	}
	city->add_or_remove_improvement(rules_state, building_id, 0u, 0u);
}

// Its shields toward its order set to `shields`, at most the order's cost
// (city_order_cost inlined, asked again for the cap): the cost of an order
// of no known type is `shields`, the original's argument slot there.
void civ3::City::set_shields(civ3::GameState& rules_state, int32_t shields) {
	City* city = this;
	const auto cost = [&] {
		Player* owner = civ3::player(rules_state, city->owner);
		const int32_t id = city->order.id;
		switch (city->order.type) {
		case City::nothing: return 0;
		case City::improvement:
			return owner->improvement_cost(rules_state, id, false);
		case City::unit: return owner->unit_cost(rules_state, id, false);
		default: return shields;
		}
	};
	city->shields = shields < cost() ? shields : cost();
}

// One of its improvements lost, from a draw of a place to start among them:
// the first it has (not counting those it gets everywhere) that is not a
// wonder, small wonder, palace, aqueduct or hospital. To another `player` it
// is destroyed, and the screen's player told; to its owner, the first of
// those with a maintenance is sold for want of gold, its gold and (where the
// order can take them) its shields gained, and the screen's player told so
// on a game popup on the frame, or the other players in a network game.
// False where none goes.
bool civ3::City::destroy_building(civ3::GameState& rules_state, int32_t player) {
	City* city = this;
	constexpr uint32_t mp_request_sale = 0x20;
	const auto lost = [&](int32_t b) {
		civ3::biq::Building* bldg = civ3::scenario::building(rules_state, b);
		if (bldg->characteristics & (civ3::biq::Building::wonder | civ3::biq::Building::small_wonder)) return false;
		return !(bldg->flags & (civ3::biq::Building::center_of_empire | civ3::biq::Building::allows_city_level_2 |
		                         civ3::biq::Building::allows_city_level_3));
	};
	const auto text = [&](uint32_t k, char* s) { civ3::engine::text_param_string(k, s, static_cast<int32_t>(none), static_cast<int32_t>(none)); };
	const int32_t from = static_cast<int32_t>(rules_state.game.random.draw(rules_state.scenario.building_count) & 0xFFFF);
	for (int32_t i = 0; i < rules_state.scenario.building_count; ++i) {
		const int32_t b = (i + from) % rules_state.scenario.building_count;
		if (!city->has_improvement(rules_state, b, false) || !lost(b)) continue;
		const int32_t owner = city->owner;
		if (player != owner) {
			city->add_or_remove_improvement(rules_state, b, 0u, 0u);
			if (player == civ3::game::the_interface().screen_player() || owner == civ3::game::the_interface().screen_player()) {
				text(0, city->name.ptr());
				text(1, civ3::scenario::building(rules_state, b)->name.ptr());
				civ3::game::the_interface().map_message(int32_t{city->x}, int32_t{city->y}, ::civ3::source_literals::str_facility_destroyed.ptr(), 0);
			}
			return true;
		}
		if (!city->improvement_maintenance(rules_state, b)) continue;
		Player* p = civ3::player(rules_state, owner);
		const int32_t gold = city->improvement_gold(rules_state, b);
		p->set_treasury(gold + p->gold_rest + p->gold_key);
		if (city->can_take_outside_shields(rules_state, 0)) {
			const int32_t shields = city->improvement_shields(rules_state, b);
			if (shields > 0) city->set_shields(rules_state, city->shields + shields);
		}
		city->add_or_remove_improvement(rules_state, b, 0u, 0u);
		if (int32_t{city->owner} != civ3::game::the_interface().screen_player()) return true;
		if (civ3::net::is_multiplayer()) {
			civ3::MpObject* mp = &civ3::the_mp_object();
			mp->deferred_popup = mp_request_sale;
			mp->deferred_args[0] = b;
			mp->deferred_args[1] = city->id;
			mp->deferred_args[2] = -1;
			mp->deferred_args[3] = -1;
			return true;
		}
		civ3::game::Popup popup(civ3::game::PopupKind::own);
		text(0, civ3::scenario::building(rules_state, b)->name.ptr());
		text(1, city->name.ptr());
		popup.text(::civ3::source_literals::str_maintshort.ptr(), -1, nullptr, 0);
		civ3::game::the_interface().show_tile(int32_t{city->x}, int32_t{city->y});
		if (popup.show() == 1)
			civ3::game::the_interface().open_civilopedia(::civ3::source_literals::str_gcon_treasury.ptr(), 1);
		popup.end(civ3::game::PopupEnd::destroy);
		return true;
	}
	return false;
}

void civ3::City::despawn_sea_and_air_units(civ3::GameState& rules_state, int32_t player) {
	City* city = this;
	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (!u || u->x != city->x || u->y != city->y) continue;
		const int32_t kind = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
		if (kind != air && kind != sea) continue;
		if (civ3::net::is_multiplayer())
			the_mp_object().MpObject::despawn(u->id, player, 0, 0, 0, 0);
		else
			u->despawn(rules_state, player, false, false, false, false, false, false);
	}
}

// The connections are the game's trade network's, whatever `net` is; the
// resources are `net`'s.
void civ3::TradeNet::remove_city(civ3::GameState& rules_state, int32_t city, int32_t player) {
	TradeNet* net = this;
	Game* game = &rules_state.game;
	for (uint32_t k = 1; k < Player::count; ++k) {
		Player* q = civ3::player(rules_state, k);
		if (!(game->player_bits & civ3::bit(q->id)) && player != static_cast<int32_t>(k)) continue;
		if (q->at_war[player]) continue;
		rules_state.trade_net.recompute_player_connections(rules_state, static_cast<int32_t>(k), true, false, city);
	}
	net->recompute_resources(rules_state, false);
}

// A city added: the connections of each player in the game that is not at
// war with its owner recomputed from the city its tile connects to for the
// player, or from the city itself, then `net`'s resources.
void civ3::TradeNet::add_city(civ3::GameState& rules_state, City* city) {
	TradeNet* net = this;
	Game* game = &rules_state.game;
	for (uint32_t k = 1; k < Player::count; ++k) {
		Player* q = civ3::player(rules_state, k);
		if (!(game->player_bits & civ3::bit(q->id))) continue;
		if (q->at_war[city->owner]) continue;
		int32_t from = civ3::map::tile_at(rules_state, city->x, city->y)->connected_city[k];
		if (from == -1) from = city->id;
		rules_state.trade_net.recompute_player_connections(rules_state, static_cast<int32_t>(k), true, false, from);
	}
	net->recompute_resources(rules_state, false);
}


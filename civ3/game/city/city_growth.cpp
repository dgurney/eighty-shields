// A city's growth each turn (civ3/include/civ3/game/city.h): the food it
// stores, its starvation, and the citizens it gains.

#include "civ3/globals.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/snippets.h"
#include "civ3/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/government.h"
#include "civ3/exe_names.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_starve, "STARVE");

} // namespace source_literals
} // namespace

namespace {

using civ3::Tile;
constexpr uint32_t none = 0xFFFFFFFFu;
// The largest city, and the area's tiles (neighbor_offset's 0 to 20).
constexpr int32_t largest_size = 0xff, area_tiles = 21;
// The wonders that grow every city of their owner (count_wonders_with_flag's
// flag 0x200).
constexpr uint32_t grows_cities = 0x200;
// The preference that keeps the screen's player from hearing that a city
// needs an improvement to grow, which its popup's fourth choice sets.
constexpr uint32_t no_growth_reports = 0x400000;

int32_t saturated_plus_one(int32_t v) { return static_cast<int32_t>(static_cast<uint32_t>(v) + 1) >= INT32_MAX ? INT32_MAX : v + 1; }

} // namespace

// Its food's turn: its surplus stored. Below none, it starves: its store
// emptied, a citizen lost (STARVE for the screen's player outside a network
// game), and a city of none left razed, the map redrawn where the screen's
// player sees it and its owner checked for elimination. At twice its
// owner's food factor times its size level and one, it grows, unless it
// needs an improvement to grow: then the store keeps that much, and the
// screen's player hears of it every 32 turns. Growing, it keeps half its
// box where it has a granary not obsolete, else none; it gains a citizen,
// and another where its owner has a wonder that grows cities and it needs no
// improvement. Its locals stay where the original's frame has them.
void civ3::City::grow(civ3::GameState& rules_state) {
	City* city = this;

	int32_t second_id_storage{};
	int32_t first_id_storage{};
	int32_t& first_id = first_id_storage, &second_id = second_id_storage;
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = second_id_storage, &own_dy = first_id_storage;
	const uint8_t own = city->owner;
	Player* owner = player(rules_state, own);
	const auto x = static_cast<uint32_t>(int32_t{city->x}), y = static_cast<uint32_t>(int32_t{city->y});
	city->food = static_cast<int32_t>(static_cast<uint32_t>(city->food) + static_cast<uint32_t>(city->yields[City::food_surplus]));
	Map* map = &rules_state.scenario.map;
	if (city->food < 0) {
		city->food = 0;
		if (int32_t{own} == civ3::game::the_interface().screen_player() && !static_cast<uint8_t>(civ3::net::is_multiplayer())) {
			civ3::engine::text_param_string(0, city->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
			civ3::game::the_interface().map_message(static_cast<int32_t>(x), static_cast<int32_t>(y), ::source_literals::str_starve.ptr(), 1);
		}
		city->remove_population(rules_state, 1, -1, true);
		if (city->population.size == 0) {
			city->raze(rules_state, int32_t{own}, false);
			if (civ3::game::the_interface().tile_on_screen(static_cast<int32_t>(x), static_cast<int32_t>(y), 0, 0)) {
				const int32_t screen_id = civ3::player(rules_state, civ3::game::the_interface().screen_player())->id;
				if (map->tile_at(rules_state, city->x, city->y)->explored & 1u << (static_cast<uint32_t>(screen_id) & 31))
					civ3::game::the_interface().redraw_map();
			}
			Tile* t = map->tile_at(rules_state, city->x, city->y);
			const auto landmass = static_cast<int16_t>(t->get_landmass());
			owner->check_elimination(rules_state, int32_t{landmass}, 0, false);
			return;
		}
		civ3::game::the_interface().redraw_explored_tile(static_cast<int32_t>(x), static_cast<int32_t>(y));
		return;
	}
	const auto box = [&] {
		const int32_t factor = owner->food_cost_factor(rules_state, false);
		return static_cast<int32_t>(static_cast<uint32_t>(factor) * static_cast<uint32_t>(city->size_level(rules_state) + 1) * 2);
	};
	if (city->food < box()) return;
	if (const int32_t needed = city->requires_improvement_to_grow(rules_state); needed != -1) {
		city->food = box();
		if (int32_t{own} != civ3::game::the_interface().screen_player()) return;
		if (rules_state.game.turn & 0x1f) return;
		if (rules_state.game.preferences & no_growth_reports) return;
		civ3::game::the_interface().needs_improvement(city, needed);
		return;
	}
	int32_t granaries = 0;
	biq::Building* buildings = rules_state.scenario.buildings;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true)) continue;
		const int32_t obsolete = buildings[b].obsolete_by;
		if (obsolete >= 0 && player(rules_state, city->owner)->has_tech(rules_state, obsolete)) continue;
		if (buildings[b].flags & biq::Building::doubles_city_growth) ++granaries;
	}
	if (granaries > 0) {
		const int32_t size = city->population.size;
		biq::Rules* rules = &rules_state.scenario.rules;
		const int32_t level = size > rules->city_level_max_size[1] ? 2 : size > rules->city_level_max_size[0] ? 1 : 0;
		const int32_t factor = player(rules_state, city->owner)->food_cost_factor(rules_state, false);
		city->food = static_cast<int32_t>(static_cast<uint32_t>(factor) * static_cast<uint32_t>(level + 1) * 2) / 2;
	} else {
		city->food = 0;
	}
	const auto add_citizen = [&](int32_t& id_at) {
		Citizen* z = city->citizens.add(&id_at);
		if (!z) return false;
		const int32_t race = civ3::player(rules_state, city->owner)->race;
		z->init(rules_state, id_at, city->id, race);
		city->population.size = saturated_plus_one(city->population.size);
		for (uint32_t k = 0; k < 3; ++k) city->tile_yields[k] = 0;
		return true;
	};
	if (city->population.size < largest_size && add_citizen(first_id)) {
		city->add_or_remove_tile_yield(rules_state, 0, true);
		for (int32_t n = 1; n < area_tiles; ++n) {
			map::neighbor_offset(n, &dx, &dy);
			const int32_t tx = map->wrap_x(static_cast<int32_t>(x + static_cast<uint32_t>(dx)));
			const int32_t ty = map->wrap_y(static_cast<int32_t>(y + static_cast<uint32_t>(dy)));
			if (!map->in_bounds(tx, ty)) continue;
			if (map::tile_at(rules_state, tx, ty)->city_area != city->id) continue;
			city->add_or_remove_tile_yield(rules_state, n, true);
		}
		city->recompute_food_and_yields(rules_state);
		city->assign_citizens(rules_state, 0);
	}
	if (player(rules_state, city->owner)->count_wonders_with_flag(rules_state, grows_cities, nullptr) > 0 &&
	    city->requires_improvement_to_grow(rules_state) == -1) {
		if (city->population.size < largest_size && add_citizen(second_id)) {
			map::neighbor_offset(0, &dx, &own_dy);
			const int32_t tx = map->wrap_x(static_cast<int32_t>(x + static_cast<uint32_t>(dx)));
			// The original keeps ty in its frame, 0x14 below the entry esp
			// (0x004b25d7), where only the loop's argument reads it
			// (0x004b25e6): nothing takes the slot's address, and the
			// function reads it no more before it returns.
			const int32_t ty = map->wrap_y(static_cast<int32_t>(y + static_cast<uint32_t>(own_dy)));
			if (map->in_bounds(tx, ty))
				for (int32_t k = 0; k < 3; ++k)
					city->tile_yields[k] = static_cast<int32_t>(
						static_cast<uint32_t>(city->tile_yields[k]) +
						static_cast<uint32_t>(city->tile_yield_at(rules_state, k, tx, ty)));
			for (int32_t n = 1; n < area_tiles; ++n)
				if (city->tile_in_area(rules_state, n)) city->add_or_remove_tile_yield(rules_state, n, true);
			city->update_food_consumption(rules_state);
			city->recompute_production(rules_state);
			city->recompute_commerce(rules_state);
			city->recompute_happiness(rules_state);
			city->assign_citizens(rules_state, 0);
		}
	}
	civ3::game::the_interface().redraw_explored_tile(static_cast<int32_t>(x), static_cast<int32_t>(y));
}


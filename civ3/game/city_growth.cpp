// A city's growth each turn (civ3/include/civ3/game/city.h): the food it
// stores, its starvation, and the citizens it gains.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_HAND_WRITTEN(main_screen_tile_on_screen);
CIV3_HAND_WRITTEN(main_screen_redraw_explored_tile);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(player_leader_gender);
CIV3_HAND_WRITTEN(government_leader_title);

namespace {

using civ3::Field;
using civ3::Tile;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(civ3::Player::Layout);
constexpr uint32_t none = 0xFFFFFFFFu;
// The largest city, and the area's tiles (neighbor_offset's 0 to 20).
constexpr int32_t largest_size = 0xff, area_tiles = 21;
// The wonders that grow every city of their owner (count_wonders_with_flag's
// flag 0x200).
constexpr uint32_t grows_cities = 0x200;
// The preference that keeps the screen's player from hearing that a city
// needs an improvement to grow, which its popup's fourth choice sets.
constexpr uint32_t no_growth_reports = 0x400000;
// The multiplayer request of that popup (mp_deferred_popup's kind).
constexpr uint32_t mp_request_population_limit = 0x100;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
int32_t tile_index(const civ3::Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
int32_t saturated_plus_one(int32_t v) { return static_cast<int32_t>(u32(v) + 1) >= INT32_MAX ? INT32_MAX : v + 1; }

} // namespace

namespace civ3::cities {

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
void grow(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x24;
	const uint32_t entry = c.esp;
	const uint32_t first_id = entry - 0xc, second_id = entry - 4;
	const gaddr<int32_t> dx(entry - 8), dy(entry - 4), own_dy(entry - 0xc);
	const uint8_t own = city.owner();
	const Player owner = player(c, own);
	const auto x = u32(int32_t{city.x()}), y = u32(int32_t{city.y()});
	city.food() = static_cast<int32_t>(u32(city.food()) + u32(city.yields()[City::food_surplus]));
	const Map map = the_map(c);
	if (city.food() < 0) {
		city.food() = 0;
		if (int32_t{own} == screen_player(c) && !static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
			call_at(c, depth, civ3_text_param_string, {0, city.name().addr, none, none});
			method_at(c, depth, civ3_main_screen_map_message, globals::main_screen, {x, y, globals::str_starve, 1});
		}
		direct_at<remove_population>(c, depth, city, 1, -1, true);
		if (city.population().size() == 0) {
			direct_at<raze>(c, depth, city, int32_t{own}, false);
			if (static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_tile_on_screen, globals::main_screen, {x, y, 0, 0}))) {
				const int32_t screen_id = Field<int32_t>(c.mem, globals::players_id + u32(screen_player(c)) * player_size);
				if (direct_at<map::tile>(c, depth, map, tile_index(map, city.x(), city.y())).explored() & 1u << (u32(screen_id) & 31))
					Field<uint8_t>(c.mem, globals::map_redraw) = 1;
			}
			const Tile t = direct_at<map::tile>(c, depth, map, tile_index(map, city.x(), city.y()));
			const auto landmass = static_cast<int16_t>(t.call_virtual(c, Tile::get_landmass_slot));
			direct_at<players::check_elimination>(c, depth, owner, int32_t{landmass}, 0, false);
			return;
		}
		method_at(c, depth, civ3_main_screen_redraw_explored_tile, globals::main_screen, {x, y});
		return;
	}
	const auto box = [&] {
		const int32_t factor = direct_at<players::food_cost_factor>(c, depth, owner, false);
		return static_cast<int32_t>(u32(factor) * u32(direct_at<size_level>(c, depth, city) + 1) * 2);
	};
	if (city.food() < box()) return;
	if (const int32_t needed = direct_at<requires_improvement_to_grow>(c, depth, city); needed != -1) {
		city.food() = box();
		if (int32_t{own} != screen_player(c)) return;
		if (the_game(c).turn() & 0x1f) return;
		if (the_game(c).preferences() & no_growth_reports) return;
		direct_at<ui::main_screen_needs_improvement>(c, depth, MainScreen(c, globals::main_screen), city, needed);
		return;
	}
	int32_t granaries = 0;
	const Ptr<biq::Building> buildings(c.mem, globals::scenario_buildings);
	for (int32_t b = 0; b < the_scenario(c).building_count(); ++b) {
		if (!direct_at<has_improvement>(c, depth, city, b, true)) continue;
		const int32_t obsolete = buildings[u32(b)].obsolete_by();
		if (obsolete >= 0 && direct_at<players::has_tech>(c, depth, player(c, city.owner()), obsolete)) continue;
		if (buildings[u32(b)].flags() & biq::Building::doubles_city_growth) ++granaries;
	}
	if (granaries > 0) {
		const int32_t size = city.population().size();
		const biq::Rules rules = the_scenario(c).rules();
		const int32_t level = size > rules.city_level_max_size()[1] ? 2 : size > rules.city_level_max_size()[0] ? 1 : 0;
		const int32_t factor = direct_at<players::food_cost_factor>(c, depth, player(c, city.owner()), false);
		city.food() = static_cast<int32_t>(u32(factor) * u32(level + 1) * 2) / 2;
	} else {
		city.food() = 0;
	}
	const auto add_citizen = [&](uint32_t id_at) {
		const Citizen z = direct_at<citizens::add_to>(c, depth, city.citizens(), gaddr<int32_t>(id_at));
		if (!z) return false;
		const int32_t race = Field<int32_t>(c.mem, globals::players_race + u32(city.owner()) * player_size);
		direct_at<citizens::init>(c, depth, z, Field<int32_t>(c.mem, id_at).get(), city.id(), race);
		city.population().size() = saturated_plus_one(city.population().size());
		for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
		return true;
	};
	if (city.population().size() < largest_size && add_citizen(first_id)) {
		direct_at<add_or_remove_tile_yield>(c, depth, city, 0, true);
		for (int32_t n = 1; n < area_tiles; ++n) {
			direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
			const int32_t tx = direct_at<map::wrap_x>(c, depth, map, static_cast<int32_t>(x + u32(Field<int32_t>(c.mem, dx.addr))));
			const int32_t ty = direct_at<map::wrap_y>(c, depth, map, static_cast<int32_t>(y + u32(Field<int32_t>(c.mem, dy.addr))));
			if (!direct_at<map::in_bounds>(c, depth, map, tx, ty)) continue;
			if (direct_at<map::tile_at>(c, depth, tx, ty).city_area() != city.id()) continue;
			direct_at<add_or_remove_tile_yield>(c, depth, city, n, true);
		}
		direct_at<recompute_food_and_yields>(c, depth, city);
		virtual_at(c, depth, city.addr, City::assign_citizens_slot, {0});
	}
	if (direct_at<players::count_wonders_with_flag>(c, depth, player(c, city.owner()), grows_cities, City(c, 0)) > 0 &&
	    direct_at<requires_improvement_to_grow>(c, depth, city) == -1) {
		if (city.population().size() < largest_size && add_citizen(second_id)) {
			direct_at<map::neighbor_offset>(c, depth, 0, dx, own_dy);
			const int32_t tx = direct_at<map::wrap_x>(c, depth, map, static_cast<int32_t>(x + u32(Field<int32_t>(c.mem, dx.addr))));
			// The original keeps ty in its frame, 0x14 below the entry esp
			// (0x004b25d7), where only the loop's argument reads it
			// (0x004b25e6): nothing takes the slot's address, and the
			// function reads it no more before it returns.
			const int32_t ty = direct_at<map::wrap_y>(c, depth, map, static_cast<int32_t>(y + u32(Field<int32_t>(c.mem, own_dy.addr))));
			if (direct_at<map::in_bounds>(c, depth, map, tx, ty))
				for (int32_t k = 0; k < 3; ++k)
					city.tile_yields()[u32(k)] = static_cast<int32_t>(
						u32(city.tile_yields()[u32(k)]) +
						u32(direct_at<tile_yield_at>(c, depth, city, k, tx, ty)));
			for (int32_t n = 1; n < area_tiles; ++n)
				if (direct_at<tile_in_area>(c, depth, city, n)) direct_at<add_or_remove_tile_yield>(c, depth, city, n, true);
			direct_at<update_food_consumption>(c, depth, city);
			direct_at<recompute_production>(c, depth, city);
			direct_at<recompute_commerce>(c, depth, city);
			direct_at<recompute_happiness>(c, depth, city);
			virtual_at(c, depth, city.addr, City::assign_citizens_slot, {0});
		}
	}
	method_at(c, depth, civ3_main_screen_redraw_explored_tile, globals::main_screen, {x, y});
}

} // namespace civ3::cities

namespace civ3::ui {

// The screen's player's popup that `city` needs `building` to grow
// (POPULATION_LIMIT, with the leader's title, the city's and the
// building's names and what it builds), where it can build it and has it
// neither queued nor as its order: build it now, queue it first, or (the
// fourth choice) no more such reports, which the preferences keep. A
// network game's request instead.
void main_screen_needs_improvement(rc::Cpu& c, MainScreen self, City city, int32_t building) {
	constexpr uint32_t depth = 0x1c;
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
		const uint32_t r = globals::mp_deferred_popup;
		rc::wr32(c.mem, r, mp_request_population_limit);
		rc::wr32(c.mem, r + 4, u32(building));
		rc::wr32(c.mem, r + 8, u32(city.id()));
		rc::wr32(c.mem, r + 0xc, none);
		rc::wr32(c.mem, r + 0x10, none);
		return;
	}
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	if (!direct_at<cities::can_build_improvement>(c, depth, city, building, 1u)) return;
	const int32_t order = city.order().id(), order_type = city.order().type();
	if (direct_at<cities::queue_has>(c, depth, city, int32_t{City::improvement}, building)) return;
	if (order_type == City::improvement && order == building) return;
	// Its texts go below one push more.
	constexpr uint32_t texts = depth + 4;
	const auto text = [&](uint32_t i, uint32_t s) { call_at(c, texts, civ3_text_param_string, {i, s, none, none}); };
	const int32_t screen = self.screen_player();
	const int32_t government = Field<int32_t>(c.mem, globals::players_government + u32(screen) * player_size);
	const uint32_t gender = method_at(c, texts, civ3_player_leader_gender, player(c, u32(screen)).addr, {none, none});
	text(0, method_at(c, texts, civ3_government_leader_title, globals::leader_titles, {u32(government), gender}));
	text(1, city.name().addr);
	const Ptr<biq::Building> buildings(c.mem, globals::scenario_buildings);
	text(2, buildings[u32(building)].name().addr);
	if (order_type == City::improvement) text(3, buildings[u32(order)].name().addr);
	else if (order_type == City::unit) text(3, Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(order)].name().addr);
	virtual_at(c, texts, popup, Popup::text_slot, {globals::script_path, globals::str_population_limit, none, 0, 0, 0});
	switch (method_at(c, texts, civ3_popup_show, popup, {0, 0})) {
	case 0: direct_at<cities::set_production>(c, depth, city, int32_t{City::improvement}, building, 1u); break;
	case 1: direct_at<cities::queue_add>(c, depth, city, int32_t{City::improvement}, building, 0, true); break;
	case 3:
		the_game(c).preferences() |= no_growth_reports;
		direct_at<prefs::write_setup>(c, depth);
		break;
	default: break;
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_needs_improvement, civ3::ui::main_screen_needs_improvement);
CIV3_ADAPTER(city_grow, civ3::cities::grow);

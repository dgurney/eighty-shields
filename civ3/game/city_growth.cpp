// A city's growth each turn (civ3/include/civ3/game/city.h): the food it
// stores, its starvation, and the citizens it gains.

#include "civ3/guest/frame.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/net/mp_object.h"
#include "civ3/ui/animator.h"
#include "civ3/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/government.h"
#include "civ3/guest/override.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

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
// The multiplayer request of that popup (mp_deferred_popup's kind).
constexpr uint32_t mp_request_population_limit = 0x100;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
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
void grow(City city) {

	civ3::storage_t<int32_t> second_id_storage{};
	civ3::storage_t<int32_t> first_id_storage{};
	const auto first_id = civ3::local_view<int32_t>(first_id_storage), second_id = civ3::local_view<int32_t>(second_id_storage);
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(second_id_storage), own_dy = civ3::local_view<int32_t>(first_id_storage);
	const uint8_t own = city.owner();
	const Player owner = player(own);
	const auto x = u32(int32_t{city.x()}), y = u32(int32_t{city.y()});
	city.food() = static_cast<int32_t>(u32(city.food()) + u32(city.yields()[City::food_surplus]));
	const Map map = the_map();
	if (city.food() < 0) {
		city.food() = 0;
		if (int32_t{own} == screen_player() && !static_cast<uint8_t>(civ3::net::is_multiplayer())) {
			civ3::engine::text_param_string(0, city.name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
			civ3::ui::main_screen_map_message(civ3::the_main_screen(), static_cast<int32_t>(x), static_cast<int32_t>(y), ::source_literals::str_starve.ptr(), 1);
		}
		remove_population(city, 1, -1, true);
		if (city.population().size() == 0) {
			raze(city, int32_t{own}, false);
			if (civ3::ui::main_screen_tile_on_screen(civ3::the_main_screen(), static_cast<int32_t>(x), static_cast<int32_t>(y), 0, 0)) {
				const int32_t screen_id = civ3::player(screen_player()).id();
				if (map::tile(map, tile_index(map, city.x(), city.y())).explored() & 1u << (u32(screen_id) & 31))
					civ3::the_animator().map_redraw() = 1;
			}
			const Tile t = map::tile(map, tile_index(map, city.x(), city.y()));
			const auto landmass = static_cast<int16_t>(t.get_landmass());
			players::check_elimination(owner, int32_t{landmass}, 0, false);
			return;
		}
		civ3::ui::main_screen_redraw_explored_tile(civ3::the_main_screen(), static_cast<int32_t>(x), static_cast<int32_t>(y));
		return;
	}
	const auto box = [&] {
		const int32_t factor = players::food_cost_factor(owner, false);
		return static_cast<int32_t>(u32(factor) * u32(size_level(city) + 1) * 2);
	};
	if (city.food() < box()) return;
	if (const int32_t needed = requires_improvement_to_grow(city); needed != -1) {
		city.food() = box();
		if (int32_t{own} != screen_player()) return;
		if (the_game().turn() & 0x1f) return;
		if (the_game().preferences() & no_growth_reports) return;
		ui::main_screen_needs_improvement(civ3::the_main_screen(), city, needed);
		return;
	}
	int32_t granaries = 0;
	const Ptr<biq::Building> buildings = civ3::the_scenario().buildings();
	for (int32_t b = 0; b < the_scenario().building_count(); ++b) {
		if (!has_improvement(city, b, true)) continue;
		const int32_t obsolete = buildings[u32(b)].obsolete_by();
		if (obsolete >= 0 && players::has_tech(player(city.owner()), obsolete)) continue;
		if (buildings[u32(b)].flags() & biq::Building::doubles_city_growth) ++granaries;
	}
	if (granaries > 0) {
		const int32_t size = city.population().size();
		const biq::Rules rules = the_scenario().rules();
		const int32_t level = size > rules.city_level_max_size()[1] ? 2 : size > rules.city_level_max_size()[0] ? 1 : 0;
		const int32_t factor = players::food_cost_factor(player(city.owner()), false);
		city.food() = static_cast<int32_t>(u32(factor) * u32(level + 1) * 2) / 2;
	} else {
		city.food() = 0;
	}
	const auto add_citizen = [&](Local<int32_t> id_at) {
		const Citizen z = citizens::add_to(city.citizens(), id_at.ptr());
		if (!z) return false;
		const int32_t race = civ3::player(city.owner()).race();
		citizens::init(z, id_at.get(), city.id(), race);
		city.population().size() = saturated_plus_one(city.population().size());
		for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
		return true;
	};
	if (city.population().size() < largest_size && add_citizen(first_id)) {
		add_or_remove_tile_yield(city, 0, true);
		for (int32_t n = 1; n < area_tiles; ++n) {
			map::neighbor_offset(n, dx.ptr(), dy.ptr());
			const int32_t tx = map::wrap_x(map, static_cast<int32_t>(x + u32(dx)));
			const int32_t ty = map::wrap_y(map, static_cast<int32_t>(y + u32(dy)));
			if (!map::in_bounds(map, tx, ty)) continue;
			if (map::tile_at(tx, ty).city_area() != city.id()) continue;
			add_or_remove_tile_yield(city, n, true);
		}
		recompute_food_and_yields(city);
		city.assign_citizens(0);
	}
	if (players::count_wonders_with_flag(player(city.owner()), grows_cities, City(0)) > 0 &&
	    requires_improvement_to_grow(city) == -1) {
		if (city.population().size() < largest_size && add_citizen(second_id)) {
			map::neighbor_offset(0, dx.ptr(), own_dy.ptr());
			const int32_t tx = map::wrap_x(map, static_cast<int32_t>(x + u32(dx)));
			// The original keeps ty in its frame, 0x14 below the entry esp
			// (0x004b25d7), where only the loop's argument reads it
			// (0x004b25e6): nothing takes the slot's address, and the
			// function reads it no more before it returns.
			const int32_t ty = map::wrap_y(map, static_cast<int32_t>(y + u32(own_dy)));
			if (map::in_bounds(map, tx, ty))
				for (int32_t k = 0; k < 3; ++k)
					city.tile_yields()[u32(k)] = static_cast<int32_t>(
						u32(city.tile_yields()[u32(k)]) +
						u32(tile_yield_at(city, k, tx, ty)));
			for (int32_t n = 1; n < area_tiles; ++n)
				if (tile_in_area(city, n)) add_or_remove_tile_yield(city, n, true);
			update_food_consumption(city);
			recompute_production(city);
			recompute_commerce(city);
			recompute_happiness(city);
			city.assign_citizens(0);
		}
	}
	civ3::ui::main_screen_redraw_explored_tile(civ3::the_main_screen(), static_cast<int32_t>(x), static_cast<int32_t>(y));
}

} // namespace civ3::cities

namespace civ3::ui {

// The screen's player's popup that `city` needs `building` to grow
// (POPULATION_LIMIT, with the leader's title, the city's and the
// building's names and what it builds), where it can build it and has it
// neither queued nor as its order: build it now, queue it first, or (the
// fourth choice) no more such reports, which the preferences keep. A
// network game's request instead.
void main_screen_needs_improvement(MainScreen self, City city, int32_t building) {
	if (civ3::net::is_multiplayer()) {
		const civ3::MpObject mp = civ3::the_mp_object();
		mp.deferred_popup() = mp_request_population_limit;
		mp.deferred_args()[0] = building;
		mp.deferred_args()[1] = city.id();
		mp.deferred_args()[2] = -1;
		mp.deferred_args()[3] = -1;
		return;
	}
	const Popup popup(civ3::ui::get_popup_form());
	if (!cities::can_build_improvement(city, building, 1u)) return;
	const int32_t order = city.order().id(), order_type = city.order().type();
	if (cities::queue_has(city, int32_t{City::improvement}, building)) return;
	if (order_type == City::improvement && order == building) return;
	// Its texts go below one push more.
	const auto text = [&](uint32_t i, gaddr<char> s) { civ3::engine::text_param_string(i, s, static_cast<int32_t>(none), static_cast<int32_t>(none)); };
	const int32_t screen = self.screen_player();
	const int32_t government = civ3::player(screen).government();
	const int32_t gender = civ3::players::leader_gender(player(u32(screen)));
	text(0, civ3::biq::government::leader_title(civ3::biq::government::leader_title_receiver().ptr(), government, static_cast<int32_t>(gender)));
	text(1, city.name().ptr());
	const Ptr<biq::Building> buildings = civ3::the_scenario().buildings();
	text(2, buildings[u32(building)].name().ptr());
	if (order_type == City::improvement) text(3, buildings[u32(order)].name().ptr());
	else if (order_type == City::unit) text(3, civ3::the_scenario().unit_types()[u32(order)].name().ptr());
	popup.set_script_text(civ3::script_path().ptr().as<const char>(), ::civ3::source_literals::str_population_limit.ptr(), -1, 0, 0, 0);
	switch (static_cast<uint32_t>(civ3::ui::popup_show(popup, 0, 0))) {
	case 0: cities::set_production(city, int32_t{City::improvement}, building, 1u); break;
	case 1: cities::queue_add(city, int32_t{City::improvement}, building, 0, true); break;
	case 3:
		the_game().preferences() |= no_growth_reports;
		prefs::write_setup();
		break;
	default: break;
	}
}

} // namespace civ3::ui


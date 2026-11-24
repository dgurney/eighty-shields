// A city's production and growth (civ3/include/civ3/game/city.h): the turns
// its order takes, changing its order, completing a unit or a building,
// adding or removing an improvement, and growing.
//
// The original reads the owner's fields at addresses of their own (the
// players_ globals) where it indexes them by the owner, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. Locals whose addresses it passes (the
// order's type and id, neighbor_offset's offsets, the date, the text reader,
// the Surface and the popup it constructs on its stack) stay where its frame
// has them, and the calls are below them. Its exception frames, whose
// handlers only unwinding runs, are left out.

#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/citizen.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"
#include "civ3/ui/game_popup.h"

CIV3_HAND_WRITTEN(city_get_order);
CIV3_HAND_WRITTEN(city_order_cost);
CIV3_HAND_WRITTEN(player_improvement_cost);
CIV3_HAND_WRITTEN(player_unit_cost);
CIV3_HAND_WRITTEN(city_confirm_production_switch);
CIV3_HAND_WRITTEN(city_add_or_remove_tile_yield);
CIV3_HAND_WRITTEN(city_tile_in_area);
CIV3_HAND_WRITTEN(city_recompute_food_and_yields);
CIV3_HAND_WRITTEN(city_update_food_consumption);
CIV3_HAND_WRITTEN(player_remove_unit_strategies);
CIV3_HAND_WRITTEN(player_add_unit_strategies);
CIV3_HAND_WRITTEN(main_screen_wonder_started);
CIV3_HAND_WRITTEN(city_form_refresh);
CIV3_HAND_WRITTEN(main_screen_confirm_population_unit);
CIV3_HAND_WRITTEN(player_spawn_unit);
CIV3_HAND_WRITTEN(city_unit_experience);
CIV3_HAND_WRITTEN(main_screen_tile_on_screen);
CIV3_HAND_WRITTEN(unit_check_rebase_target);
CIV3_HAND_WRITTEN(unit_rebase);
CIV3_HAND_WRITTEN(unit_set_state);
CIV3_HAND_WRITTEN(city_next_in_queue);
CIV3_HAND_WRITTEN(advisor_close);
CIV3_HAND_WRITTEN(city_show_production_done);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_HAND_WRITTEN(game_wonder_built);
CIV3_HAND_WRITTEN(building_civilopedia_kind);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(text_param_link);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(player_can_build_improvement);
CIV3_HAND_WRITTEN(player_civ_adjective);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(main_gui_show_notice);
CIV3_HAND_WRITTEN(city_resisting_citizens);
CIV3_HAND_WRITTEN(citizen_list_add);
CIV3_HAND_WRITTEN(citizen_init);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(spaceship_screen_update);
CIV3_HAND_WRITTEN(player_set_capital);
CIV3_HAND_WRITTEN(date_construct_turn);
CIV3_HAND_WRITTEN(game_set_wonder_city);
CIV3_HAND_WRITTEN(game_set_wonder_built);
CIV3_HAND_WRITTEN(replay_add);
CIV3_HAND_WRITTEN(city_improvement_gold);
CIV3_HAND_WRITTEN(city_can_take_outside_shields);
CIV3_HAND_WRITTEN(city_improvement_shields);
CIV3_HAND_WRITTEN(wonder_movie_play);
CIV3_HAND_WRITTEN(popup_form_set_text);
CIV3_HAND_WRITTEN(player_wonder_golden_age);
CIV3_HAND_WRITTEN(player_can_research);
CIV3_HAND_WRITTEN(trade_net_recompute_city_connections);
CIV3_HAND_WRITTEN(player_recompute_auto_improvements);
CIV3_HAND_WRITTEN(culture_building_points);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::City;
using civ3::Citizen;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::Building;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t none = 0xFFFFFFFFu;
// The tiles of a city's area, neighbor_offset's first 21.
constexpr int32_t area_tiles = 21;
// What an order is (City::OrderType).
constexpr int32_t improvement = City::improvement, unit = City::unit;
// Bits of a city's status: its order's shields count toward capitalization
// [likely], and its shields wait for a hurried order [guess]; and of its
// governor's: it does not ask the player before an order is done [guess].
constexpr uint32_t status_capitalizing = 0x20, status_10 = 0x10, governor_10 = 0x10;
// A player's counts of the improvements and units its cities build and the
// AI's weights of them, which an order adds to and takes from (players_
// globals below): one each, and 0x80 or 0x40 of a weight.
constexpr uint16_t order_weight = 0x80, unorder_weight = 0x40, done_weight = 2;
// The largest city a city grows to.
constexpr int32_t largest_size = 0xFF;
// The game's preference that a completed order shows its advisor [guess].
constexpr uint32_t preference_advisor = 0x10000;
// The game's rules of a wonder's cost counting toward a score [guess].
constexpr uint32_t rules_wonder_score = 0x26000;
// The replay's event of a wonder built.
constexpr uint32_t replay_wonder = 5;
// The text kind of a unit type's link.
constexpr uint32_t unit_link_kind = 9;
// The mp object's pending message of a lost wonder [guess] (0x0074cfc4).
constexpr uint32_t mp_pending = 0x2064, mp_pending_lost_wonder = 0x10;
// The unit's state of going to a place (unit_set_state's).
constexpr uint32_t state_go_to = 0x10;
constexpr int32_t air = 2;
constexpr int32_t max_experience = 3;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t at_least_0(int32_t v) { return v < 0 ? 0 : v; }
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

int32_t building_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
Building building(const Cpu& c, int32_t b) {
	return civ3::Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)];
}
UnitType unit_type(const Cpu& c, int32_t t) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)];
}
civ3::biq::Citizen citizen_type(const Cpu& c, int32_t t) {
	return civ3::Ptr<civ3::biq::Citizen>(c.mem, civ3::globals::scenario_citizens)[u32(t)];
}
uint32_t building_name(const Cpu& c, int32_t b) { return building(c, b).name().addr; }

Player owner(const Cpu& c, const City& city) { return civ3::player(c, city.owner()); }
template <class T> Field<T> owner_field(const Cpu& c, const City& city, uint32_t first) {
	return {c.mem, first + city.owner() * player_size};
}
template <class T> civ3::Ptr<Field<T>> owner_array(const Cpu& c, const City& city, uint32_t first) {
	return {c.mem, first + city.owner() * player_size};
}
// Whether a person plays the owner.
bool human(const Cpu& c, const City& city) {
	return (civ3::the_game(c).human_players() & 1u << (u32(owner_field<int32_t>(c, city, civ3::globals::players_id)) & 31)) != 0;
}
bool on_screen_player(const Cpu& c, const City& city) {
	return int32_t{city.owner()} == Field<int32_t>(c.mem, civ3::globals::screen_player);
}
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }

// The order's type and id, through the city's getter into the locals at
// `type` and `id`.
void read_order(Cpu& c, uint32_t depth, const City& city, uint32_t type, uint32_t id) {
	civ3::direct_at<civ3::cities::get_order>(c, depth, city, civ3::gaddr<int32_t>(type), civ3::gaddr<int32_t>(id));
}
int32_t cost_now(Cpu& c, uint32_t depth, const City& city) {
	return civ3::direct_at<civ3::cities::order_cost>(c, depth, city);
}
// The shields an order of the type costs its owner; `other` for one of no
// type, which the original takes from an argument slot.
int32_t cost_of(Cpu& c, uint32_t depth, const City& city, int32_t type, int32_t id, int32_t other) {
	switch (type) {
	case City::nothing: return 0;
	case improvement:
		return static_cast<int32_t>(civ3::method_at(c, depth, civ3_player_improvement_cost, owner(c, city).addr, {u32(id), 0}));
	case unit:
		return static_cast<int32_t>(civ3::method_at(c, depth, civ3_player_unit_cost, owner(c, city).addr, {u32(id), 0}));
	default: return other;
	}
}
// The shields the city keeps once an order is done: none where the order
// now costs something, else what it costs (the original asks twice).
int32_t shields_left(Cpu& c, uint32_t depth, const City& city) {
	return cost_now(c, depth, city) > 0 ? 0 : cost_now(c, depth, city);
}
bool capitalization(const Cpu& c, int32_t b) { return (building(c, b).flags() & Building::capitalization) != 0; }

// The tile's index as the original inlines tile_at's.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
// Whether the screen's player has the bit of the tile's bits, for a redraw
// of the map.
bool screen_player_sees(const Cpu& c, uint32_t bits) {
	const int32_t screen = Field<int32_t>(c.mem, civ3::globals::screen_player);
	const int32_t id = Field<int32_t>(c.mem, civ3::globals::players_id + u32(screen) * player_size);
	return (bits & 1u << (u32(id) & 31)) != 0;
}
bool tile_on_screen(Cpu& c, uint32_t depth, const City& city) {
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_main_screen_tile_on_screen, civ3::globals::main_screen,
	                                            {u32(city.x()), u32(city.y()), 0, 0})) != 0;
}
void text_param(Cpu& c, uint32_t depth, uint32_t index, uint32_t text) {
	civ3::call_at(c, depth, civ3_text_param_string, {index, text, none, none});
}
void city_produce_message(Cpu& c, uint32_t depth, const City& city, uint32_t name) {
	text_param(c, depth, 0, city.name().addr);
	text_param(c, depth, 1, name);
	civ3::method_at(c, depth, civ3_main_screen_map_message, civ3::globals::main_screen,
	                {u32(city.x()), u32(city.y()), civ3::globals::str_cityproduce, 1});
}
// A building's or a unit type's text with its Civilopedia link.
void link_param(Cpu& c, uint32_t depth, uint32_t index, int32_t b) {
	const uint32_t name = building_name(c, b);
	const uint32_t kind = civ3::call_at(c, depth, civ3_building_civilopedia_kind, {u32(b)});
	const uint32_t link = civ3::method_at(c, depth, civ3_civilopedia_link, civ3::globals::civilopedia, {u32(b), kind});
	civ3::call_at(c, depth, civ3_text_param_link, {index, name, link});
}

// The food its citizens eat and the food over, then its production,
// commerce and happiness; the original counts the citizens who do not eat
// (resisting) through the citizens' query, or inlined.
void recompute_food(Cpu& c, uint32_t depth, const City& city, bool inline_count) {
	if ((city.status() & 1) == 1) {
		city.yields()[City::food_eaten] = city.tile_yields()[0];
	} else if (inline_count) {
		const int32_t size = city.population().size();
		int32_t resisting = 0;
		for (int32_t i = 0; i <= city.citizens().last(); ++i) {
			const Citizen z{c.mem, city.citizens().object(i)};
			if (z && z.status() != 0) ++resisting;
		}
		city.yields()[City::food_eaten] =
			times(minus(size, resisting), Field<int32_t>(c.mem, civ3::globals::scenario_food_per_citizen));
	} else {
		const int32_t size = city.population().size();
		const int32_t food = Field<int32_t>(c.mem, civ3::globals::scenario_food_per_citizen);
		const int32_t resisting =
			static_cast<int32_t>(civ3::method_at(c, depth, civ3_city_resisting_citizens, city.addr, {none}));
		city.yields()[City::food_eaten] = times(minus(size, resisting), food);
	}
	city.yields()[City::food_surplus] = minus(city.tile_yields()[0], city.yields()[City::food_eaten]);
	civ3::direct_at<civ3::cities::recompute_production>(c, depth, city);
	civ3::direct_at<civ3::cities::recompute_commerce>(c, depth, city);
	civ3::direct_at<civ3::cities::recompute_happiness>(c, depth, city);
}

// The yields of the tiles it works, as recompute_yields_and_happiness sums
// them but for map_in_bounds' test of the tiles around, and of its own where
// `own_by_call`: neighbor_offset's offsets (dx, dy) at the three places below
// the entry esp the original gives, for its own tile, each tile around and
// one of its area again.
void sum_tiles(Cpu& c, uint32_t depth, const City& city, uint32_t entry, const uint32_t (&at)[3][2],
               bool own_by_call) {
	for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
	const auto place = [&](int32_t n, uint32_t which, int32_t& x, int32_t& y) {
		const uint32_t dx = entry - at[which][0], dy = entry - at[which][1];
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, civ3::gaddr<int32_t>(dx), civ3::gaddr<int32_t>(dy));
		const Map map = civ3::the_map(c);
		x = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, dx)));
		y = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(city.y(), Field<int32_t>(c.mem, dy)));
	};
	const auto add = [&](int32_t x, int32_t y) {
		for (int32_t k = 0; k < 3; ++k)
			city.tile_yields()[u32(k)] += civ3::direct_at<civ3::cities::tile_yield_at>(c, depth, city, k, x, y);
	};
	const auto in_bounds = [&](int32_t x, int32_t y) {
		return civ3::direct_at<civ3::map::in_bounds>(c, depth, civ3::the_map(c), x, y);
	};
	int32_t x, y;
	place(0, 0, x, y);
	const Map map = civ3::the_map(c);
	if (own_by_call ? in_bounds(x, y) : x >= 0 && x < map.width() && y >= 0 && y < map.height()) add(x, y);
	for (int32_t n = 1; n < area_tiles; ++n) {
		place(n, 1, x, y);
		if (!in_bounds(x, y) || tile_there(c, depth, x, y).city_area() != city.id()) continue;
		place(n, 2, x, y);
		if (in_bounds(x, y)) add(x, y);
	}
}

} // namespace

namespace civ3::cities {

// The order's type and id are locals 4 and 8 below the entry esp. Kind 1's
// production counts the construction of the city's specialists (CTZN
// `construction`) where the city's own order is an improvement; an order of
// no known kind costs its id. With `use_stored` the shields it has toward
// its order (and an improvement's extra ones) count. Rounded up, at least 1;
// 9999 for a city that makes no shields.
int32_t turns_to_build(rc::Cpu& c, City city, int32_t type, int32_t id, bool use_stored) {
	constexpr uint32_t depth = 8;
	const uint32_t entry = c.esp;
	int32_t production = city.yields()[City::shields_net];
	if (production <= 0) return 9999;
	int32_t cost = id;
	if (type == City::nothing) {
		cost = 0;
	} else if (type == improvement) {
		cost = cost_of(c, depth, city, type, id, id);
		read_order(c, depth, city, entry - 4, entry - 8);
		int32_t construction = 0;
		if (Field<int32_t>(c.mem, entry - 4) == improvement) {
			for (int32_t i = 0; i <= city.citizens().last(); ++i) {
				const Citizen z{c.mem, city.citizens().object(i)};
				if (z && z.status() == 0) construction = plus(construction, citizen_type(c, z.worker_type()).construction());
			}
		}
		production = at_least_0(plus(production, construction));
	} else if (type == unit) {
		cost = cost_of(c, depth, city, type, id, id);
	}
	if (use_stored) {
		const int32_t shields = city.shields();
		const int32_t extra = city.order().type() == improvement ? city.extra_shields().get() : 0;
		cost = minus(cost, at_least_0(plus(extra, shields)));
	}
	const int32_t turns = quotient(c, cost, production, "city_get_turns_to_build");
	const int32_t rounded = plus(turns, cost > times(turns, production) ? 1 : 0);
	return rounded < 1 ? 1 : rounded;
}

// The order's type and id are read back into a local 0x10 below the entry
// esp (0xc the second time) and the id's argument slot. `ask`'s byte asks the
// screen's player to confirm; its dword is the cost of an order of no known
// kind. Changing the order keeps the shields up to the new order's cost,
// flags a capitalization, recomputes a mobilized owner's tiles, and moves
// the owner's counts and weights of what its cities build.
void set_production(rc::Cpu& c, City city, int32_t type, int32_t id, uint32_t ask) {
	constexpr uint32_t depth = 0x10;
	const uint32_t entry = c.esp;
	const bool asked = static_cast<uint8_t>(ask) != 0;
	if (type != city.order().type() || id != city.order().id()) {
		if (on_screen_player(c, city) && asked && !multiplayer(c, depth) &&
		    !static_cast<uint8_t>(method_at(c, depth, civ3_city_confirm_production_switch, city.addr, {u32(type), u32(id)})))
			return;
		const int32_t old_type = city.order().type(), old_id = city.order().id();
		city.order().type() = type;
		city.order().id() = id;
		bool counts = true;
		if (type == improvement && capitalization(c, id)) {
			city.status() |= status_capitalizing;
		} else {
			city.status() &= ~status_capitalizing;
			counts = type != City::nothing;
		}
		if (counts) {
			const int32_t shields = city.shields();
			read_order(c, depth, city, entry - 0x10, entry + 8);
			const int32_t cost = cost_of(c, depth, city, Field<int32_t>(c.mem, entry - 0x10),
			                             Field<int32_t>(c.mem, entry + 8), static_cast<int32_t>(ask));
			if (shields > cost) {
				read_order(c, depth, city, entry - 0xc, entry + 8);
				const int32_t cap = cost_of(c, depth, city, Field<int32_t>(c.mem, entry - 0xc),
				                            Field<int32_t>(c.mem, entry + 8), static_cast<int32_t>(ask));
				city.shields() = cap < cost_now(c, depth, city) ? cap : cost_now(c, depth, city);
			}
		}
		if (owner_field<int32_t>(c, city, globals::players_mobilized) == 1) {
			for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
			method_at(c, depth, civ3_city_add_or_remove_tile_yield, city.addr, {0, 1});
			for (int32_t n = 1; n < area_tiles; ++n)
				if (static_cast<uint8_t>(method_at(c, depth, civ3_city_tile_in_area, city.addr, {u32(n)})))
					method_at(c, depth, civ3_city_add_or_remove_tile_yield, city.addr, {u32(n), 1});
			method_at(c, depth, civ3_city_recompute_food_and_yields, city.addr);
			virtual_at(c, depth, city.addr, City::assign_citizens_slot, {0});
		}
		if ((type == improvement && capitalization(c, id)) || (old_type == improvement && capitalization(c, old_id))) {
			method_at(c, depth, civ3_city_update_food_consumption, city.addr);
			direct_at<recompute_production>(c, depth, city);
			direct_at<recompute_commerce>(c, depth, city);
			direct_at<recompute_happiness>(c, depth, city);
		}
		const bool weighs = asked && human(c, city);
		if (old_type == improvement) {
			owner_array<int16_t>(c, city, globals::players_improvements_ordered)[u32(old_id)] -= 1;
			if (weighs) owner_array<int16_t>(c, city, globals::players_improvement_weights)[u32(old_id)] -= unorder_weight;
		} else if (old_type == unit) {
			owner_array<int16_t>(c, city, globals::players_units_ordered)[u32(old_id)] -= 1;
			method_at(c, depth, civ3_player_remove_unit_strategies, owner(c, city).addr, {u32(old_id), 1});
			if (weighs) owner_array<int16_t>(c, city, globals::players_unit_weights)[u32(old_id)] -= unorder_weight;
		}
		if (type == improvement) {
			owner_array<int16_t>(c, city, globals::players_improvements_ordered)[u32(id)] += 1;
			if (weighs) owner_array<int16_t>(c, city, globals::players_improvement_weights)[u32(id)] += order_weight;
			city.rally_x() = -1;
			city.rally_y() = -1;
			if (building(c, id).characteristics() & Building::wonder)
				method_at(c, depth, civ3_main_screen_wonder_started, globals::main_screen, {city.owner(), u32(id)});
		} else if (type == unit) {
			owner_array<int16_t>(c, city, globals::players_units_ordered)[u32(id)] += 1;
			method_at(c, depth, civ3_player_add_unit_strategies, owner(c, city).addr, {u32(id), 1});
			if (weighs) owner_array<int16_t>(c, city, globals::players_unit_weights)[u32(id)] += order_weight;
		}
	}
	if (on_screen_player(c, city) && Field<uint8_t>(c.mem, globals::city_form_open))
		method_at(c, depth, civ3_city_form_refresh, globals::city_form);
}

// The order's type and id are locals 4 and 8 below the entry esp. A unit
// that costs population waits for a city larger than its cost, but where the
// city's food runs short, the screen's player agrees (or asks to see the
// city), or an AI's other player makes it; its citizens are taken from the
// owner's race first, then from the others', the city razed where none are
// left. A unit goes to the city's rally point, an air unit rebasing there.
void spawn_unit_if_done(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 8;
	const uint32_t entry = c.esp;
	read_order(c, depth, city, entry - 4, entry - 8);
	const int32_t id = Field<int32_t>(c.mem, entry - 8);
	const int32_t shields = city.shields();
	const int32_t extra = direct_at<order_extra_shields>(c, depth, city);
	const int32_t cost = cost_of(c, depth, city, unit, id, id);
	if (at_least_0(plus(extra, shields)) < cost) return;
	if (city.population().size() <= unit_type(c, id).population_cost()) {
		if (city.yields()[City::food_surplus] >= 1) return;
		if (multiplayer(c, depth) && human(c, city)) return;
		if (on_screen_player(c, city)) {
			const int32_t r = static_cast<int32_t>(method_at(c, depth, civ3_main_screen_confirm_population_unit,
			                                                 globals::main_screen, {u32(id), city.addr}));
			if (r < 2) {
				if (r == 1) Field<uint8_t>(c.mem, globals::zoom_to_city) = 1;
				return;
			}
		} else if (!human(c, city)) {
			virtual_at(c, depth, city.addr, City::ai_set_production_slot, {0});
			return;
		}
	}
	city.status() &= ~status_10;
	city.extra_shields() = 0;
	city.shields() = shields_left(c, depth, city);
	if (human(c, city)) owner_array<int16_t>(c, city, globals::players_unit_weights)[u32(id)] += done_weight;
	const Unit u{c.mem, method_at(c, depth, civ3_player_spawn_unit, owner(c, city).addr,
	                              {u32(id), u32(city.x()), u32(city.y()), none, none, 0, 0, none})};
	if (u) {
		int32_t experience = static_cast<int32_t>(method_at(c, depth, civ3_city_unit_experience, city.addr, {unit_type(c, id).addr}));
		experience = experience < 0 ? 0 : experience > max_experience ? max_experience : experience;
		u.experience() = experience;
		if (unit_type(c, id).population_cost() > 0) {
			if (city.food() < 0) city.food() = 0;
			const int32_t pop_cost = unit_type(c, id).population_cost(), size = city.population().size();
			const int32_t n = pop_cost < size ? pop_cost : size;
			const auto remove = [&](int32_t count, uint32_t race) {
				return direct_at<remove_population>(c, depth, city, count, static_cast<int32_t>(race), false);
			};
			int32_t removed = remove(n, u32(owner_field<int32_t>(c, city, globals::players_race)));
			if (removed < n) {
				for (uint32_t p = 1; p < Player::count; ++p) {
					if (static_cast<int32_t>(p) > the_game(c).last_player() || p == city.owner()) continue;
					const uint32_t race = globals::players_race + p * player_size;
					const int32_t r = remove(minus(n, removed), u32(Field<int32_t>(c.mem, race)));
					if (r <= 0) continue;
					removed = plus(removed, r);
					u.race() = Field<int32_t>(c.mem, race);
					if (city.population().size() == 0)
						Field<int32_t>(c.mem, (globals::players_relations + 4 * 16) + p * player_size + city.owner() * 0x4c) += 1;
					if (removed == n) break;
				}
			}
			if (city.population().size() == 0) {
				const uint8_t was = city.owner();
				direct_at<raze>(c, depth, city, int32_t{was}, false);
				if (on_screen_player(c, city) && tile_on_screen(c, depth, city)) {
					const int32_t x = city.x(), y = city.y();
					uint32_t seen = tile_there(c, depth, x, y).visible()[0];
					seen |= direct_at<map::tile_at>(c, depth, x, y).visible()[1];
					seen |= direct_at<map::tile_at>(c, depth, x, y).visible()[2];
					seen |= direct_at<map::tile_at>(c, depth, x, y).visible_by_recon();
					if (screen_player_sees(c, seen)) Field<uint8_t>(c.mem, globals::map_redraw) = 1;
				}
				const auto landmass = static_cast<int16_t>(tile_there(c, depth, city.x(), city.y()).call_virtual(c, Tile::get_landmass_slot));
				direct_at<players::check_elimination>(c, depth, player(c, was), int32_t{landmass}, 0, false);
				return;
			}
		}
		const auto rx = static_cast<int16_t>(city.rally_x().get()), ry = static_cast<int16_t>(city.rally_y().get());
		if (rx != -1 && ry != -1) {
			bool send = false;
			if (unit_type(c, u.type()).unit_class() == air) {
				if (static_cast<uint8_t>(method_at(c, depth, civ3_unit_check_rebase_target, u.addr, {u32(int32_t{rx}), u32(int32_t{ry})}))) {
					// The original traces "CityProd" here, through a function
					// that returns at once (debug_trace).
					method_at(c, depth, civ3_unit_rebase, u.addr,
					          {u32(int32_t{static_cast<int16_t>(city.rally_x().get())}), u32(int32_t{static_cast<int16_t>(city.rally_y().get())})});
					send = multiplayer(c, depth);
				}
			} else {
				method_at(c, depth, civ3_unit_set_state, u.addr, {state_go_to});
				u.goto_x() = rx;
				u.goto_y() = ry;
				send = multiplayer(c, depth);
			}
			if (send) {
				virtual_at(c, depth, u.addr, Unit::take_turn_slot, {});
				direct_at<net::send_unit>(c, depth, the_mp_object(c), u, 0);
			}
		}
	}
	if (!static_cast<uint8_t>(method_at(c, depth, civ3_city_next_in_queue, city.addr)))
		virtual_at(c, depth, city.addr, City::ai_set_production_slot, {1});
	if (!on_screen_player(c, city)) return;
	call_at(c, depth, civ3_advisor_close);
	if ((city.governor() & governor_10) == governor_10 || !(the_game(c).preferences() & preference_advisor) || multiplayer(c, depth))
		city_produce_message(c, depth, city, unit_type(c, id).name().addr);
	else
		method_at(c, depth, civ3_city_show_production_done, city.addr, {unit, u32(id)});
	if (on_screen_player(c, city) && tile_on_screen(c, depth, city)) {
		const int32_t x = city.x(), y = city.y();
		const uint32_t a = tile_there(c, depth, x, y).visible()[0], b = tile_there(c, depth, x, y).visible()[1];
		const uint32_t d = tile_there(c, depth, x, y).visible()[2], e = tile_there(c, depth, x, y).visible_by_recon();
		if (screen_player_sees(c, a | b | d | e)) Field<uint8_t>(c.mem, globals::map_redraw) = 1;
	}
}

// Its production's turn. Making capitalization, it keeps no shields (or
// the negative cost of its order) and, its queue empty, the AI chooses its
// next order where its owner is not a person or its governor lets it. Else
// it adds its net shields toward its order, up to the order's cost; an
// improvement also gets its citizens' construction, and what is done is
// made. A city of no order has its extra shields dropped and the AI choose.
// A wonder another city built first makes a person's city choose again (and
// its player told: the changes' popup, or a network game's pending message),
// an AI's choose again unless it already has; an improvement it has or
// cannot build waits for the queue or a choice.
//
// The order is read into the original's frame: its type and id are locals
// below the entry esp (0x26cc and 0x26d0, then 0x26d4 and 0x26d8 or 0x26c4
// and 0x26c8), and the popup the original constructs on its stack is at
// 0x26c0.
void do_production(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x14;
	const uint32_t entry = c.esp;
	const uint32_t type_at = entry - 8, id_at = entry - 0xc;
	if (city.status() & status_capitalizing) {
		city.shields() = shields_left(c, depth, city);
		if (static_cast<uint8_t>(method_at(c, depth, civ3_city_next_in_queue, city.addr))) return;
		if (human(c, city) && (city.governor() & governor_10) != governor_10) return;
		virtual_at(c, depth, city.addr, City::ai_set_production_slot, {1});
		return;
	}
	if (const int32_t net = city.yields()[City::shields_net]; net > 0) {
		const int32_t total = plus(city.shields(), net);
		read_order(c, depth, city, type_at, id_at);
		// The original's switch takes none (0, cost 0: 0x004b9a6a), an
		// improvement and a unit, and for any other kind reads a local nothing
		// set (0x004b9a6e). The game's own code makes no other kind: the
		// order's type is set only by the founding (0) and city_set_production,
		// whose 19 callers pass 0, 1 or 2, another city's order (0x00436f78),
		// the AI's choice (0x004371b3), the queue's next (0x004b0145, which
		// queue_add and queue_set fill with 1 or 2), the city screen's and the
		// main screen's rows (1 or 2: 0x0041bffa, 0x004e7a92) or a network
		// game's order of another copy's (0x00476dfd). But a save's city record
		// gives it unchecked (city_read's first block), and such an order costs
		// nothing here (docs/re/departures.md, "A city's order of no kind").
		const int32_t type = Field<int32_t>(c.mem, type_at), id = Field<int32_t>(c.mem, id_at);
		const int32_t cost = type == improvement || type == unit ? cost_of(c, depth, city, type, id, 0) : 0;
		city.shields() = total < cost ? total : cost_now(c, depth, city);
	}
	switch (city.order().type()) {
	case City::nothing:
		city.extra_shields() = 0;
		virtual_at(c, depth, city.addr, City::ai_set_production_slot, {0});
		return;
	case improvement: {
		int32_t construction = 0;
		for (int32_t i = 0; i <= city.citizens().last(); ++i) {
			const Citizen z{c.mem, city.citizens().object(i)};
			if (z && z.status() == 0) construction = plus(construction, citizen_type(c, z.worker_type()).construction());
		}
		city.extra_shields() = plus(city.extra_shields(), construction);
		direct_at<add_building_if_done>(c, depth, city);
		return;
	}
	case unit: direct_at<spawn_unit_if_done>(c, depth, city); return;
	default: return;
	}
}

void add_building_if_done(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x26dc;
	const uint32_t entry = c.esp;
	read_order(c, depth, city, entry - 0x26cc, entry - 0x26d0);
	const int32_t b = Field<int32_t>(c.mem, entry - 0x26d0);
	if ((building(c, b).characteristics() & Building::wonder) &&
	    static_cast<uint8_t>(method_at(c, depth, civ3_game_wonder_built, globals::game, {u32(b)}))) {
		if (!human(c, city)) {
			virtual_at(c, depth, city.addr, City::take_wonder_slot, {});
			read_order(c, depth, city, entry - 0x26cc, entry - 0x26d0);
			if (Field<int32_t>(c.mem, entry - 0x26cc) != improvement || Field<int32_t>(c.mem, entry - 0x26d0) != b)
				direct_at<do_production>(c, depth, city);
			return;
		}
		virtual_at(c, depth, city.addr, City::build_costliest_slot, {});
		if (!on_screen_player(c, city)) return;
		if (multiplayer(c, depth)) {
			read_order(c, depth, city, entry - 0x26d4, entry - 0x26d8);
			const uint32_t pending = globals::mp_object + mp_pending;
			Field<uint32_t>(c.mem, pending) = mp_pending_lost_wonder;
			Field<int32_t>(c.mem, pending + 4) = Field<int32_t>(c.mem, entry - 0x26d8);
			Field<int32_t>(c.mem, pending + 8) = Field<int32_t>(c.mem, entry - 0x26d4);
			Field<int32_t>(c.mem, pending + 0xc) = b;
			Field<int32_t>(c.mem, pending + 0x10) = city.id();
			return;
		}
		text_param(c, depth, 0, city.name().addr);
		link_param(c, depth, 0, b);
		read_order(c, depth, city, entry - 0x26d4, entry - 0x26d8);
		const int32_t type = Field<int32_t>(c.mem, entry - 0x26d4), id = Field<int32_t>(c.mem, entry - 0x26d8);
		if (type == improvement) {
			link_param(c, depth, 1, id);
		} else if (type == unit) {
			const uint32_t name = unit_type(c, id).name().addr;
			const uint32_t link = method_at(c, depth, civ3_civilopedia_link, globals::civilopedia, {u32(id), unit_link_kind});
			call_at(c, depth, civ3_text_param_link, {1, name, link});
		}
		const uint32_t popup = entry - 0x26c0;
		civ3::ui::construct_game_popup(c, depth, civ3::GamePopup(c, popup));
		c.ecx = popup;
		call_indirect_at(c, depth, Field<uint32_t>(c.mem, globals::popup_vtable + civ3::Popup::text_slot),
		                 {globals::script_path, globals::str_wonderchange, none, 0, 0, 0});
		if (method_at(c, depth, civ3_popup_show, popup, {0, 0}) == 0) Field<uint8_t>(c.mem, globals::zoom_to_city) = 1;
		civ3::ui::destroy_game_popup(c, depth, civ3::GamePopup(c, popup));
		return;
	}
	const auto can_build = [&] {
		return static_cast<uint8_t>(method_at(c, depth, civ3_player_can_build_improvement, owner(c, city).addr, {u32(b), 0})) != 0;
	};
	if (!((!direct_at<has_improvement>(c, depth, city, b, true) && can_build()) ||
	      (human(c, city) && (city.governor() & governor_10) != governor_10 && can_build()) ||
	      static_cast<uint8_t>(method_at(c, depth, civ3_city_next_in_queue, city.addr)))) {
		virtual_at(c, depth, city.addr, City::ai_set_production_slot, {0});
		return;
	}
	const int32_t shields = city.shields();
	read_order(c, depth, city, entry - 0x26c4, entry - 0x26c8);
	const int32_t extra = Field<int32_t>(c.mem, entry - 0x26c4) == improvement ? city.extra_shields().get() : 0;
	const int32_t cost = cost_of(c, depth, city, improvement, b, b);
	if (at_least_0(plus(shields, extra)) < cost) return;
	city.status() &= ~status_10;
	city.shields() = shields_left(c, depth, city);
	city.extra_shields() = 0;
	if (human(c, city)) owner_array<int16_t>(c, city, globals::players_improvement_weights)[u32(b)] += done_weight;
	direct_at<add_or_remove_improvement>(c, depth, city, b, 1u, 0u);
	if (!static_cast<uint8_t>(method_at(c, depth, civ3_city_next_in_queue, city.addr)))
		virtual_at(c, depth, city.addr, City::ai_set_production_slot, {1});
	const uint8_t own = city.owner();
	if (int32_t{own} == Field<int32_t>(c.mem, globals::screen_player)) {
		call_at(c, depth, civ3_advisor_close);
		if ((city.governor() & governor_10) == governor_10 || multiplayer(c, depth))
			city_produce_message(c, depth, city, building_name(c, b));
		else
			method_at(c, depth, civ3_city_show_production_done, city.addr, {improvement, u32(b)});
		if (tile_on_screen(c, depth, city) && screen_player_sees(c, tile_there(c, depth, city.x(), city.y()).explored()))
			Field<uint8_t>(c.mem, globals::map_redraw) = 1;
	} else if (building(c, b).characteristics() & Building::wonder) {
		const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
		text_param(c, depth, 0, city.name().addr);
		const uint32_t adjective = method_at(c, depth, civ3_player_civ_adjective, player(c, own).addr, {none, none});
		text_param(c, depth, 1, adjective);
		link_param(c, depth, 0, b);
		const uint32_t network = multiplayer(c, depth) ? civ3::Popup::not_now : 0u;
		virtual_at(c, depth, popup, civ3::Popup::text_slot, {globals::script_path, globals::str_wonderproduce, none, 0, network, 0});
		method_at(c, depth, civ3_popup_show, popup, {0, 0});
	} else if (building(c, b).spaceship_part() != -1 &&
	           Field<uint8_t>(c.mem, globals::players_spy +
	                                     u32(Field<int32_t>(c.mem, globals::screen_player)) * player_size + own)) {
		const uint32_t noun = method_at(c, depth, civ3_player_civ_noun, player(c, own).addr, {none, none});
		text_param(c, depth, 0, noun);
		text_param(c, depth, 1, building_name(c, b));
		method_at(c, depth, civ3_main_gui_show_notice, globals::main_gui, {globals::str_their_spaceship_part, 0});
	}
}

// The text reader and the Surface the original constructs on its stack (at
// 0x4e0 and 0x2c4 below the entry esp) and destructs, which nothing uses,
// stay; so do the date of the turn at 0x550, and neighbor_offset's offsets.
// Adding a spaceship part counts it; the palace moves; a building that
// replaces others sells them, their shields kept where the city can; a
// wonder is recorded, its movie shown, its cost counted toward the score,
// and two free techs given where it gives them. Then, with removing, the
// trade network, the owner's improvements without building them and its
// economy, the city's tiles where the building changes their yields, its
// food, production, commerce and happiness, and its culture income.
void add_or_remove_improvement(rc::Cpu& c, City city, int32_t b, uint32_t add, uint32_t quiet) {
	constexpr uint32_t depth = 0x570;
	const uint32_t entry = c.esp;
	const uint32_t reader = entry - 0x4e0, surface = entry - 0x2c4, date = entry - 0x550;
	method_at(c, depth, civ3_text_reader_construct, reader);
	method_at(c, depth, civ3_surface_construct, surface);
	call_at(c, depth, civ3_get_popup_form);
	const auto player_method = [&](rc::HostFn fn, std::initializer_list<uint32_t> args) {
		return method_at(c, depth, fn, owner(c, city).addr, args);
	};
	const auto end = [&] {
		method_at(c, depth, civ3_surface_destruct, surface);
		Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
		method_at(c, depth, civ3_text_reader_base_destruct, reader);
	};
	if (add) {
		const int32_t part = building(c, b).spaceship_part();
		if (part != -1) {
			owner_array<int16_t>(c, city, globals::players_spaceship_parts)[u32(part)] += 1;
			if (!static_cast<uint8_t>(quiet) && on_screen_player(c, city) && !multiplayer(c, depth))
				method_at(c, depth, civ3_spaceship_screen_update, globals::spaceship_screen, {0});
			end();
			return;
		}
		if (building(c, b).flags() & Building::center_of_empire) {
			const City capital = find_city(the_city_list(c), owner_field<int32_t>(c, city, globals::players_capital));
			if (capital && direct_at<has_improvement>(c, depth, capital, b, false))
				direct_at<add_or_remove_improvement>(c, depth, capital, b, 0u, 0u);
			player_method(civ3_player_set_capital, {city.addr});
		}
		direct_at<bitmap::set>(c, depth, city.improvements(), b, true);
		direct_at<bitmap::set>(c, depth, city.improvements_too(), b, true);
		method_at(c, depth, civ3_date_construct_turn, date, {u32(the_game(c).turn())});
		const int32_t year = Date(c.mem, date).year() ? Date(c.mem, date).year().get() : 1;
		city.buildings().entries()[u32(b)].year() = year;
		city.buildings().entries()[u32(b)].civ() = city.owner();
		city.buildings().entries()[u32(b)].culture() = 0;
		method_at(c, depth, civ3_dataio_destruct, date);
		owner_array<int16_t>(c, city, globals::players_building_counts)[u32(b)] += 1;
		const int32_t upkeep = city.upkeep();
		city.upkeep() = plus(direct_at<improvement_maintenance>(c, depth, city, b), upkeep);
		city.pollution() = plus(building(c, b).pollution(), city.pollution());
		if (building(c, b).characteristics() & Building::wonder) {
			method_at(c, depth, civ3_game_set_wonder_city, globals::game, {u32(b), u32(city.id())});
			method_at(c, depth, civ3_game_set_wonder_built, globals::game, {u32(b), 1});
			method_at(c, depth, civ3_replay_add, globals::replay,
			          {replay_wonder, city.owner(), u32(city.x()), u32(city.y()), building_name(c, b), 0});
			if (building(c, b).wonder_flags() & Building::pays_trade_maintenance)
				direct_at<players::recompute_maintenance>(c, depth, owner(c, city));
		}
		if (building(c, b).characteristics() & Building::small_wonder)
			owner_array<int32_t>(c, city, globals::players_small_wonder_cities)[u32(b)] = city.id();
		if (building(c, b).flags() & Building::replaces_other_buildings) {
			for (int32_t other = 0; other < building_count(c); ++other) {
				const auto replaced = [&] {
					const Building o = building(c, other);
					return (o.flags() & Building::replaces_other_buildings) && other != b &&
					       direct_at<has_improvement>(c, depth, city, other, false) &&
					       !(building(c, other).characteristics() & (Building::wonder | Building::small_wonder)) &&
					       !(building(c, other).flags() & (Building::center_of_empire | Building::allows_city_level_2 |
					                                       Building::allows_city_level_3));
				};
				if (!replaced()) continue;
				const Player p = owner(c, city);
				const int32_t gold = static_cast<int32_t>(method_at(c, depth, civ3_city_improvement_gold, city.addr, {u32(other)}));
				direct_at<players::set_treasury>(c, depth, owner(c, city), plus(plus(gold, p.gold_rest()), p.gold_key()));
				if (static_cast<uint8_t>(method_at(c, depth, civ3_city_can_take_outside_shields, city.addr, {0}))) {
					const int32_t s = static_cast<int32_t>(method_at(c, depth, civ3_city_improvement_shields, city.addr, {u32(other)}));
					if (s > 0) {
						const int32_t v = plus(city.shields(), s);
						city.shields() = v < cost_now(c, depth, city) ? v : cost_now(c, depth, city);
					}
				}
				direct_at<add_or_remove_improvement>(c, depth, city, other, 0u, 0u);
			}
		}
		const uint32_t kinds = building(c, b).characteristics();
		if ((kinds & (Building::wonder | Building::small_wonder)) && !static_cast<uint8_t>(quiet) && on_screen_player(c, city)) {
			if (multiplayer(c, depth)) {
				const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
				text_param(c, depth, 0, building_name(c, b));
				text_param(c, depth, 1, city.name().addr);
				method_at(c, depth, civ3_popup_form_set_text, popup,
				          {globals::script_path, globals::str_mp_wonder_completion, none, 0, civ3::Popup::not_now, 0});
				method_at(c, depth, civ3_popup_show, popup, {0, 0});
			} else {
				method_at(c, depth, civ3_wonder_movie_play, globals::wonder_movie, {u32(b), city.addr});
			}
		}
		if (building(c, b).characteristics() & Building::wonder) {
			if (the_game(c).flags() & rules_wonder_score) {
				const int32_t multiplier = the_game(c).unknown_340()[5];
				Field<int32_t> score = owner_field<int32_t>(c, city, globals::players_victory_points);
				score = plus(times(building(c, b).cost(), multiplier), score);
				Field<int32_t> score_too = owner_field<int32_t>(c, city, globals::players_unknown_15b8);
				score_too = plus(times(building(c, b).cost(), multiplier), score_too);
			}
			player_method(civ3_player_wonder_golden_age, {});
		}
		if (building(c, b).wonder_flags() & Building::two_free_advances) {
			int32_t last = -1;
			for (int32_t k = 2; k > 0; --k) {
				const int32_t start = owner_field<int32_t>(c, city, globals::players_research);
				int32_t techs = Field<int32_t>(c.mem, globals::scenario_tech_count);
				if (start < 0 || start >= techs || techs <= 0) continue;
				for (int32_t j = 0; j < techs; ++j, techs = Field<int32_t>(c.mem, globals::scenario_tech_count)) {
					const int32_t t = plus(j, start) % techs;
					if (!player_method(civ3_player_can_research, {u32(t)}) || (last != -1 && last == t)) continue;
					last = t;
					// The owner's bytes at 0xac, 0xad and 0xcd and its dword at 0xf0.
					const uint32_t fields = owner(c, city).addr + offsetof(PlayerLayout, unknown_ac);
					Field<uint8_t>(c.mem, fields) = 0;
					Field<uint8_t>(c.mem, fields + 1) = 0;
					Field<uint8_t>(c.mem, fields + 0x21) = 0;
					Field<int32_t>(c.mem, fields + 0x44) = -1;
					if (multiplayer(c, depth))
						direct_at<net::unlock_technology>(c, depth, the_mp_object(c), city.owner(), t, 0, quiet, 1);
					else
						direct_at<players::unlock_technology>(c, depth, owner(c, city), t, 0, quiet, 1);
					break;
				}
			}
		}
	} else {
		direct_at<bitmap::set>(c, depth, city.improvements(), b, false);
		Field<int16_t> count = owner_array<int16_t>(c, city, globals::players_building_counts)[u32(b)];
		if (count > 0) count -= 1;
		const int32_t upkeep = city.upkeep();
		city.upkeep() = minus(upkeep, direct_at<improvement_maintenance>(c, depth, city, b));
		city.pollution() = minus(city.pollution(), building(c, b).pollution());
		if (building(c, b).characteristics() & Building::wonder)
			method_at(c, depth, civ3_game_set_wonder_city, globals::game, {u32(b), none});
		if (building(c, b).characteristics() & Building::small_wonder)
			owner_array<int32_t>(c, city, globals::players_small_wonder_cities)[u32(b)] = -1;
		if (building(c, b).wonder_flags() & Building::pays_trade_maintenance)
			direct_at<players::recompute_maintenance>(c, depth, owner(c, city));
	}

	const Building bldg = building(c, b);
	if ((bldg.flags() & (Building::allows_water_trade | Building::allows_air_trade)) ||
	    (bldg.wonder_flags() & Building::safe_sea_travel))
		method_at(c, depth, civ3_trade_net_recompute_city_connections, globals::trade_net, {0});
	if (building(c, b).gain_in_every_city() != -1 || building(c, b).gain_on_continent() != -1) {
		player_method(civ3_player_recompute_auto_improvements, {});
		direct_at<players::recompute_maintenance>(c, depth, owner(c, city));
		direct_at<players::recompute_gains>(c, depth, owner(c, city));
	}
	if ((building(c, b).flags() & Building::center_of_empire) ||
	    (building(c, b).small_wonder_flags() & Building::reduces_corruption))
		direct_at<players::recompute_economy>(c, depth, owner(c, city));
	if ((building(c, b).flags() & Building::water_yields) || (building(c, b).wonder_flags() & Building::trade_in_tiles)) {
		static constexpr uint32_t at[3][2] = {{0x56c, 0x55c}, {0x56c, 0x55c}, {0x558, 0x568}};
		sum_tiles(c, depth, city, entry, at, true);
		recompute_food(c, depth, city, false);
	}
	recompute_food(c, depth, city, true);
	if (building(c, b).culture() > 0) {
		city.culture_income() = 0;
		for (int32_t other = 0; other < building_count(c); ++other) {
			if (!direct_at<has_improvement>(c, depth, city, other, true)) continue;
			const int32_t tech = building(c, other).obsolete_by();
			if (tech >= 0 && direct_at<players::has_tech>(c, depth, owner(c, city), tech) &&
			    !(building(c, other).characteristics() & Building::wonder))
				continue;
			const int32_t income = city.culture_income();
			const int32_t points = static_cast<int32_t>(method_at(c, depth, civ3_culture_building_points,
			                                                      globals::players_culture + city.owner() * player_size,
			                                                      {u32(other), city.addr}));
			const int32_t sum = plus(points, income);
			city.culture_income() = sum <= 0 ? 0 : sum;
		}
	}
	end();
}

// The new citizen's id is a local 0x20 below the entry esp, and
// neighbor_offset's offsets below it; each citizen of `race` (the owner's
// for -1) joins the list, and the city's yields and happiness are
// recomputed, as recompute_yields_and_happiness does but for its tests of
// the tiles and its count of the citizens who do not eat.
void add_population(rc::Cpu& c, City city, int32_t count, int32_t race) {
	constexpr uint32_t depth = 0x20;
	const uint32_t entry = c.esp;
	for (int32_t i = 0; i < count; ++i) {
		if (city.population().size() >= largest_size) return;
		const uint32_t z = method_at(c, depth, civ3_citizen_list_add, city.citizens().addr, {entry - 0x20});
		if (!z) continue;
		const int32_t nationality = race == -1 ? owner_field<int32_t>(c, city, globals::players_race).get() : race;
		method_at(c, depth, civ3_citizen_init, z, {u32(Field<int32_t>(c.mem, entry - 0x20)), u32(city.id()), u32(nationality)});
		const int32_t size = city.population().size();
		city.population().size() = plus(size, 1) >= INT32_MAX ? INT32_MAX : plus(size, 1);
		static constexpr uint32_t at[3][2] = {{0x1c, 0x18}, {0x14, 0x10}, {0xc, 8}};
		sum_tiles(c, depth, city, entry, at, false);
		recompute_food(c, depth, city, false);
		virtual_at(c, depth, city.addr, City::assign_citizens_slot, {0});
	}
}

} // namespace civ3::cities

CIV3_ADAPTER(city_turns_to_build, civ3::cities::turns_to_build);
CIV3_ADAPTER(city_set_production, civ3::cities::set_production);
CIV3_ADAPTER(city_spawn_unit_if_done, civ3::cities::spawn_unit_if_done);
CIV3_ADAPTER(city_add_building_if_done, civ3::cities::add_building_if_done);
CIV3_ADAPTER(city_do_production, civ3::cities::do_production);
CIV3_ADAPTER(city_add_or_remove_improvement, civ3::cities::add_or_remove_improvement);
CIV3_ADAPTER(city_add_population, civ3::cities::add_population);

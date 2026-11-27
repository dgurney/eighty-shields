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

#include "civ3/game/native/object_lifetimes.h"
#include "civ3/game/native/city.h"
#include "civ3/net/screen_views.h"
#include "civ3/ui/wonder_splash.h"
#include "civ3/guest/frame.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/replay.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/ui/animator.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/trade_net.h"
#include "civ3/ui/advisor_spaceship.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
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
#include "civ3/ui/game_popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_cityproduce, "CITYPRODUCE");
CIV3_STRING(str_mp_wonder_completion, "MP_WONDER_COMPLETION");
CIV3_STRING(str_their_spaceship_part, "SUMMARY_THEIR_SPACESHIP_PART");
CIV3_STRING(str_wonderproduce, "WONDERPRODUCE");

} // namespace source_literals
} // namespace

namespace {

using civ3::gaddr;
using civ3::City;
using civ3::Citizen;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::Building;
using civ3::biq::UnitType;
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
constexpr uint32_t mp_pending_lost_wonder = 0x10;
// The unit's state of going to a place (unit_set_state's).
constexpr uint32_t state_go_to = 0x10;
constexpr int32_t air = 2;
constexpr int32_t max_experience = 3;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t at_least_0(int32_t v) { return v < 0 ? 0 : v; }
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
	return a / b;
}

int32_t building_count() { return civ3::the_scenario().building_count(); }
Building building(int32_t b) {
	return civ3::the_scenario().buildings()[u32(b)];
}
UnitType unit_type(int32_t t) {
	return civ3::the_scenario().unit_types()[u32(t)];
}
civ3::biq::Citizen citizen_type(int32_t t) {
	return civ3::the_scenario().citizens()[u32(t)];
}
gaddr<char> building_name(int32_t b) { return building(b).name().ptr(); }

Player owner(const City& city) { return civ3::player(city.owner()); }
// Whether a person plays the owner.
bool human(const City& city) {
	return (civ3::the_game().human_players() & 1u << (u32(civ3::player(city.owner()).id()) & 31)) != 0;
}
bool on_screen_player(const City& city) {
	return int32_t{city.owner()} == civ3::the_main_screen().screen_player();
}
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

// The order's type and id, through the city's getter into the locals at
// `type` and `id`.
void read_order(const City& city, civ3::Local<int32_t> type, civ3::Local<int32_t> id) {
	civ3::cities::get_order(city, type.ptr(), id.ptr());
}
int32_t cost_now(const City& city) {
	return civ3::cities::order_cost(city);
}
// The shields an order of the type costs its owner; `other` for one of no
// type, which the original takes from an argument slot.
int32_t cost_of(const City& city, int32_t type, int32_t id, int32_t other) {
	switch (type) {
	case City::nothing: return 0;
	case improvement:
		return civ3::players::improvement_cost(owner(city), id, false);
	case unit:
		return civ3::players::unit_cost(owner(city), id, false);
	default: return other;
	}
}
// The shields the city keeps once an order is done: none where the order
// now costs something, else what it costs (the original asks twice).
int32_t shields_left(const City& city) {
	return cost_now(city) > 0 ? 0 : cost_now(city);
}
bool capitalization(int32_t b) { return (building(b).flags() & Building::capitalization) != 0; }

// The tile's index as the original inlines tile_at's.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	return civ3::map::tile(map, tile_index(map, x, y));
}
// Whether the screen's player has the bit of the tile's bits, for a redraw
// of the map.
bool screen_player_sees(uint32_t bits) {
	const int32_t screen = civ3::the_main_screen().screen_player();
	const int32_t id = civ3::player(screen).id();
	return (bits & 1u << (u32(id) & 31)) != 0;
}
bool tile_on_screen(const City& city) {
	return civ3::ui::main_screen_tile_on_screen(civ3::the_main_screen(), city.x(), city.y(), 0, 0) != 0;
}
void text_param(uint32_t index, gaddr<char> text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
void city_produce_message(const City& city, gaddr<char> name) {
	text_param(0, city.name().ptr());
	text_param(1, name);
	civ3::ui::main_screen_map_message(civ3::the_main_screen(), city.x(), city.y(), ::source_literals::str_cityproduce.ptr(), 1);
}
// A building's or a unit type's text with its Civilopedia link.
void link_param(uint32_t index, int32_t b) {
	const gaddr<char> name = building_name(b);
	const uint32_t kind = civ3::biq::building::civilopedia_kind(u32(b));
	const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::net::screens::civilopedia(), b, static_cast<int32_t>(kind)));
	civ3::engine::text_param_link(index, name, static_cast<int32_t>(link));
}

// The food its citizens eat and the food over, then its production,
// commerce and happiness; the original counts the citizens who do not eat
// (resisting) through the citizens' query, or inlined.
void recompute_food(const City& city, bool inline_count) {
	if ((city.status() & 1) == 1) {
		city.yields()[City::food_eaten] = city.tile_yields()[0];
	} else if (inline_count) {
		const int32_t size = city.population().size();
		int32_t resisting = 0;
		for (int32_t i = 0; i <= city.citizens().last(); ++i) {
			const Citizen z{city.citizens().object(i).as<Citizen>()};
			if (z && z.status() != 0) ++resisting;
		}
		city.yields()[City::food_eaten] =
			times(minus(size, resisting), civ3::the_scenario().rules().food_per_citizen());
	} else {
		const int32_t size = city.population().size();
		const int32_t food = civ3::the_scenario().rules().food_per_citizen();
		const int32_t resisting =
			civ3::cities::resisting_citizens(city, static_cast<int32_t>(none));
		city.yields()[City::food_eaten] = times(minus(size, resisting), food);
	}
	city.yields()[City::food_surplus] = minus(city.tile_yields()[0], city.yields()[City::food_eaten]);
	civ3::cities::recompute_production(city);
	civ3::cities::recompute_commerce(city);
	civ3::cities::recompute_happiness(city);
}

// The yields of the tiles it works, as recompute_yields_and_happiness sums
// them but for map_in_bounds' test of the tiles around, and of its own where
// `own_by_call`: neighbor_offset's offsets (dx, dy) at the three places below
// the entry esp the original gives, for its own tile, each tile around and
// one of its area again.
void sum_tiles(const City& city, bool own_by_call) {
	for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
	const auto place = [&](int32_t n, int32_t& x, int32_t& y) {
		int32_t dx{}, dy{};
		civ3::map::neighbor_offset(n, civ3::local_view<int32_t>(dx).ptr(), civ3::local_view<int32_t>(dy).ptr());
		const Map map = civ3::the_map();
		x = civ3::map::wrap_x(map, plus(city.x(), dx));
		y = civ3::map::wrap_y(map, plus(city.y(), dy));
	};
	const auto add = [&](int32_t x, int32_t y) {
		for (int32_t k = 0; k < 3; ++k)
			city.tile_yields()[u32(k)] += civ3::cities::tile_yield_at(city, k, x, y);
	};
	const auto in_bounds = [&](int32_t x, int32_t y) {
		return civ3::map::in_bounds(civ3::the_map(), x, y);
	};
	int32_t x, y;
	place(0, x, y);
	const Map map = civ3::the_map();
	if (own_by_call ? in_bounds(x, y) : x >= 0 && x < map.width() && y >= 0 && y < map.height()) add(x, y);
	for (int32_t n = 1; n < area_tiles; ++n) {
		place(n, x, y);
		if (!in_bounds(x, y) || tile_there(x, y).city_area() != city.id()) continue;
		place(n, x, y);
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
int32_t turns_to_build(City city, int32_t type, int32_t id, bool use_stored) {
	int32_t current_type{}, current_id{};
	int32_t production = city.yields()[City::shields_net];
	if (production <= 0) return 9999;
	int32_t cost = id;
	if (type == City::nothing) {
		cost = 0;
	} else if (type == improvement) {
		cost = cost_of(city, type, id, id);
		read_order(city, civ3::local_view<int32_t>(current_type), civ3::local_view<int32_t>(current_id));
		int32_t construction = 0;
		if (current_type == improvement) {
			for (int32_t i = 0; i <= city.citizens().last(); ++i) {
				const Citizen z{city.citizens().object(i).as<Citizen>()};
				if (z && z.status() == 0) construction = plus(construction, citizen_type(z.worker_type()).construction());
			}
		}
		production = at_least_0(plus(production, construction));
	} else if (type == unit) {
		cost = cost_of(city, type, id, id);
	}
	if (use_stored) {
		const int32_t shields = city.shields();
		const int32_t extra = city.order().type() == improvement ? city.extra_shields().get() : 0;
		cost = minus(cost, at_least_0(plus(extra, shields)));
	}
	const int32_t turns = quotient(cost, production, "city_get_turns_to_build");
	const int32_t rounded = plus(turns, cost > times(turns, production) ? 1 : 0);
	return rounded < 1 ? 1 : rounded;
}

// The order's type and id are read back into a local 0x10 below the entry
// esp (0xc the second time) and the id's argument slot. `ask`'s byte asks the
// screen's player to confirm; its dword is the cost of an order of no known
// kind. Changing the order keeps the shields up to the new order's cost,
// flags a capitalization, recomputes a mobilized owner's tiles, and moves
// the owner's counts and weights of what its cities build.
void set_production(City city, int32_t type, int32_t id, uint32_t ask) {
	int32_t id_slot_storage = id;
	int32_t current_type{};
	const bool asked = static_cast<uint8_t>(ask) != 0;
	if (type != city.order().type() || id != city.order().id()) {
		if (on_screen_player(city) && asked && !multiplayer() &&
		    !static_cast<uint8_t>(civ3::cities::confirm_production_switch(city, type, id)))
			return;
		const int32_t old_type = city.order().type(), old_id = city.order().id();
		city.order().type() = type;
		city.order().id() = id;
		bool counts = true;
		if (type == improvement && capitalization(id)) {
			city.status() |= status_capitalizing;
		} else {
			city.status() &= ~status_capitalizing;
			counts = type != City::nothing;
		}
		if (counts) {
			const int32_t shields = city.shields();
			read_order(city, civ3::local_view<int32_t>(current_type), civ3::local_view<int32_t>(id_slot_storage));
			const int32_t cost = cost_of(city, current_type, civ3::local_view<int32_t>(id_slot_storage), static_cast<int32_t>(ask));
			if (shields > cost) {
				read_order(city, civ3::local_view<int32_t>(current_type), civ3::local_view<int32_t>(id_slot_storage));
				const int32_t cap = cost_of(city, current_type, civ3::local_view<int32_t>(id_slot_storage), static_cast<int32_t>(ask));
				city.shields() = cap < cost_now(city) ? cap : cost_now(city);
			}
		}
		if (civ3::player(city.owner()).mobilized() == 1) {
			for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
			civ3::cities::add_or_remove_tile_yield(city, 0, true);
			for (int32_t n = 1; n < area_tiles; ++n)
				if (civ3::cities::tile_in_area(city, n))
					civ3::cities::add_or_remove_tile_yield(city, n, true);
			civ3::cities::recompute_food_and_yields(city);
			city.assign_citizens(0);
		}
		if ((type == improvement && capitalization(id)) || (old_type == improvement && capitalization(old_id))) {
			civ3::cities::update_food_consumption(city);
			recompute_production(city);
			recompute_commerce(city);
			recompute_happiness(city);
		}
		const bool weighs = asked && human(city);
		if (old_type == improvement) {
			civ3::player(city.owner()).improvements_ordered()[u32(old_id)] -= 1;
			if (weighs) civ3::player(city.owner()).improvement_weights()[u32(old_id)] -= unorder_weight;
		} else if (old_type == unit) {
			civ3::player(city.owner()).units_ordered()[u32(old_id)] -= 1;
			civ3::players::remove_unit_strategies(owner(city), old_id, 1);
			if (weighs) civ3::player(city.owner()).unit_weights()[u32(old_id)] -= unorder_weight;
		}
		if (type == improvement) {
			civ3::player(city.owner()).improvements_ordered()[u32(id)] += 1;
			if (weighs) civ3::player(city.owner()).improvement_weights()[u32(id)] += order_weight;
			city.rally_x() = -1;
			city.rally_y() = -1;
			if (building(id).characteristics() & Building::wonder)
				civ3::ui::main_screen_wonder_started(civ3::the_main_screen(), static_cast<int32_t>(city.owner()), id);
		} else if (type == unit) {
			civ3::player(city.owner()).units_ordered()[u32(id)] += 1;
			civ3::players::add_unit_strategies(owner(city), id, 1);
			if (weighs) civ3::player(city.owner()).unit_weights()[u32(id)] += order_weight;
		}
	}
	if (on_screen_player(city) && civ3::city_form_open())
		civ3::ui::city_form_refresh(civ3::the_city_form());
}

// The order's type and id are locals 4 and 8 below the entry esp. A unit
// that costs population waits for a city larger than its cost, but where the
// city's food runs short, the screen's player agrees (or asks to see the
// city), or an AI's other player makes it; its citizens are taken from the
// owner's race first, then from the others', the city razed where none are
// left. A unit goes to the city's rally point, an air unit rebasing there.
void spawn_unit_if_done(City city) {
	int32_t order_type{}, order_id{};
	read_order(city, civ3::local_view<int32_t>(order_type), civ3::local_view<int32_t>(order_id));
	const int32_t id = order_id;
	const int32_t shields = city.shields();
	const int32_t extra = order_extra_shields(city);
	const int32_t cost = cost_of(city, unit, id, id);
	if (at_least_0(plus(extra, shields)) < cost) return;
	if (city.population().size() <= unit_type(id).population_cost()) {
		if (city.yields()[City::food_surplus] >= 1) return;
		if (multiplayer() && human(city)) return;
		if (on_screen_player(city)) {
			const int32_t r = civ3::ui::main_screen_confirm_population_unit(civ3::the_main_screen(), id, city);
			if (r < 2) {
				if (r == 1) civ3::zoom_to_city() = 1;
				return;
			}
		} else if (!human(city)) {
			city.ai_set_production(0);
			return;
		}
	}
	city.status() &= ~status_10;
	city.extra_shields() = 0;
	city.shields() = shields_left(city);
	if (human(city)) civ3::player(city.owner()).unit_weights()[u32(id)] += done_weight;
	const Unit u = civ3::players::spawn_unit(owner(city), id, city.x(), city.y(), static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	if (u) {
		int32_t experience = civ3::cities::unit_experience(city, unit_type(id).ptr());
		experience = experience < 0 ? 0 : experience > max_experience ? max_experience : experience;
		u.experience() = experience;
		if (unit_type(id).population_cost() > 0) {
			if (city.food() < 0) city.food() = 0;
			const int32_t pop_cost = unit_type(id).population_cost(), size = city.population().size();
			const int32_t n = pop_cost < size ? pop_cost : size;
			const auto remove = [&](int32_t count, uint32_t race) {
				return remove_population(city, count, static_cast<int32_t>(race), false);
			};
			int32_t removed = remove(n, u32(civ3::player(city.owner()).race()));
			if (removed < n) {
				for (uint32_t p = 1; p < Player::count; ++p) {
					if (static_cast<int32_t>(p) > the_game().last_player() || p == city.owner()) continue;
					const Field<int32_t> race = civ3::player(p).race();
					const int32_t r = remove(minus(n, removed), u32(race));
					if (r <= 0) continue;
					removed = plus(removed, r);
					u.race() = race;
					if (city.population().size() == 0)
						civ3::player(p).relations()[u32(city.owner())][Player::abandoned_cities] += 1;
					if (removed == n) break;
				}
			}
			if (city.population().size() == 0) {
				const uint8_t was = city.owner();
				raze(city, int32_t{was}, false);
				if (on_screen_player(city) && tile_on_screen(city)) {
					const int32_t x = city.x(), y = city.y();
					uint32_t seen = tile_there(x, y).visible()[0];
					seen |= map::tile_at(x, y).visible()[1];
					seen |= map::tile_at(x, y).visible()[2];
					seen |= map::tile_at(x, y).visible_by_recon();
					if (screen_player_sees(seen)) civ3::the_animator().map_redraw() = 1;
				}
				const auto landmass = static_cast<int16_t>(tile_there(city.x(), city.y()).get_landmass());
				players::check_elimination(player(was), int32_t{landmass}, 0, false);
				return;
			}
		}
		const auto rx = static_cast<int16_t>(city.rally_x().get()), ry = static_cast<int16_t>(city.rally_y().get());
		if (rx != -1 && ry != -1) {
			bool send = false;
			if (unit_type(u.type()).unit_class() == air) {
				if (civ3::units::check_rebase_target(u, int32_t{rx}, int32_t{ry})) {
					// The original traces "CityProd" here, through a function
					// that returns at once (debug_trace).
					civ3::units::rebase(u, int32_t{static_cast<int16_t>(city.rally_x().get())}, int32_t{static_cast<int16_t>(city.rally_y().get())});
					send = multiplayer();
				}
			} else {
				civ3::units::set_state(u, static_cast<int32_t>(state_go_to));
				u.goto_x() = rx;
				u.goto_y() = ry;
				send = multiplayer();
			}
			if (send) {
				u.take_turn();
				net::send_unit(the_mp_object(), u, 0);
			}
		}
	}
	if (!civ3::cities::next_in_queue(city))
		city.ai_set_production(1);
	if (!on_screen_player(city)) return;
	civ3::game::advisor_close();
	if ((city.governor() & governor_10) == governor_10 || !(the_game().preferences() & preference_advisor) || multiplayer())
		city_produce_message(city, unit_type(id).name().ptr());
	else
		civ3::cities::show_production_done(city, static_cast<int32_t>(unit), id);
	if (on_screen_player(city) && tile_on_screen(city)) {
		const int32_t x = city.x(), y = city.y();
		const uint32_t a = tile_there(x, y).visible()[0], b = tile_there(x, y).visible()[1];
		const uint32_t d = tile_there(x, y).visible()[2], e = tile_there(x, y).visible_by_recon();
		if (screen_player_sees(a | b | d | e)) civ3::the_animator().map_redraw() = 1;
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
void do_production(City city) {

	civ3::storage_t<int32_t> id_at_storage{};
	civ3::storage_t<int32_t> type_at_storage{};
	const auto type_at = civ3::local_view<int32_t>(type_at_storage), id_at = civ3::local_view<int32_t>(id_at_storage);
	if (city.status() & status_capitalizing) {
		city.shields() = shields_left(city);
		if (civ3::cities::next_in_queue(city)) return;
		if (human(city) && (city.governor() & governor_10) != governor_10) return;
		city.ai_set_production(1);
		return;
	}
	if (const int32_t net = city.yields()[City::shields_net]; net > 0) {
		const int32_t total = plus(city.shields(), net);
		read_order(city, type_at, id_at);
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
		const int32_t type = type_at, id = id_at;
		const int32_t cost = type == improvement || type == unit ? cost_of(city, type, id, 0) : 0;
		city.shields() = total < cost ? total : cost_now(city);
	}
	switch (city.order().type()) {
	case City::nothing:
		city.extra_shields() = 0;
		city.ai_set_production(0);
		return;
	case improvement: {
		int32_t construction = 0;
		for (int32_t i = 0; i <= city.citizens().last(); ++i) {
			const Citizen z{city.citizens().object(i).as<Citizen>()};
			if (z && z.status() == 0) construction = plus(construction, citizen_type(z.worker_type()).construction());
		}
		city.extra_shields() = plus(city.extra_shields(), construction);
		add_building_if_done(city);
		return;
	}
	case unit: spawn_unit_if_done(city); return;
	default: return;
	}
}

void add_building_if_done(City city) {
	int32_t order_type{}, order_id{};
	read_order(city, civ3::local_view<int32_t>(order_type), civ3::local_view<int32_t>(order_id));
	const int32_t b = order_id;
	if ((building(b).characteristics() & Building::wonder) &&
	    civ3::game::wonder_built(civ3::the_game(), b)) {
		if (!human(city)) {
			city.take_wonder();
			read_order(city, civ3::local_view<int32_t>(order_type), civ3::local_view<int32_t>(order_id));
			if (order_type != improvement || order_id != b)
				do_production(city);
			return;
		}
		city.build_costliest();
		if (!on_screen_player(city)) return;
		if (multiplayer()) {
			read_order(city, civ3::local_view<int32_t>(order_type), civ3::local_view<int32_t>(order_id));
			const MpObject mp = the_mp_object();
			mp.deferred_popup() = mp_pending_lost_wonder;
			mp.deferred_args()[0] = order_id;
			mp.deferred_args()[1] = order_type;
			mp.deferred_args()[2] = b;
			mp.deferred_args()[3] = city.id();
			return;
		}
		text_param(0, city.name().ptr());
		link_param(0, b);
		read_order(city, civ3::local_view<int32_t>(order_type), civ3::local_view<int32_t>(order_id));
		const int32_t type = order_type, id = order_id;
		if (type == improvement) {
			link_param(1, id);
		} else if (type == unit) {
			const gaddr<char> name = unit_type(id).name().ptr();
			const uint32_t link = static_cast<uint32_t>(civ3::ui::civilopedia_link(civ3::net::screens::civilopedia(), id, static_cast<int32_t>(unit_link_kind)));
			civ3::engine::text_param_link(1, name, static_cast<int32_t>(link));
		}
		civ3::storage_t<GamePopup> popup_storage{};
		const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
		civ3::ui::construct_game_popup(popup);
		popup.popup().set_script_text(script_path().ptr().as<const char>(), ::civ3::source_literals::str_wonderchange.ptr(), -1, 0, 0, 0);
		if (static_cast<uint32_t>(civ3::ui::popup_show(popup.popup(), 0, 0)) == 0) civ3::zoom_to_city() = 1;
		civ3::ui::destroy_game_popup(popup);
		return;
	}
	const auto can_build = [&] {
		return static_cast<uint8_t>(civ3::players::can_build_improvement(owner(city), b, false)) != 0;
	};
	if (!((!has_improvement(city, b, true) && can_build()) ||
	      (human(city) && (city.governor() & governor_10) != governor_10 && can_build()) ||
	      static_cast<uint8_t>(civ3::cities::next_in_queue(city)))) {
		city.ai_set_production(0);
		return;
	}
	const int32_t shields = city.shields();
	read_order(city, civ3::local_view<int32_t>(order_type), civ3::local_view<int32_t>(order_id));
	const int32_t extra = order_type == improvement ? city.extra_shields().get() : 0;
	const int32_t cost = cost_of(city, improvement, b, b);
	if (at_least_0(plus(shields, extra)) < cost) return;
	city.status() &= ~status_10;
	city.shields() = shields_left(city);
	city.extra_shields() = 0;
	if (human(city)) civ3::player(city.owner()).improvement_weights()[u32(b)] += done_weight;
	add_or_remove_improvement(city, b, 1u, 0u);
	if (!civ3::cities::next_in_queue(city))
		city.ai_set_production(1);
	const uint8_t own = city.owner();
	if (int32_t{own} == civ3::the_main_screen().screen_player()) {
		civ3::game::advisor_close();
		if ((city.governor() & governor_10) == governor_10 || multiplayer())
			city_produce_message(city, building_name(b));
		else
			civ3::cities::show_production_done(city, static_cast<int32_t>(improvement), b);
		if (tile_on_screen(city) && screen_player_sees(tile_there(city.x(), city.y()).explored()))
			civ3::the_animator().map_redraw() = 1;
	} else if (building(b).characteristics() & Building::wonder) {
		const Popup popup(civ3::ui::get_popup_form());
		text_param(0, city.name().ptr());
		const gaddr<char> adjective = civ3::players::civ_adjective(player(own));
		text_param(1, adjective);
		link_param(0, b);
		const uint32_t network = multiplayer() ? civ3::Popup::not_now : 0u;
		popup.set_script_text(civ3::script_path().ptr().as<const char>(), ::source_literals::str_wonderproduce.ptr(), -1, 0, network, 0);
		civ3::ui::popup_show(popup, 0, 0);
	} else if (building(b).spaceship_part() != -1 &&
	           civ3::player(civ3::the_main_screen().screen_player()).spy()[own]) {
		const gaddr<char> noun = civ3::players::civ_noun(player(own));
		text_param(0, noun);
		text_param(1, building_name(b));
		civ3::ui::main_gui_show_notice(civ3::the_main_gui(), ::source_literals::str_their_spaceship_part.ptr(), civ3::NoticeAction{});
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
void add_or_remove_improvement(City city, int32_t b, uint32_t add, uint32_t quiet) {
	civ3::storage_t<TextReader> reader_storage{};
	const TextReader reader = civ3::local_view<TextReader>(reader_storage);
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<Date> date_storage{};
	const Date date = civ3::local_view<Date>(date_storage);
	civ3::engine::text_reader_construct(reader);
	civ3::engine::surface_construct(surface);
	civ3::ui::get_popup_form();
	const auto end = [&] {
		civ3::engine::surface_destruct(surface);
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::engine::text_reader_base_destruct(reader);
	};
	if (add) {
		const int32_t part = building(b).spaceship_part();
		if (part != -1) {
			civ3::player(city.owner()).spaceship_parts()[u32(part)] += 1;
			if (!static_cast<uint8_t>(quiet) && on_screen_player(city) && !multiplayer())
				civ3::ui::spaceship_screen_update(civ3::net::screens::spaceship_screen(), false);
			end();
			return;
		}
		if (building(b).flags() & Building::center_of_empire) {
			const City capital = find_city(the_city_list(), civ3::player(city.owner()).capital());
			if (capital && has_improvement(capital, b, false))
				add_or_remove_improvement(capital, b, 0u, 0u);
			players::set_capital(owner(city), city);
		}
		bitmap::set(city.improvements(), b, true);
		bitmap::set(city.improvements_too(), b, true);
		game::date_construct_turn(date, the_game().turn());
		const int32_t year = date.year() ? date.year().get() : 1;
		city.buildings().entries()[u32(b)].year() = year;
		city.buildings().entries()[u32(b)].civ() = city.owner();
		city.buildings().entries()[u32(b)].culture() = 0;
		civ3::engine::dataio_destruct(date.io());
		civ3::player(city.owner()).building_counts()[u32(b)] += 1;
		const int32_t upkeep = city.upkeep();
		city.upkeep() = plus(improvement_maintenance(city, b), upkeep);
		city.pollution() = plus(building(b).pollution(), city.pollution());
		if (building(b).characteristics() & Building::wonder) {
			civ3::game::set_wonder_city(civ3::the_game(), b, city.id());
			civ3::game::set_wonder_built(civ3::the_game(), b, 1);
			replay::add(the_replay(), replay_wonder, city.owner(), city.x(), city.y(), building_name(b), 0);
			if (building(b).wonder_flags() & Building::pays_trade_maintenance)
				players::recompute_maintenance(owner(city));
		}
		if (building(b).characteristics() & Building::small_wonder)
			civ3::player(city.owner()).small_wonder_cities()[u32(b)] = city.id();
		if (building(b).flags() & Building::replaces_other_buildings) {
			for (int32_t other = 0; other < building_count(); ++other) {
				const auto replaced = [&] {
					const Building o = building(other);
					return (o.flags() & Building::replaces_other_buildings) && other != b &&
					       has_improvement(city, other, false) &&
					       !(building(other).characteristics() & (Building::wonder | Building::small_wonder)) &&
					       !(building(other).flags() & (Building::center_of_empire | Building::allows_city_level_2 |
					                                       Building::allows_city_level_3));
				};
				if (!replaced()) continue;
				const Player p = owner(city);
				const int32_t gold = civ3::cities::improvement_gold(city, other);
				players::set_treasury(owner(city), plus(plus(gold, p.gold_rest()), p.gold_key()));
				if (civ3::cities::can_take_outside_shields(city, 0)) {
					const int32_t s = civ3::cities::improvement_shields(city, other);
					if (s > 0) {
						const int32_t v = plus(city.shields(), s);
						city.shields() = v < cost_now(city) ? v : cost_now(city);
					}
				}
				add_or_remove_improvement(city, other, 0u, 0u);
			}
		}
		const uint32_t kinds = building(b).characteristics();
		if ((kinds & (Building::wonder | Building::small_wonder)) && !static_cast<uint8_t>(quiet) && on_screen_player(city)) {
			if (multiplayer()) {
				const Popup popup(civ3::ui::get_popup_form());
				text_param(0, building_name(b));
				text_param(1, city.name().ptr());
				civ3::ui::popup_form_set_text(popup, civ3::script_path().ptr(), ::source_literals::str_mp_wonder_completion.ptr(), static_cast<int32_t>(none), nullptr, civ3::Popup::not_now, nullptr);
				civ3::ui::popup_show(popup, 0, 0);
			} else {
				civ3::cities::wonder_movie_play(the_wonder_splash(), b, city);
			}
		}
		if (building(b).characteristics() & Building::wonder) {
			if (the_game().flags() & rules_wonder_score) {
				const int32_t multiplier = the_game().unknown_340()[5];
				Field<int32_t> score = civ3::player(city.owner()).victory_points()[0];
				score = plus(times(building(b).cost(), multiplier), score);
				Field<int32_t> score_too = civ3::player(city.owner()).unknown_15b8()[0];
				score_too = plus(times(building(b).cost(), multiplier), score_too);
			}
			players::wonder_golden_age(owner(city));
		}
		if (building(b).wonder_flags() & Building::two_free_advances) {
			int32_t last = -1;
			for (int32_t k = 2; k > 0; --k) {
				const int32_t start = civ3::player(city.owner()).research();
				int32_t techs = civ3::the_scenario().tech_count();
				if (start < 0 || start >= techs || techs <= 0) continue;
				for (int32_t j = 0; j < techs; ++j, techs = civ3::the_scenario().tech_count()) {
					const int32_t t = plus(j, start) % techs;
					if (!players::can_research(owner(city), t) || (last != -1 && last == t)) continue;
					last = t;
					// This wonder gives the advance without a civilization source.
					const Player p = owner(city);
					p.tech_acquired_pending() = 0;
					p.tech_acquired_first_source().bytes()[0] = 0;
					p.tech_acquired_second_source().bytes()[0] = 0;
					p.acquired_tech() = -1;
					if (multiplayer())
						net::unlock_technology(the_mp_object(), city.owner(), t, 0, quiet, 1);
					else
						players::unlock_technology(owner(city), t, 0, quiet, 1);
					break;
				}
			}
		}
	} else {
		bitmap::set(city.improvements(), b, false);
		Field<int16_t> count = civ3::player(city.owner()).building_counts()[u32(b)];
		if (count > 0) count -= 1;
		const int32_t upkeep = city.upkeep();
		city.upkeep() = minus(upkeep, improvement_maintenance(city, b));
		city.pollution() = minus(city.pollution(), building(b).pollution());
		if (building(b).characteristics() & Building::wonder)
			civ3::game::set_wonder_city(civ3::the_game(), b, static_cast<int32_t>(none));
		if (building(b).characteristics() & Building::small_wonder)
			civ3::player(city.owner()).small_wonder_cities()[u32(b)] = -1;
		if (building(b).wonder_flags() & Building::pays_trade_maintenance)
			players::recompute_maintenance(owner(city));
	}

	const Building bldg = building(b);
	if ((bldg.flags() & (Building::allows_water_trade | Building::allows_air_trade)) ||
	    (bldg.wonder_flags() & Building::safe_sea_travel))
		civ3::trade_net::recompute_city_connections(civ3::the_trade_net(), 0);
	if (building(b).gain_in_every_city() != -1 || building(b).gain_on_continent() != -1) {
		players::recompute_auto_improvements(owner(city));
		players::recompute_maintenance(owner(city));
		players::recompute_gains(owner(city));
	}
	if ((building(b).flags() & Building::center_of_empire) ||
	    (building(b).small_wonder_flags() & Building::reduces_corruption))
		players::recompute_economy(owner(city));
	if ((building(b).flags() & Building::water_yields) || (building(b).wonder_flags() & Building::trade_in_tiles)) {
		sum_tiles(city, true);
		recompute_food(city, false);
	}
	recompute_food(city, true);
	if (building(b).culture() > 0) {
		city.culture_income() = 0;
		for (int32_t other = 0; other < building_count(); ++other) {
			if (!has_improvement(city, other, true)) continue;
			const int32_t tech = building(other).obsolete_by();
			if (tech >= 0 && players::has_tech(owner(city), tech) &&
			    !(building(other).characteristics() & Building::wonder))
				continue;
			const int32_t income = city.culture_income();
			const int32_t points = civ3::culture::building_points(civ3::player(city.owner()).culture(), other, city);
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
void add_population(City city, int32_t count, int32_t race) {
	for (int32_t i = 0; i < count; ++i) {
		if (city.population().size() >= largest_size) return;
		civ3::storage_t<int32_t> z_storage{};
		const Citizen z = civ3::citizens::add_to(city.citizens(), civ3::local_view<int32_t>(z_storage).ptr());
		if (!z) continue;
		const int32_t nationality = race == -1 ? civ3::player(city.owner()).race().get() : race;
		civ3::citizens::init(z, civ3::local_view<int32_t>(z_storage), city.id(), nationality);
		const int32_t size = city.population().size();
		city.population().size() = plus(size, 1) >= INT32_MAX ? INT32_MAX : plus(size, 1);
		sum_tiles(city, false);
		recompute_food(city, false);
		city.assign_citizens(0);
	}
}

} // namespace civ3::cities


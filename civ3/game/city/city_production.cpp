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

#include "civ3/game/object_lifetimes.h"
#include "civ3/game/interface.h"
#include "civ3/game/city.h"
#include "civ3/net/state.h"
#include "civ3/globals.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/replay.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/files.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/audio.h"
#include "civ3/game/trade_net.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/citizen.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"
#include <algorithm>

namespace {
namespace source_literals {

CIV3_STRING(str_cityproduce, "CITYPRODUCE");
CIV3_STRING(str_mp_wonder_completion, "MP_WONDER_COMPLETION");
CIV3_STRING(str_their_spaceship_part, "SUMMARY_THEIR_SPACESHIP_PART");
CIV3_STRING(str_wonderproduce, "WONDERPRODUCE");

} // namespace source_literals
} // namespace

namespace {
using civ3::City;
using civ3::Citizen;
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

civ3::biq::Citizen* citizen_type(civ3::GameState& rules_state, int32_t t) {
	return &rules_state.scenario.citizens[t];
}
char* building_name(civ3::GameState& rules_state, int32_t b) { return civ3::scenario::building(rules_state, b)->name.ptr(); }

// Whether a person plays the owner.
bool human(civ3::GameState& rules_state, City* city) {
	return (rules_state.game.human_players & 1u << (static_cast<uint32_t>(civ3::player(rules_state, city->owner)->id) & 31)) != 0;
}
bool on_screen_player(City* city) {
	return int32_t{city->owner} == civ3::game::the_interface().screen_player();
}

// The order's type and id, through the city's getter into the locals at
// `type` and `id`.
void read_order(City* city, int32_t& type, int32_t& id) {
	city->get_order(&type, &id);
}
int32_t cost_now(civ3::GameState& rules_state, City* city) {
	return city->order_cost(rules_state);
}
// The shields an order of the type costs its owner; `other` for one of no
// type, which the original takes from an argument slot.
int32_t cost_of(civ3::GameState& rules_state, City* city, int32_t type, int32_t id, int32_t other) {
	switch (type) {
	case City::nothing: return 0;
	case improvement:
		return civ3::player(rules_state, city->owner)->improvement_cost(rules_state, id, false);
	case unit:
		return civ3::player(rules_state, city->owner)->unit_cost(rules_state, id, false);
	default: return other;
	}
}
// The shields the city keeps once an order is done: none where the order
// now costs something, else what it costs (the original asks twice).
int32_t shields_left(civ3::GameState& rules_state, City* city) {
	return cost_now(rules_state, city) > 0 ? 0 : cost_now(rules_state, city);
}
bool capitalization(civ3::GameState& rules_state, int32_t b) { return (civ3::scenario::building(rules_state, b)->flags & Building::capitalization) != 0; }

// The tile's index as the original inlines tile_at's.
// Whether the screen's player has the bit of the tile's bits, for a redraw
// of the map.
bool screen_player_sees(civ3::GameState& rules_state, uint32_t bits) {
	const int32_t screen = civ3::game::the_interface().screen_player();
	const int32_t id = civ3::player(rules_state, screen)->id;
	return (bits & 1u << (static_cast<uint32_t>(id) & 31)) != 0;
}
bool tile_on_screen(City* city) {
	return civ3::game::the_interface().tile_on_screen(city->x, city->y, 0, 0) != 0;
}
void text_param(uint32_t index, char* text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
void city_produce_message(City* city, char* name) {
	text_param(0, city->name.ptr());
	text_param(1, name);
	civ3::game::the_interface().map_message(city->x, city->y, ::source_literals::str_cityproduce.ptr(), 1);
}
// A building's or a unit type's text with its Civilopedia link.
void link_param(civ3::GameState& rules_state, uint32_t index, int32_t b) {
	char* const name = building_name(rules_state, b);
	const uint32_t kind = civ3::biq::building::civilopedia_kind(rules_state, static_cast<uint32_t>(b));
	const uint32_t link = static_cast<uint32_t>(civ3::game::the_interface().civilopedia_link(b, static_cast<int32_t>(kind)));
	civ3::engine::text_param_link(index, name, static_cast<int32_t>(link));
}

// The food its citizens eat and the food over, then its production,
// commerce and happiness; the original counts the citizens who do not eat
// (resisting) through the citizens' query, or inlined.
void recompute_food(civ3::GameState& rules_state, City* city, bool inline_count) {
	if ((city->status & 1) == 1) {
		city->yields[City::food_eaten] = city->tile_yields[0];
	} else if (inline_count) {
		const int32_t size = city->population.size;
		int32_t resisting = 0;
		for (int32_t i = 0; i <= city->citizens.last; ++i) {
			Citizen* z{static_cast<Citizen*>(city->citizens.object(i))};
			if (z && z->status != 0) ++resisting;
		}
		city->yields[City::food_eaten] =
			(size - resisting) * rules_state.scenario.rules.food_per_citizen;
	} else {
		const int32_t size = city->population.size;
		const int32_t food = rules_state.scenario.rules.food_per_citizen;
		const int32_t resisting =
			city->resisting_citizens(static_cast<int32_t>(none));
		city->yields[City::food_eaten] = (size - resisting) * food;
	}
	city->yields[City::food_surplus] = city->tile_yields[0] - city->yields[City::food_eaten];
	city->recompute_production(rules_state);
	city->recompute_commerce(rules_state);
	city->recompute_happiness(rules_state);
}

// The yields of the tiles it works, as recompute_yields_and_happiness sums
// them but for map_in_bounds' test of the tiles around, and of its own where
// `own_by_call`: neighbor_offset's offsets (dx, dy) at the three places below
// the entry esp the original gives, for its own tile, each tile around and
// one of its area again.
void sum_tiles(civ3::GameState& rules_state, City* city, bool own_by_call) {
	for (uint32_t k = 0; k < 3; ++k) city->tile_yields[k] = 0;
	const auto place = [&](int32_t n, int32_t& x, int32_t& y) {
		int32_t dx{}, dy{};
		civ3::map::neighbor_offset(n, &dx, &dy);
		Map* map = &rules_state.scenario.map;
		x = map->wrap_x(city->x + dx);
		y = map->wrap_y(city->y + dy);
	};
	const auto add = [&](int32_t x, int32_t y) {
		for (int32_t k = 0; k < 3; ++k)
			city->tile_yields[k] += city->tile_yield_at(rules_state, k, x, y);
	};
	const auto in_bounds = [&](int32_t x, int32_t y) {
		return rules_state.scenario.map.in_bounds(x, y);
	};
	int32_t x, y;
	place(0, x, y);
	Map* map = &rules_state.scenario.map;
	if (own_by_call ? in_bounds(x, y) : x >= 0 && x < map->width && y >= 0 && y < map->height) add(x, y);
	for (int32_t n = 1; n < area_tiles; ++n) {
		place(n, x, y);
		if (!in_bounds(x, y) || civ3::map::tile_at(rules_state, x, y)->city_area != city->id) continue;
		place(n, x, y);
		if (in_bounds(x, y)) add(x, y);
	}
}

} // namespace

// The order's type and id are locals 4 and 8 below the entry esp. Kind 1's
// production counts the construction of the city's specialists (CTZN
// `construction`) where the city's own order is an improvement; an order of
// no known kind costs its id. With `use_stored` the shields it has toward
// its order (and an improvement's extra ones) count. Rounded up, at least 1;
// 9999 for a city that makes no shields.
int32_t civ3::City::turns_to_build(civ3::GameState& rules_state, int32_t type, int32_t id, bool use_stored) {
	City* city = this;
	int32_t current_type{}, current_id{};
	int32_t production = city->yields[City::shields_net];
	if (production <= 0) return 9999;
	int32_t cost = id;
	if (type == City::nothing) {
		cost = 0;
	} else if (type == improvement) {
		cost = cost_of(rules_state, city, type, id, id);
		read_order(city, current_type, current_id);
		int32_t construction = 0;
		if (current_type == improvement) {
			for (int32_t i = 0; i <= city->citizens.last; ++i) {
				Citizen* z{static_cast<Citizen*>(city->citizens.object(i))};
				if (z && z->status == 0) construction = construction + citizen_type(rules_state, z->worker_type)->construction;
			}
		}
		production = std::max<int32_t>(production + construction, 0);
	} else if (type == unit) {
		cost = cost_of(rules_state, city, type, id, id);
	}
	if (use_stored) {
		const int32_t shields = city->shields;
		const int32_t extra = city->order.type == improvement ? city->extra_shields : 0;
		cost = cost - std::max<int32_t>(extra + shields, 0);
	}
	const int32_t turns = civ3::checked_div(cost, production, "City::turns_to_build");
	const int32_t rounded = turns + (cost > turns * production ? 1 : 0);
	return rounded < 1 ? 1 : rounded;
}

// The order's type and id are read back into a local 0x10 below the entry
// esp (0xc the second time) and the id's argument slot. `ask`'s byte asks the
// screen's player to confirm; its dword is the cost of an order of no known
// kind. Changing the order keeps the shields up to the new order's cost,
// flags a capitalization, recomputes a mobilized owner's tiles, and moves
// the owner's counts and weights of what its cities build.
void civ3::City::set_production(civ3::GameState& rules_state, int32_t type, int32_t id, uint32_t ask) {
	City* city = this;
	int32_t id_slot_storage = id;
	int32_t current_type{};
	const bool asked = static_cast<uint8_t>(ask) != 0;
	if (type != city->order.type || id != city->order.id) {
		if (on_screen_player(city) && asked && !civ3::net::is_multiplayer() &&
		    !static_cast<uint8_t>(city->confirm_production_switch(rules_state, type, id)))
			return;
		const int32_t old_type = city->order.type, old_id = city->order.id;
		city->order.type = type;
		city->order.id = id;
		bool counts = true;
		if (type == improvement && capitalization(rules_state, id)) {
			city->status |= status_capitalizing;
		} else {
			city->status &= ~status_capitalizing;
			counts = type != City::nothing;
		}
		if (counts) {
			const int32_t shields = city->shields;
			read_order(city, current_type, id_slot_storage);
			const int32_t cost = cost_of(rules_state, city, current_type, id_slot_storage, static_cast<int32_t>(ask));
			if (shields > cost) {
				read_order(city, current_type, id_slot_storage);
				const int32_t cap = cost_of(rules_state, city, current_type, id_slot_storage, static_cast<int32_t>(ask));
				city->shields = cap < cost_now(rules_state, city) ? cap : cost_now(rules_state, city);
			}
		}
		if (civ3::player(rules_state, city->owner)->mobilized == 1) {
			for (uint32_t k = 0; k < 3; ++k) city->tile_yields[k] = 0;
			city->add_or_remove_tile_yield(rules_state, 0, true);
			for (int32_t n = 1; n < area_tiles; ++n)
				if (city->tile_in_area(rules_state, n))
					city->add_or_remove_tile_yield(rules_state, n, true);
			city->recompute_food_and_yields(rules_state);
			city->assign_citizens(rules_state, 0);
		}
		if ((type == improvement && capitalization(rules_state, id)) || (old_type == improvement && capitalization(rules_state, old_id))) {
			city->update_food_consumption(rules_state);
			city->recompute_production(rules_state);
			city->recompute_commerce(rules_state);
			city->recompute_happiness(rules_state);
		}
		const bool weighs = asked && human(rules_state, city);
		if (old_type == improvement) {
			civ3::player(rules_state, city->owner)->improvements_ordered[old_id] -= 1;
			if (weighs) civ3::player(rules_state, city->owner)->improvement_weights[old_id] -= unorder_weight;
		} else if (old_type == unit) {
			civ3::player(rules_state, city->owner)->units_ordered[old_id] -= 1;
			civ3::player(rules_state, city->owner)->remove_unit_strategies(rules_state, old_id, 1);
			if (weighs) civ3::player(rules_state, city->owner)->unit_weights[old_id] -= unorder_weight;
		}
		if (type == improvement) {
			civ3::player(rules_state, city->owner)->improvements_ordered[id] += 1;
			if (weighs) civ3::player(rules_state, city->owner)->improvement_weights[id] += order_weight;
			city->rally_x = -1;
			city->rally_y = -1;
			if (civ3::scenario::building(rules_state, id)->characteristics & Building::wonder)
				civ3::game::the_interface().wonder_started(static_cast<int32_t>(city->owner), id);
		} else if (type == unit) {
			civ3::player(rules_state, city->owner)->units_ordered[id] += 1;
			civ3::player(rules_state, city->owner)->add_unit_strategies(rules_state, id, 1);
			if (weighs) civ3::player(rules_state, city->owner)->unit_weights[id] += order_weight;
		}
	}
	if (on_screen_player(city)) civ3::game::the_interface().city_changed();
}

// The order's type and id are locals 4 and 8 below the entry esp. A unit
// that costs population waits for a city larger than its cost, but where the
// city's food runs short, the screen's player agrees (or asks to see the
// city), or an AI's other player makes it; its citizens are taken from the
// owner's race first, then from the others', the city razed where none are
// left. A unit goes to the city's rally point, an air unit rebasing there.
void civ3::City::spawn_unit_if_done(civ3::GameState& rules_state) {
	City* city = this;
	int32_t order_type{}, order_id{};
	read_order(city, order_type, order_id);
	const int32_t id = order_id;
	const int32_t shields = city->shields;
	const int32_t extra = city->order_extra_shields();
	const int32_t cost = cost_of(rules_state, city, unit, id, id);
	if (std::max<int32_t>(extra + shields, 0) < cost) return;
	if (city->population.size <= civ3::scenario::unit_type(rules_state, id)->population_cost) {
		if (city->yields[City::food_surplus] >= 1) return;
		if (civ3::net::is_multiplayer() && human(rules_state, city)) return;
		if (on_screen_player(city)) {
			const int32_t r = civ3::game::the_interface().confirm_population_unit(id, city);
			if (r < 2) {
				if (r == 1) rules_state.zoom_to_city = 1;
				return;
			}
		} else if (!human(rules_state, city)) {
			city->ai_set_production(rules_state, 0);
			return;
		}
	}
	city->status &= ~status_10;
	city->extra_shields = 0;
	city->shields = shields_left(rules_state, city);
	if (human(rules_state, city)) civ3::player(rules_state, city->owner)->unit_weights[id] += done_weight;
	Unit* u = civ3::player(rules_state, city->owner)->spawn_unit(rules_state, id, city->x, city->y, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	if (u) {
		int32_t experience = city->unit_experience(rules_state, civ3::scenario::unit_type(rules_state, id));
		experience = experience < 0 ? 0 : experience > max_experience ? max_experience : experience;
		u->experience = experience;
		if (civ3::scenario::unit_type(rules_state, id)->population_cost > 0) {
			if (city->food < 0) city->food = 0;
			const int32_t pop_cost = civ3::scenario::unit_type(rules_state, id)->population_cost, size = city->population.size;
			const int32_t n = pop_cost < size ? pop_cost : size;
			const auto remove = [&](int32_t count, uint32_t race) {
				return city->remove_population(rules_state, count, static_cast<int32_t>(race), false);
			};
			int32_t removed = remove(n, static_cast<uint32_t>(civ3::player(rules_state, city->owner)->race));
			if (removed < n) {
				for (uint32_t p = 1; p < Player::count; ++p) {
					if (static_cast<int32_t>(p) > rules_state.game.last_player || p == city->owner) continue;
					int32_t& race = civ3::player(rules_state, p)->race;
					const int32_t r = remove(n - removed, static_cast<uint32_t>(race));
					if (r <= 0) continue;
					removed = removed + r;
					u->race = race;
					if (city->population.size == 0)
						civ3::player(rules_state, p)->relations[city->owner][Player::abandoned_cities] += 1;
					if (removed == n) break;
				}
			}
			if (city->population.size == 0) {
				const uint8_t was = city->owner;
				city->raze(rules_state, int32_t{was}, false);
				if (on_screen_player(city) && tile_on_screen(city)) {
					const int32_t x = city->x, y = city->y;
					uint32_t seen = civ3::map::tile_at(rules_state, x, y)->visible[0];
					seen |= map::tile_at(rules_state, x, y)->visible[1];
					seen |= map::tile_at(rules_state, x, y)->visible[2];
					seen |= map::tile_at(rules_state, x, y)->visible_by_recon;
					if (screen_player_sees(rules_state, seen)) civ3::game::the_interface().redraw_map();
				}
				const auto landmass = static_cast<int16_t>(civ3::map::tile_at(rules_state, city->x, city->y)->get_landmass());
				player(rules_state, was)->check_elimination(rules_state, int32_t{landmass}, 0, false);
				return;
			}
		}
		const auto rx = static_cast<int16_t>(city->rally_x), ry = static_cast<int16_t>(city->rally_y);
		if (rx != -1 && ry != -1) {
			bool send = false;
			if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == air) {
				if (u->check_rebase_target(rules_state, int32_t{rx}, int32_t{ry})) {
					// The original traces "CityProd" here, through a function
					// that returns at once (debug_trace).
					u->rebase(rules_state, int32_t{static_cast<int16_t>(city->rally_x)}, int32_t{static_cast<int16_t>(city->rally_y)});
					send = civ3::net::is_multiplayer();
				}
			} else {
				u->set_state(rules_state, static_cast<int32_t>(state_go_to));
				u->goto_x = rx;
				u->goto_y = ry;
				send = civ3::net::is_multiplayer();
			}
			if (send) {
				u->take_turn(rules_state);
				the_mp_object().MpObject::send_unit(u, 0);
			}
		}
	}
	if (!city->next_in_queue(rules_state))
		city->ai_set_production(rules_state, 1);
	if (!on_screen_player(city)) return;
	civ3::game::map_music_next_track(rules_state);
	if ((city->governor & governor_10) == governor_10 || !(rules_state.game.preferences & preference_advisor) || civ3::net::is_multiplayer())
		city_produce_message(city, civ3::scenario::unit_type(rules_state, id)->name.ptr());
	else
		city->show_production_done(rules_state, static_cast<int32_t>(unit), id);
	if (on_screen_player(city) && tile_on_screen(city)) {
		const int32_t x = city->x, y = city->y;
		const uint32_t a = civ3::map::tile_at(rules_state, x, y)->visible[0], b = civ3::map::tile_at(rules_state, x, y)->visible[1];
		const uint32_t d = civ3::map::tile_at(rules_state, x, y)->visible[2], e = civ3::map::tile_at(rules_state, x, y)->visible_by_recon;
		if (screen_player_sees(rules_state, a | b | d | e)) civ3::game::the_interface().redraw_map();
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
void civ3::City::do_production(civ3::GameState& rules_state) {
	City* city = this;

	int32_t id_at_storage{};
	int32_t type_at_storage{};
	int32_t& type_at = type_at_storage, &id_at = id_at_storage;
	if (city->status & status_capitalizing) {
		city->shields = shields_left(rules_state, city);
		if (city->next_in_queue(rules_state)) return;
		if (human(rules_state, city) && (city->governor & governor_10) != governor_10) return;
		city->ai_set_production(rules_state, 1);
		return;
	}
	if (const int32_t net = city->yields[City::shields_net]; net > 0) {
		const int32_t total = city->shields + net;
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
		// gives it unchecked (CityBase::read's first block); treat any other order
		// kind as costing nothing instead of reading unset memory.
		const int32_t type = type_at, id = id_at;
		const int32_t cost = type == improvement || type == unit ? cost_of(rules_state, city, type, id, 0) : 0;
		city->shields = total < cost ? total : cost_now(rules_state, city);
	}
	switch (city->order.type) {
	case City::nothing:
		city->extra_shields = 0;
		city->ai_set_production(rules_state, 0);
		return;
	case improvement: {
		int32_t construction = 0;
		for (int32_t i = 0; i <= city->citizens.last; ++i) {
			Citizen* z{static_cast<Citizen*>(city->citizens.object(i))};
			if (z && z->status == 0) construction = construction + citizen_type(rules_state, z->worker_type)->construction;
		}
		city->extra_shields = city->extra_shields + construction;
		city->add_building_if_done(rules_state);
		return;
	}
	case unit: city->spawn_unit_if_done(rules_state); return;
	default: return;
	}
}

void civ3::City::add_building_if_done(civ3::GameState& rules_state) {
	City* city = this;
	int32_t order_type{}, order_id{};
	read_order(city, order_type, order_id);
	const int32_t b = order_id;
	if ((civ3::scenario::building(rules_state, b)->characteristics & Building::wonder) &&
	    rules_state.game.wonder_built(b)) {
		if (!human(rules_state, city)) {
			city->take_wonder(rules_state);
			read_order(city, order_type, order_id);
			if (order_type != improvement || order_id != b)
				city->do_production(rules_state);
			return;
		}
		city->build_costliest(rules_state);
		if (!on_screen_player(city)) return;
		if (civ3::net::is_multiplayer()) {
			read_order(city, order_type, order_id);
			MpObject* mp = &the_mp_object();
			mp->deferred_popup = mp_pending_lost_wonder;
			mp->deferred_args[0] = order_id;
			mp->deferred_args[1] = order_type;
			mp->deferred_args[2] = b;
			mp->deferred_args[3] = city->id;
			return;
		}
		text_param(0, city->name.ptr());
		link_param(rules_state, 0, b);
		read_order(city, order_type, order_id);
		const int32_t type = order_type, id = order_id;
		if (type == improvement) {
			link_param(rules_state, 1, id);
		} else if (type == unit) {
			char* const name = civ3::scenario::unit_type(rules_state, id)->name.ptr();
			const uint32_t link = static_cast<uint32_t>(civ3::game::the_interface().civilopedia_link(id, static_cast<int32_t>(unit_link_kind)));
			civ3::engine::text_param_link(1, name, static_cast<int32_t>(link));
		}
		civ3::game::Popup popup(civ3::game::PopupKind::own);
		popup.text(::civ3::source_literals::str_wonderchange.ptr(), -1, nullptr, 0);
		if (static_cast<uint32_t>(popup.show()) == 0) rules_state.zoom_to_city = 1;
		popup.end(civ3::game::PopupEnd::destroy);
		return;
	}
	const auto can_build = [&] {
		return static_cast<uint8_t>(civ3::player(rules_state, city->owner)->can_build_improvement(rules_state, b, false)) != 0;
	};
	if (!((!city->has_improvement(rules_state, b, true) && can_build()) ||
	      (human(rules_state, city) && (city->governor & governor_10) != governor_10 && can_build()) ||
	      static_cast<uint8_t>(city->next_in_queue(rules_state)))) {
		city->ai_set_production(rules_state, 0);
		return;
	}
	const int32_t shields = city->shields;
	read_order(city, order_type, order_id);
	const int32_t extra = order_type == improvement ? city->extra_shields : 0;
	const int32_t cost = cost_of(rules_state, city, improvement, b, b);
	if (std::max<int32_t>(shields + extra, 0) < cost) return;
	city->status &= ~status_10;
	city->shields = shields_left(rules_state, city);
	city->extra_shields = 0;
	if (human(rules_state, city)) civ3::player(rules_state, city->owner)->improvement_weights[b] += done_weight;
	city->add_or_remove_improvement(rules_state, b, 1u, 0u);
	if (!city->next_in_queue(rules_state))
		city->ai_set_production(rules_state, 1);
	const uint8_t own = city->owner;
	if (int32_t{own} == civ3::game::the_interface().screen_player()) {
		civ3::game::map_music_next_track(rules_state);
		if ((city->governor & governor_10) == governor_10 || civ3::net::is_multiplayer())
			city_produce_message(city, building_name(rules_state, b));
		else
			city->show_production_done(rules_state, static_cast<int32_t>(improvement), b);
		if (tile_on_screen(city) && screen_player_sees(rules_state, civ3::map::tile_at(rules_state, city->x, city->y)->explored))
			civ3::game::the_interface().redraw_map();
	} else if (civ3::scenario::building(rules_state, b)->characteristics & Building::wonder) {
		civ3::game::Popup popup(civ3::game::PopupKind::shared);
		text_param(0, city->name.ptr());
		char* const adjective = player(rules_state, own)->civ_adjective(rules_state);
		text_param(1, adjective);
		link_param(rules_state, 0, b);
		const uint32_t network = civ3::net::is_multiplayer() ? civ3::game::Popup::not_now : 0u;
		popup.text(::source_literals::str_wonderproduce.ptr(), -1, nullptr, network);
		popup.show();
	} else if (civ3::scenario::building(rules_state, b)->spaceship_part != -1 &&
	           civ3::player(rules_state, civ3::game::the_interface().screen_player())->spy[own]) {
		char* const noun = player(rules_state, own)->civ_noun(rules_state);
		text_param(0, noun);
		text_param(1, building_name(rules_state, b));
		civ3::game::the_interface().notice(::source_literals::str_their_spaceship_part.ptr(), civ3::game::NoticeAction::none);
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
void civ3::City::add_or_remove_improvement(civ3::GameState& rules_state, int32_t b, uint32_t add, uint32_t quiet) {
	City* city = this;
	// A text reader and a surface the original makes in its frame and never
	// uses; their constructors and destructors still run around the rest.
	ZeroFilled<TextReader> unused_reader;
	ZeroFilled<Surface> unused_surface;
	if (add) {
		const int32_t part = civ3::scenario::building(rules_state, b)->spaceship_part;
		if (part != -1) {
			civ3::player(rules_state, city->owner)->spaceship_parts[part] += 1;
			if (!static_cast<uint8_t>(quiet) && on_screen_player(city) && !civ3::net::is_multiplayer())
				civ3::game::the_interface().spaceship_changed(false);
			return;
		}
		if (civ3::scenario::building(rules_state, b)->flags & Building::center_of_empire) {
			City* capital = find_city(&rules_state.city_list, civ3::player(rules_state, city->owner)->capital);
			if (capital && capital->has_improvement(rules_state, b, false))
				capital->add_or_remove_improvement(rules_state, b, 0u, 0u);
			civ3::player(rules_state, city->owner)->set_capital(rules_state, city);
		}
		city->improvements.set(b, true);
		city->improvements_too.set(b, true);
		{
			// The turn's date, a local of the frame that ends here.
			ZeroFilled<Date> date(rules_state, rules_state.game.turn);
			city->buildings.entries[b].year = date->year ? date->year : 1;
			city->buildings.entries[b].civ = city->owner;
			city->buildings.entries[b].culture = 0;
		}
		civ3::player(rules_state, city->owner)->building_counts[b] += 1;
		const int32_t upkeep = city->upkeep;
		city->upkeep = city->improvement_maintenance(rules_state, b) + upkeep;
		city->pollution = civ3::scenario::building(rules_state, b)->pollution + city->pollution;
		if (civ3::scenario::building(rules_state, b)->characteristics & Building::wonder) {
			rules_state.game.set_wonder_city(b, city->id);
			rules_state.game.set_wonder_built(b, 1);
			rules_state.replay.add(rules_state, replay_wonder, city->owner, city->x, city->y, building_name(rules_state, b), 0);
			if (civ3::scenario::building(rules_state, b)->wonder_flags & Building::pays_trade_maintenance)
				civ3::player(rules_state, city->owner)->recompute_maintenance(rules_state);
		}
		if (civ3::scenario::building(rules_state, b)->characteristics & Building::small_wonder)
			civ3::player(rules_state, city->owner)->small_wonder_cities[b] = city->id;
		if (civ3::scenario::building(rules_state, b)->flags & Building::replaces_other_buildings) {
			for (int32_t other = 0; other < rules_state.scenario.building_count; ++other) {
				const auto replaced = [&] {
					Building* o = civ3::scenario::building(rules_state, other);
					return (o->flags & Building::replaces_other_buildings) && other != b &&
					       city->has_improvement(rules_state, other, false) &&
					       !(civ3::scenario::building(rules_state, other)->characteristics & (Building::wonder | Building::small_wonder)) &&
					       !(civ3::scenario::building(rules_state, other)->flags & (Building::center_of_empire | Building::allows_city_level_2 |
					                                       Building::allows_city_level_3));
				};
				if (!replaced()) continue;
				Player* p = civ3::player(rules_state, city->owner);
				const int32_t gold = city->improvement_gold(rules_state, other);
				civ3::player(rules_state, city->owner)->set_treasury(gold + p->gold_rest + p->gold_key);
				if (city->can_take_outside_shields(rules_state, 0)) {
					const int32_t s = city->improvement_shields(rules_state, other);
					if (s > 0) {
						const int32_t v = city->shields + s;
						city->shields = v < cost_now(rules_state, city) ? v : cost_now(rules_state, city);
					}
				}
				city->add_or_remove_improvement(rules_state, other, 0u, 0u);
			}
		}
		const uint32_t kinds = civ3::scenario::building(rules_state, b)->characteristics;
		if ((kinds & (Building::wonder | Building::small_wonder)) && !static_cast<uint8_t>(quiet) && on_screen_player(city)) {
			if (civ3::net::is_multiplayer()) {
				civ3::game::Popup popup(civ3::game::PopupKind::shared);
				text_param(0, building_name(rules_state, b));
				text_param(1, city->name.ptr());
				popup.text(::source_literals::str_mp_wonder_completion.ptr(), static_cast<int32_t>(none), nullptr, civ3::game::Popup::not_now);
				popup.show();
			} else {
				civ3::game::the_interface().wonder_movie(b, city);
			}
		}
		if (civ3::scenario::building(rules_state, b)->characteristics & Building::wonder) {
			if (rules_state.game.flags & rules_wonder_score) {
				const int32_t multiplier = rules_state.game.unknown_340[5];
				int32_t& score = civ3::player(rules_state, city->owner)->victory_points[0];
				score = civ3::scenario::building(rules_state, b)->cost * multiplier + score;
				int32_t& score_too = civ3::player(rules_state, city->owner)->unknown_15b8[0];
				score_too = civ3::scenario::building(rules_state, b)->cost * multiplier + score_too;
			}
			civ3::player(rules_state, city->owner)->wonder_golden_age(rules_state);
		}
		if (civ3::scenario::building(rules_state, b)->wonder_flags & Building::two_free_advances) {
			int32_t last = -1;
			for (int32_t k = 2; k > 0; --k) {
				const int32_t start = civ3::player(rules_state, city->owner)->research;
				int32_t techs = rules_state.scenario.tech_count;
				if (start < 0 || start >= techs || techs <= 0) continue;
				for (int32_t j = 0; j < techs; ++j, techs = rules_state.scenario.tech_count) {
					const int32_t t = (j + start) % techs;
					if (!civ3::player(rules_state, city->owner)->can_research(rules_state, t) || (last != -1 && last == t)) continue;
					last = t;
					// This wonder gives the advance without a civilization source.
					Player* p = civ3::player(rules_state, city->owner);
					p->tech_acquired_pending = 0;
					p->tech_acquired_first_source[0] = 0;
					p->tech_acquired_second_source[0] = 0;
					p->acquired_tech = -1;
					if (civ3::net::is_multiplayer())
						the_mp_object().MpObject::unlock_technology(city->owner, t, 0, quiet, 1);
					else
						civ3::player(rules_state, city->owner)->unlock_technology(rules_state, t, 0, quiet, 1);
					break;
				}
			}
		}
	} else {
		city->improvements.set(b, false);
		int16_t& count = civ3::player(rules_state, city->owner)->building_counts[b];
		if (count > 0) count -= 1;
		const int32_t upkeep = city->upkeep;
		city->upkeep = upkeep - city->improvement_maintenance(rules_state, b);
		city->pollution = city->pollution - civ3::scenario::building(rules_state, b)->pollution;
		if (civ3::scenario::building(rules_state, b)->characteristics & Building::wonder)
			rules_state.game.set_wonder_city(b, static_cast<int32_t>(none));
		if (civ3::scenario::building(rules_state, b)->characteristics & Building::small_wonder)
			civ3::player(rules_state, city->owner)->small_wonder_cities[b] = -1;
		if (civ3::scenario::building(rules_state, b)->wonder_flags & Building::pays_trade_maintenance)
			civ3::player(rules_state, city->owner)->recompute_maintenance(rules_state);
	}

	Building* bldg = civ3::scenario::building(rules_state, b);
	if ((bldg->flags & (Building::allows_water_trade | Building::allows_air_trade)) ||
	    (bldg->wonder_flags & Building::safe_sea_travel))
		rules_state.trade_net.recompute_city_connections(rules_state, 0);
	if (civ3::scenario::building(rules_state, b)->gain_in_every_city != -1 || civ3::scenario::building(rules_state, b)->gain_on_continent != -1) {
		civ3::player(rules_state, city->owner)->recompute_auto_improvements(rules_state);
		civ3::player(rules_state, city->owner)->recompute_maintenance(rules_state);
		civ3::player(rules_state, city->owner)->recompute_gains(rules_state);
	}
	if ((civ3::scenario::building(rules_state, b)->flags & Building::center_of_empire) ||
	    (civ3::scenario::building(rules_state, b)->small_wonder_flags & Building::reduces_corruption))
		civ3::player(rules_state, city->owner)->recompute_economy(rules_state);
	if ((civ3::scenario::building(rules_state, b)->flags & Building::water_yields) || (civ3::scenario::building(rules_state, b)->wonder_flags & Building::trade_in_tiles)) {
		sum_tiles(rules_state, city, true);
		recompute_food(rules_state, city, false);
	}
	recompute_food(rules_state, city, true);
	if (civ3::scenario::building(rules_state, b)->culture > 0) {
		city->culture_income = 0;
		for (int32_t other = 0; other < rules_state.scenario.building_count; ++other) {
			if (!city->has_improvement(rules_state, other, true)) continue;
			const int32_t tech = civ3::scenario::building(rules_state, other)->obsolete_by;
			if (tech >= 0 && civ3::player(rules_state, city->owner)->has_tech(rules_state, tech) &&
			    !(civ3::scenario::building(rules_state, other)->characteristics & Building::wonder))
				continue;
			const int32_t income = city->culture_income;
			const int32_t points = (&civ3::player(rules_state, city->owner)->culture)->building_points(rules_state, other, city);
			const int32_t sum = points + income;
			city->culture_income = sum <= 0 ? 0 : sum;
		}
	}
}

// The new citizen's id is a local 0x20 below the entry esp, and
// neighbor_offset's offsets below it; each citizen of `race` (the owner's
// for -1) joins the list, and the city's yields and happiness are
// recomputed, as recompute_yields_and_happiness does but for its tests of
// the tiles and its count of the citizens who do not eat.
void civ3::City::add_population(civ3::GameState& rules_state, int32_t count, int32_t race) {
	City* city = this;
	for (int32_t i = 0; i < count; ++i) {
		if (city->population.size >= largest_size) return;
		int32_t z_storage{};
		Citizen* z = city->citizens.add(&z_storage);
		if (!z) continue;
		const int32_t nationality = race == -1 ? civ3::player(rules_state, city->owner)->race : race;
		z->init(rules_state, z_storage, city->id, nationality);
		const int32_t size = city->population.size;
		city->population.size = size + 1 >= INT32_MAX ? INT32_MAX : size + 1;
		sum_tiles(rules_state, city, false);
		recompute_food(rules_state, city, false);
		city->assign_citizens(rules_state, 0);
	}
}


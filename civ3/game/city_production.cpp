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
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

int32_t building_count(const Cpu& c) { return civ3::the_scenario(c).building_count(); }
Building building(const Cpu& c, int32_t b) {
	return civ3::the_scenario(c).buildings()[u32(b)];
}
UnitType unit_type(const Cpu& c, int32_t t) {
	return civ3::the_scenario(c).unit_types()[u32(t)];
}
civ3::biq::Citizen citizen_type(const Cpu& c, int32_t t) {
	return civ3::the_scenario(c).citizens()[u32(t)];
}
uint32_t building_name(const Cpu& c, int32_t b) { return building(c, b).name().addr; }

Player owner(const Cpu& c, const City& city) { return civ3::player(c, city.owner()); }
// Whether a person plays the owner.
bool human(const Cpu& c, const City& city) {
	return (civ3::the_game(c).human_players() & 1u << (u32(civ3::player(c, city.owner()).id()) & 31)) != 0;
}
bool on_screen_player(const Cpu& c, const City& city) {
	return int32_t{city.owner()} == civ3::the_main_screen(c).screen_player();
}
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }

// The order's type and id, through the city's getter into the locals at
// `type` and `id`.
void read_order(Cpu& c, uint32_t depth, const City& city, civ3::Local<int32_t> type, civ3::Local<int32_t> id) {
	civ3::direct_at<civ3::cities::get_order>(c, depth, city, type.ptr(), id.ptr());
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
		return civ3::direct_at<civ3::players::improvement_cost>(c, depth,
			civ3::Player(c, owner(c, city).addr), id, false);
	case unit:
		return civ3::direct_at<civ3::players::unit_cost>(c, depth,
			civ3::Player(c, owner(c, city).addr), id, false);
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
	const int32_t screen = civ3::the_main_screen(c).screen_player();
	const int32_t id = civ3::player(c, screen).id();
	return (bits & 1u << (u32(id) & 31)) != 0;
}
bool tile_on_screen(Cpu& c, uint32_t depth, const City& city) {
	return civ3::direct_at<civ3::ui::main_screen_tile_on_screen>(c, depth,
		civ3::the_main_screen(c), city.x(), city.y(), 0, 0) != 0;
}
void text_param(Cpu& c, uint32_t depth, uint32_t index, uint32_t text) {
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, index, text, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
}
void city_produce_message(Cpu& c, uint32_t depth, const City& city, uint32_t name) {
	text_param(c, depth, 0, city.name().addr);
	text_param(c, depth, 1, name);
	civ3::direct_at<civ3::ui::main_screen_map_message>(c, depth, civ3::the_main_screen(c),
		city.x(), city.y(), ::source_literals::str_cityproduce.ptr().addr, 1);
}
// A building's or a unit type's text with its Civilopedia link.
void link_param(Cpu& c, uint32_t depth, uint32_t index, int32_t b) {
	const uint32_t name = building_name(c, b);
	const uint32_t kind = civ3::direct_at<civ3::biq::building::civilopedia_kind>(c, depth, u32(b));
	const uint32_t link = static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, depth,
		civ3::net::screens::civilopedia(c), b, static_cast<int32_t>(kind)));
	civ3::direct_at<civ3::engine::text_param_link>(c, depth, index, name, static_cast<int32_t>(link));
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
			const Citizen z{c, city.citizens().object(i)};
			if (z && z.status() != 0) ++resisting;
		}
		city.yields()[City::food_eaten] =
			times(minus(size, resisting), civ3::the_scenario(c).rules().food_per_citizen());
	} else {
		const int32_t size = city.population().size();
		const int32_t food = civ3::the_scenario(c).rules().food_per_citizen();
		const int32_t resisting =
			civ3::direct_at<civ3::cities::resisting_citizens>(c, depth,
				civ3::City(c, city.addr), static_cast<int32_t>(none));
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
void sum_tiles(Cpu& c, uint32_t depth, const City& city, const civ3::Frame& frame, const uint32_t (&at)[3][2],
               bool own_by_call) {
	for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
	const auto place = [&](int32_t n, uint32_t which, int32_t& x, int32_t& y) {
		const auto dx = frame.local<int32_t>(at[which][0]), dy = frame.local<int32_t>(at[which][1]);
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, dx.ptr(), dy.ptr());
		const Map map = civ3::the_map(c);
		x = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(city.x(), dx));
		y = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(city.y(), dy));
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
	const Frame frame(c);
	int32_t production = city.yields()[City::shields_net];
	if (production <= 0) return 9999;
	int32_t cost = id;
	if (type == City::nothing) {
		cost = 0;
	} else if (type == improvement) {
		cost = cost_of(c, depth, city, type, id, id);
		read_order(c, depth, city, frame.local<int32_t>(4), frame.local<int32_t>(8));
		int32_t construction = 0;
		if (frame.local<int32_t>(4) == improvement) {
			for (int32_t i = 0; i <= city.citizens().last(); ++i) {
				const Citizen z{c, city.citizens().object(i)};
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
	const Frame frame(c);
	const bool asked = static_cast<uint8_t>(ask) != 0;
	if (type != city.order().type() || id != city.order().id()) {
		if (on_screen_player(c, city) && asked && !multiplayer(c, depth) &&
		    !static_cast<uint8_t>(civ3::direct_at<civ3::cities::confirm_production_switch>(c, depth,
				civ3::City(c, city.addr), type, id)))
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
			read_order(c, depth, city, frame.local<int32_t>(0x10), frame.arg<int32_t>(1));
			const int32_t cost = cost_of(c, depth, city, frame.local<int32_t>(0x10),
			                             frame.arg<int32_t>(1), static_cast<int32_t>(ask));
			if (shields > cost) {
				read_order(c, depth, city, frame.local<int32_t>(0xc), frame.arg<int32_t>(1));
				const int32_t cap = cost_of(c, depth, city, frame.local<int32_t>(0xc),
				                            frame.arg<int32_t>(1), static_cast<int32_t>(ask));
				city.shields() = cap < cost_now(c, depth, city) ? cap : cost_now(c, depth, city);
			}
		}
		if (civ3::player(c, city.owner()).mobilized() == 1) {
			for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
			civ3::direct_at<civ3::cities::add_or_remove_tile_yield>(c, depth, civ3::City(c, city.addr), 0, true);
			for (int32_t n = 1; n < area_tiles; ++n)
				if (civ3::direct_at<civ3::cities::tile_in_area>(c, depth,
					civ3::City(c, city.addr), n))
					(civ3::direct_at<civ3::cities::add_or_remove_tile_yield>(c, depth, civ3::City(c, city.addr), n,
						true), civ3::previous_result(c));
			civ3::direct_at<civ3::cities::recompute_food_and_yields>(c, depth, civ3::City(c, city.addr));
			city.assign_citizens_at(c, depth, 0);
		}
		if ((type == improvement && capitalization(c, id)) || (old_type == improvement && capitalization(c, old_id))) {
			civ3::direct_at<civ3::cities::update_food_consumption>(c, depth, civ3::City(c, city.addr));
			direct_at<recompute_production>(c, depth, city);
			direct_at<recompute_commerce>(c, depth, city);
			direct_at<recompute_happiness>(c, depth, city);
		}
		const bool weighs = asked && human(c, city);
		if (old_type == improvement) {
			civ3::player(c, city.owner()).improvements_ordered()[u32(old_id)] -= 1;
			if (weighs) civ3::player(c, city.owner()).improvement_weights()[u32(old_id)] -= unorder_weight;
		} else if (old_type == unit) {
			civ3::player(c, city.owner()).units_ordered()[u32(old_id)] -= 1;
			civ3::direct_at<civ3::players::remove_unit_strategies>(c, depth, civ3::Player(c, owner(c, city).addr),
				old_id, 1);
			if (weighs) civ3::player(c, city.owner()).unit_weights()[u32(old_id)] -= unorder_weight;
		}
		if (type == improvement) {
			civ3::player(c, city.owner()).improvements_ordered()[u32(id)] += 1;
			if (weighs) civ3::player(c, city.owner()).improvement_weights()[u32(id)] += order_weight;
			city.rally_x() = -1;
			city.rally_y() = -1;
			if (building(c, id).characteristics() & Building::wonder)
				(civ3::direct_at<civ3::ui::main_screen_wonder_started>(c, depth,
					civ3::the_main_screen(c), static_cast<int32_t>(city.owner()), id), civ3::previous_result(c));
		} else if (type == unit) {
			civ3::player(c, city.owner()).units_ordered()[u32(id)] += 1;
			civ3::direct_at<civ3::players::add_unit_strategies>(c, depth, civ3::Player(c, owner(c, city).addr), id,
				1);
			if (weighs) civ3::player(c, city.owner()).unit_weights()[u32(id)] += order_weight;
		}
	}
	if (on_screen_player(c, city) && civ3::city_form_open(c))
		(civ3::direct_at<civ3::ui::city_form_refresh>(c, depth, civ3::the_city_form(c)), civ3::previous_result(c));
}

// The order's type and id are locals 4 and 8 below the entry esp. A unit
// that costs population waits for a city larger than its cost, but where the
// city's food runs short, the screen's player agrees (or asks to see the
// city), or an AI's other player makes it; its citizens are taken from the
// owner's race first, then from the others', the city razed where none are
// left. A unit goes to the city's rally point, an air unit rebasing there.
void spawn_unit_if_done(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 8;
	const Frame frame(c);
	read_order(c, depth, city, frame.local<int32_t>(4), frame.local<int32_t>(8));
	const int32_t id = frame.local<int32_t>(8);
	const int32_t shields = city.shields();
	const int32_t extra = direct_at<order_extra_shields>(c, depth, city);
	const int32_t cost = cost_of(c, depth, city, unit, id, id);
	if (at_least_0(plus(extra, shields)) < cost) return;
	if (city.population().size() <= unit_type(c, id).population_cost()) {
		if (city.yields()[City::food_surplus] >= 1) return;
		if (multiplayer(c, depth) && human(c, city)) return;
		if (on_screen_player(c, city)) {
			const int32_t r = civ3::direct_at<civ3::ui::main_screen_confirm_population_unit>(c,
				depth, civ3::the_main_screen(c), id, city.addr);
			if (r < 2) {
				if (r == 1) civ3::zoom_to_city(c) = 1;
				return;
			}
		} else if (!human(c, city)) {
			city.ai_set_production_at(c, depth, 0);
			return;
		}
	}
	city.status() &= ~status_10;
	city.extra_shields() = 0;
	city.shields() = shields_left(c, depth, city);
	if (human(c, city)) civ3::player(c, city.owner()).unit_weights()[u32(id)] += done_weight;
	const Unit u{c, civ3::direct_at<civ3::players::spawn_unit>(c, depth, civ3::Player(c, owner(c, city).addr),
		id, city.x(), city.y(), static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0,
		static_cast<int32_t>(none)).addr};
	if (u) {
		int32_t experience = civ3::direct_at<civ3::cities::unit_experience>(c, depth,
			civ3::City(c, city.addr), unit_type(c, id).addr);
		experience = experience < 0 ? 0 : experience > max_experience ? max_experience : experience;
		u.experience() = experience;
		if (unit_type(c, id).population_cost() > 0) {
			if (city.food() < 0) city.food() = 0;
			const int32_t pop_cost = unit_type(c, id).population_cost(), size = city.population().size();
			const int32_t n = pop_cost < size ? pop_cost : size;
			const auto remove = [&](int32_t count, uint32_t race) {
				return direct_at<remove_population>(c, depth, city, count, static_cast<int32_t>(race), false);
			};
			int32_t removed = remove(n, u32(civ3::player(c, city.owner()).race()));
			if (removed < n) {
				for (uint32_t p = 1; p < Player::count; ++p) {
					if (static_cast<int32_t>(p) > the_game(c).last_player() || p == city.owner()) continue;
					const Field<int32_t> race = civ3::player(c, p).race();
					const int32_t r = remove(minus(n, removed), u32(race));
					if (r <= 0) continue;
					removed = plus(removed, r);
					u.race() = race;
					if (city.population().size() == 0)
						civ3::player(c, p).relations()[u32(city.owner())][Player::abandoned_cities] += 1;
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
					if (screen_player_sees(c, seen)) civ3::the_animator(c).map_redraw() = 1;
				}
				const auto landmass = static_cast<int16_t>(::civ3::Tile(c, tile_there(c, depth, city.x(), city.y()).addr).get_landmass(c));
				direct_at<players::check_elimination>(c, depth, player(c, was), int32_t{landmass}, 0, false);
				return;
			}
		}
		const auto rx = static_cast<int16_t>(city.rally_x().get()), ry = static_cast<int16_t>(city.rally_y().get());
		if (rx != -1 && ry != -1) {
			bool send = false;
			if (unit_type(c, u.type()).unit_class() == air) {
				if (civ3::direct_at<civ3::units::check_rebase_target>(c, depth,
					civ3::Unit(c, u.addr), int32_t{rx}, int32_t{ry})) {
					// The original traces "CityProd" here, through a function
					// that returns at once (debug_trace).
					civ3::direct_at<civ3::units::rebase>(c, depth, civ3::Unit(c, u.addr),
						int32_t{static_cast<int16_t>(city.rally_x().get())},
						int32_t{static_cast<int16_t>(city.rally_y().get())});
					send = multiplayer(c, depth);
				}
			} else {
				civ3::direct_at<civ3::units::set_state>(c, depth, civ3::Unit(c, u.addr),
					static_cast<int32_t>(state_go_to));
				u.goto_x() = rx;
				u.goto_y() = ry;
				send = multiplayer(c, depth);
			}
			if (send) {
				u.take_turn_at(c, depth);
				direct_at<net::send_unit>(c, depth, the_mp_object(c), u, 0);
			}
		}
	}
	if (!civ3::direct_at<civ3::cities::next_in_queue>(c, depth, civ3::City(c, city.addr)))
		city.ai_set_production_at(c, depth, 1);
	if (!on_screen_player(c, city)) return;
	civ3::direct_at<civ3::game::advisor_close>(c, depth);
	if ((city.governor() & governor_10) == governor_10 || !(the_game(c).preferences() & preference_advisor) || multiplayer(c, depth))
		city_produce_message(c, depth, city, unit_type(c, id).name().addr);
	else
		civ3::direct_at<civ3::cities::show_production_done>(c, depth, civ3::City(c, city.addr),
			static_cast<int32_t>(unit), id);
	if (on_screen_player(c, city) && tile_on_screen(c, depth, city)) {
		const int32_t x = city.x(), y = city.y();
		const uint32_t a = tile_there(c, depth, x, y).visible()[0], b = tile_there(c, depth, x, y).visible()[1];
		const uint32_t d = tile_there(c, depth, x, y).visible()[2], e = tile_there(c, depth, x, y).visible_by_recon();
		if (screen_player_sees(c, a | b | d | e)) civ3::the_animator(c).map_redraw() = 1;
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
	const Frame frame(c);
	const auto type_at = frame.local<int32_t>(8), id_at = frame.local<int32_t>(0xc);
	if (city.status() & status_capitalizing) {
		city.shields() = shields_left(c, depth, city);
		if (civ3::direct_at<civ3::cities::next_in_queue>(c, depth, civ3::City(c, city.addr))) return;
		if (human(c, city) && (city.governor() & governor_10) != governor_10) return;
		city.ai_set_production_at(c, depth, 1);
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
		const int32_t type = type_at, id = id_at;
		const int32_t cost = type == improvement || type == unit ? cost_of(c, depth, city, type, id, 0) : 0;
		city.shields() = total < cost ? total : cost_now(c, depth, city);
	}
	switch (city.order().type()) {
	case City::nothing:
		city.extra_shields() = 0;
		city.ai_set_production_at(c, depth, 0);
		return;
	case improvement: {
		int32_t construction = 0;
		for (int32_t i = 0; i <= city.citizens().last(); ++i) {
			const Citizen z{c, city.citizens().object(i)};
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
	const Frame frame(c);
	read_order(c, depth, city, frame.local<int32_t>(0x26cc), frame.local<int32_t>(0x26d0));
	const int32_t b = frame.local<int32_t>(0x26d0);
	if ((building(c, b).characteristics() & Building::wonder) &&
	    civ3::direct_at<civ3::game::wonder_built>(c, depth, civ3::the_game(c), b)) {
		if (!human(c, city)) {
			city.take_wonder_at(c, depth);
			read_order(c, depth, city, frame.local<int32_t>(0x26cc), frame.local<int32_t>(0x26d0));
			if (frame.local<int32_t>(0x26cc) != improvement || frame.local<int32_t>(0x26d0) != b)
				direct_at<do_production>(c, depth, city);
			return;
		}
		city.build_costliest_at(c, depth);
		if (!on_screen_player(c, city)) return;
		if (multiplayer(c, depth)) {
			read_order(c, depth, city, frame.local<int32_t>(0x26d4), frame.local<int32_t>(0x26d8));
			const MpObject mp = the_mp_object(c);
			mp.deferred_popup() = mp_pending_lost_wonder;
			mp.deferred_args()[0] = frame.local<int32_t>(0x26d8);
			mp.deferred_args()[1] = frame.local<int32_t>(0x26d4);
			mp.deferred_args()[2] = b;
			mp.deferred_args()[3] = city.id();
			return;
		}
		text_param(c, depth, 0, city.name().addr);
		link_param(c, depth, 0, b);
		read_order(c, depth, city, frame.local<int32_t>(0x26d4), frame.local<int32_t>(0x26d8));
		const int32_t type = frame.local<int32_t>(0x26d4), id = frame.local<int32_t>(0x26d8);
		if (type == improvement) {
			link_param(c, depth, 1, id);
		} else if (type == unit) {
			const uint32_t name = unit_type(c, id).name().addr;
			const uint32_t link = static_cast<uint32_t>(civ3::direct_at<civ3::ui::civilopedia_link>(c, depth,
				civ3::net::screens::civilopedia(c), id, static_cast<int32_t>(unit_link_kind)));
			civ3::direct_at<civ3::engine::text_param_link>(c, depth, 1, name, static_cast<int32_t>(link));
		}
		const GamePopup popup = frame.local<GamePopup>(0x26c0);
		civ3::ui::construct_game_popup(c, depth, popup);
		popup.popup().set_script_text_at(c, depth, gaddr<const char>(script_path(c).addr),
		                                 ::civ3::source_literals::str_wonderchange.ptr(), -1, 0, 0, 0);
		if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, popup.popup(), 0, 0)) == 0) civ3::zoom_to_city(c) = 1;
		civ3::ui::destroy_game_popup(c, depth, popup);
		return;
	}
	const auto can_build = [&] {
		return static_cast<uint8_t>(civ3::direct_at<civ3::players::can_build_improvement>(c, depth,
			civ3::Player(c, owner(c, city).addr), b, false)) != 0;
	};
	if (!((!direct_at<has_improvement>(c, depth, city, b, true) && can_build()) ||
	      (human(c, city) && (city.governor() & governor_10) != governor_10 && can_build()) ||
	      static_cast<uint8_t>(civ3::direct_at<civ3::cities::next_in_queue>(c, depth, civ3::City(c, city.addr))))) {
		city.ai_set_production_at(c, depth, 0);
		return;
	}
	const int32_t shields = city.shields();
	read_order(c, depth, city, frame.local<int32_t>(0x26c4), frame.local<int32_t>(0x26c8));
	const int32_t extra = frame.local<int32_t>(0x26c4) == improvement ? city.extra_shields().get() : 0;
	const int32_t cost = cost_of(c, depth, city, improvement, b, b);
	if (at_least_0(plus(shields, extra)) < cost) return;
	city.status() &= ~status_10;
	city.shields() = shields_left(c, depth, city);
	city.extra_shields() = 0;
	if (human(c, city)) civ3::player(c, city.owner()).improvement_weights()[u32(b)] += done_weight;
	direct_at<add_or_remove_improvement>(c, depth, city, b, 1u, 0u);
	if (!civ3::direct_at<civ3::cities::next_in_queue>(c, depth, civ3::City(c, city.addr)))
		city.ai_set_production_at(c, depth, 1);
	const uint8_t own = city.owner();
	if (int32_t{own} == civ3::the_main_screen(c).screen_player()) {
		civ3::direct_at<civ3::game::advisor_close>(c, depth);
		if ((city.governor() & governor_10) == governor_10 || multiplayer(c, depth))
			city_produce_message(c, depth, city, building_name(c, b));
		else
			civ3::direct_at<civ3::cities::show_production_done>(c, depth, civ3::City(c, city.addr),
				static_cast<int32_t>(improvement), b);
		if (tile_on_screen(c, depth, city) && screen_player_sees(c, tile_there(c, depth, city.x(), city.y()).explored()))
			civ3::the_animator(c).map_redraw() = 1;
	} else if (building(c, b).characteristics() & Building::wonder) {
		const uint32_t popup = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
		text_param(c, depth, 0, city.name().addr);
		const uint32_t adjective = direct_at<civ3::players::civ_adjective>(c, depth + 8, player(c, own)).addr;
		text_param(c, depth, 1, adjective);
		link_param(c, depth, 0, b);
		const uint32_t network = multiplayer(c, depth) ? civ3::Popup::not_now : 0u;
		civ3::Popup(c, popup).set_script_text_at(c, depth, civ3::gaddr<const char>(civ3::script_path(c).addr), ::source_literals::str_wonderproduce.ptr(), -1, 0, network, 0);
		civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
	} else if (building(c, b).spaceship_part() != -1 &&
	           civ3::player(c, civ3::the_main_screen(c).screen_player()).spy()[own]) {
		const uint32_t noun = direct_at<civ3::players::civ_noun>(c, depth + 8, player(c, own)).addr;
		text_param(c, depth, 0, noun);
		text_param(c, depth, 1, building_name(c, b));
		civ3::direct_at<civ3::ui::main_gui_show_notice>(c, depth, civ3::the_main_gui(c),
			::source_literals::str_their_spaceship_part.ptr().addr, civ3::NoticeAction{});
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
	const Frame frame(c);
	const TextReader reader = frame.local<TextReader>(0x4e0);
	const Surface surface = frame.local<Surface>(0x2c4);
	const Date date = frame.local<Date>(0x550);
	civ3::direct_at<civ3::engine::text_reader_construct>(c, depth, reader);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::ui::get_popup_form>(c, depth);
	const auto end = [&] {
		civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
		reader.vtable() = CIV3_VTABLE(text_reader_vtable);
		civ3::direct_at<civ3::engine::text_reader_base_destruct>(c, depth, reader);
	};
	if (add) {
		const int32_t part = building(c, b).spaceship_part();
		if (part != -1) {
			civ3::player(c, city.owner()).spaceship_parts()[u32(part)] += 1;
			if (!static_cast<uint8_t>(quiet) && on_screen_player(c, city) && !multiplayer(c, depth))
				(civ3::direct_at<civ3::ui::spaceship_screen_update>(c, depth,
					civ3::net::screens::spaceship_screen(c), false), civ3::previous_result(c));
			end();
			return;
		}
		if (building(c, b).flags() & Building::center_of_empire) {
			const City capital = find_city(the_city_list(c), civ3::player(c, city.owner()).capital());
			if (capital && direct_at<has_improvement>(c, depth, capital, b, false))
				direct_at<add_or_remove_improvement>(c, depth, capital, b, 0u, 0u);
			direct_at<players::set_capital>(c, depth, owner(c, city), city);
		}
		direct_at<bitmap::set>(c, depth, city.improvements(), b, true);
		direct_at<bitmap::set>(c, depth, city.improvements_too(), b, true);
		direct_at<game::date_construct_turn>(c, depth, date, the_game(c).turn());
		const int32_t year = date.year() ? date.year().get() : 1;
		city.buildings().entries()[u32(b)].year() = year;
		city.buildings().entries()[u32(b)].civ() = city.owner();
		city.buildings().entries()[u32(b)].culture() = 0;
		civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, date.io());
		civ3::player(c, city.owner()).building_counts()[u32(b)] += 1;
		const int32_t upkeep = city.upkeep();
		city.upkeep() = plus(direct_at<improvement_maintenance>(c, depth, city, b), upkeep);
		city.pollution() = plus(building(c, b).pollution(), city.pollution());
		if (building(c, b).characteristics() & Building::wonder) {
			civ3::direct_at<civ3::game::set_wonder_city>(c, depth, civ3::the_game(c), b, city.id());
			civ3::direct_at<civ3::game::set_wonder_built>(c, depth, civ3::the_game(c), b, 1);
			direct_at<replay::add>(c, depth, the_replay(c), replay_wonder, city.owner(),
	                                       city.x(), city.y(), building_name(c, b), 0);
			if (building(c, b).wonder_flags() & Building::pays_trade_maintenance)
				direct_at<players::recompute_maintenance>(c, depth, owner(c, city));
		}
		if (building(c, b).characteristics() & Building::small_wonder)
			civ3::player(c, city.owner()).small_wonder_cities()[u32(b)] = city.id();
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
				const int32_t gold = civ3::direct_at<civ3::cities::improvement_gold>(c, depth,
					civ3::City(c, city.addr), other);
				direct_at<players::set_treasury>(c, depth, owner(c, city), plus(plus(gold, p.gold_rest()), p.gold_key()));
				if (civ3::direct_at<civ3::cities::can_take_outside_shields>(c, depth,
					civ3::City(c, city.addr), 0)) {
					const int32_t s = civ3::direct_at<civ3::cities::improvement_shields>(c,
						depth, civ3::City(c, city.addr), other);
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
				const uint32_t popup = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
				text_param(c, depth, 0, building_name(c, b));
				text_param(c, depth, 1, city.name().addr);
				civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, civ3::Popup(c, popup),
					civ3::script_path(c).addr, ::source_literals::str_mp_wonder_completion.ptr().addr,
					static_cast<int32_t>(none), 0, civ3::Popup::not_now, 0);
				civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
			} else {
				civ3::direct_at<civ3::cities::wonder_movie_play>(c, depth, the_wonder_splash(c), b,
					civ3::City(c, city.addr));
			}
		}
		if (building(c, b).characteristics() & Building::wonder) {
			if (the_game(c).flags() & rules_wonder_score) {
				const int32_t multiplier = the_game(c).unknown_340()[5];
				Field<int32_t> score = civ3::player(c, city.owner()).victory_points()[0];
				score = plus(times(building(c, b).cost(), multiplier), score);
				Field<int32_t> score_too = civ3::player(c, city.owner()).unknown_15b8()[0];
				score_too = plus(times(building(c, b).cost(), multiplier), score_too);
			}
			direct_at<players::wonder_golden_age>(c, depth, owner(c, city));
		}
		if (building(c, b).wonder_flags() & Building::two_free_advances) {
			int32_t last = -1;
			for (int32_t k = 2; k > 0; --k) {
				const int32_t start = civ3::player(c, city.owner()).research();
				int32_t techs = civ3::the_scenario(c).tech_count();
				if (start < 0 || start >= techs || techs <= 0) continue;
				for (int32_t j = 0; j < techs; ++j, techs = civ3::the_scenario(c).tech_count()) {
					const int32_t t = plus(j, start) % techs;
					if (!direct_at<players::can_research>(c, depth, owner(c, city), t) || (last != -1 && last == t)) continue;
					last = t;
					// This wonder gives the advance without a civilization source.
					const Player p = owner(c, city);
					p.tech_acquired_pending() = 0;
					p.tech_acquired_first_source().bytes()[0] = 0;
					p.tech_acquired_second_source().bytes()[0] = 0;
					p.acquired_tech() = -1;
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
		Field<int16_t> count = civ3::player(c, city.owner()).building_counts()[u32(b)];
		if (count > 0) count -= 1;
		const int32_t upkeep = city.upkeep();
		city.upkeep() = minus(upkeep, direct_at<improvement_maintenance>(c, depth, city, b));
		city.pollution() = minus(city.pollution(), building(c, b).pollution());
		if (building(c, b).characteristics() & Building::wonder)
			(civ3::direct_at<civ3::game::set_wonder_city>(c, depth, civ3::the_game(c), b,
				static_cast<int32_t>(none)), civ3::previous_result(c));
		if (building(c, b).characteristics() & Building::small_wonder)
			civ3::player(c, city.owner()).small_wonder_cities()[u32(b)] = -1;
		if (building(c, b).wonder_flags() & Building::pays_trade_maintenance)
			direct_at<players::recompute_maintenance>(c, depth, owner(c, city));
	}

	const Building bldg = building(c, b);
	if ((bldg.flags() & (Building::allows_water_trade | Building::allows_air_trade)) ||
	    (bldg.wonder_flags() & Building::safe_sea_travel))
		(civ3::direct_at<civ3::trade_net::recompute_city_connections>(c, depth,
			civ3::the_trade_net(c), 0), civ3::previous_result(c));
	if (building(c, b).gain_in_every_city() != -1 || building(c, b).gain_on_continent() != -1) {
		direct_at<players::recompute_auto_improvements>(c, depth, owner(c, city));
		direct_at<players::recompute_maintenance>(c, depth, owner(c, city));
		direct_at<players::recompute_gains>(c, depth, owner(c, city));
	}
	if ((building(c, b).flags() & Building::center_of_empire) ||
	    (building(c, b).small_wonder_flags() & Building::reduces_corruption))
		direct_at<players::recompute_economy>(c, depth, owner(c, city));
	if ((building(c, b).flags() & Building::water_yields) || (building(c, b).wonder_flags() & Building::trade_in_tiles)) {
		static constexpr uint32_t at[3][2] = {{0x56c, 0x55c}, {0x56c, 0x55c}, {0x558, 0x568}};
		sum_tiles(c, depth, city, frame, at, true);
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
			const int32_t points = civ3::direct_at<civ3::culture::building_points>(c, depth,
				civ3::player(c, city.owner()).culture(), other,
				civ3::City(c, city.addr));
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
	const Frame frame(c);
	for (int32_t i = 0; i < count; ++i) {
		if (city.population().size() >= largest_size) return;
		const uint32_t z = civ3::direct_at<civ3::citizens::add_to>(c, depth, civ3::IdList(c, city.citizens().addr),
			frame.local<int32_t>(0x20).ptr()).addr;
		if (!z) continue;
		const int32_t nationality = race == -1 ? civ3::player(c, city.owner()).race().get() : race;
		civ3::direct_at<civ3::citizens::init>(c, depth, civ3::Citizen(c, z), frame.local<int32_t>(0x20),
			city.id(), nationality);
		const int32_t size = city.population().size();
		city.population().size() = plus(size, 1) >= INT32_MAX ? INT32_MAX : plus(size, 1);
		static constexpr uint32_t at[3][2] = {{0x1c, 0x18}, {0x14, 0x10}, {0xc, 8}};
		sum_tiles(c, depth, city, frame, at, false);
		recompute_food(c, depth, city, false);
		city.assign_citizens_at(c, depth, 0);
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

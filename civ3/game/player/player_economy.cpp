// A player's money (civ3/include/civ3/game/player.h): the treasury, its
// cities' income, the units' and improvements' maintenance, the rates under a
// government's cap, and the net of a turn that the low-treasury warning
// takes.
//
// The treasury is two fields whose sum is the gold, split anew at each
// change by timeGetTime, which the original calls at each split.

#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "platform/timer.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_nosupport, "NOSUPPORT");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Player;
using civ3::Unit;
constexpr uint32_t none = 0xFFFFFFFFu;
// The splits of the treasury: of a positive treasury, by its own size, of
// none, by this.
constexpr uint32_t split_none = 0xd431;
constexpr int32_t split_offset = 0x3039, split_none_offset = 0x8235;
// The wonders' interest on the treasury: one in 20 of the gold for each, at
// most 50.
constexpr uint32_t treasury_interest = 8;
constexpr int32_t interest_divisor = 20, interest_cap = 50;
// The commerce of a city's science and gold (city.h's net_commerce).
constexpr int32_t science = 1, gold_kind = 2;
// A city's order of an improvement, and the status bit that says it builds
// capitalization (as city_set_production sets it).
constexpr int32_t order_improvement = 1;
constexpr uint32_t status_capitalizing = 0x20;
// The rates' sum, in tenths.
constexpr int32_t rates_total = 10;

civ3::biq::Difficulty* difficulty(civ3::GameState& rules_state, int32_t d) {
	return &rules_state.scenario.difficulties[d];
}

// The city in the list's slot i, as the original inlines the lookup.
bool owns(Player* p, City* city) { return city && int32_t{city->owner} == p->id; }

// Each of its cities, the list's last slot read anew after each.
template <class F> void each_city(civ3::GameState& rules_state, Player* p, F f) {
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i)
		if (City* city = civ3::find_city(rules_state, i); owns(p, city)) f(city);
}
template <class F> int32_t sum_cities(civ3::GameState& rules_state, Player* p, F field) {
	int32_t sum = 0;
	each_city(rules_state, p, [&](City* city) { sum = sum + field(city); });
	return sum;
}

// A government's support of a player's units, as unit_support gives it.
struct Support {
	int32_t cost, free;
};
Support support_of(civ3::GameState& rules_state, int32_t player, int32_t gov) {
	civ3::biq::Government* g = civ3::scenario::government(rules_state, gov);
	int32_t free = g->free_units;
	int32_t cost = g->unit_cost;
	if (free == -1) {
		cost = 0;
	} else {
		const auto size_of = [&](uint32_t level) {
			return int32_t{rules_state.scenario.rules.city_level_max_size[level]};
		};
		for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
			City* city = civ3::find_city(rules_state, i);
			if (!city || static_cast<uint32_t>(city->owner) != static_cast<uint32_t>(player)) continue;
			const int32_t size = city->population.size;
			const int32_t support = size > size_of(1) ? g->free_units_per_metropolis
			                      : size > size_of(0) ? g->free_units_per_city : g->free_units_per_town;
			free = free + support;
		}
	}
	return {cost, free < 0 ? 0 : free};
}

// The units a government supports for free, with an AI's of its difficulty.
int32_t free_units(civ3::GameState& rules_state, Player* p, int32_t gov) {
	int32_t free = support_of(rules_state, p->id, gov).free;
	if (!civ3::game::player_is_human(rules_state, p->id)) {
		civ3::biq::Difficulty* d = difficulty(rules_state, rules_state.game.difficulty);
		free = free + d->bonus_per_city * p->city_count + d->additional_free_support;
	}
	return free;
}

// Its units that pay no maintenance: of another race than its own, or of a
// type that needs no support.
int32_t free_of_maintenance(civ3::GameState& rules_state, Player* p) {
	int32_t count = 0;
	const auto types = rules_state.scenario.unit_types;
	civ3::IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = civ3::find_unit(units, i);
		if (u && u->owner == p->id && (u->race != p->race || types[u->type].requires_support == 0))
			++count;
	}
	return count;
}

// The gold of a turn that units beyond those supported cost, none if they
// cost nothing.
int32_t unit_costs(civ3::GameState& rules_state, Player* p, int32_t gov) {
	if (p->city_count == 0) return 0;
	const int32_t cost = support_of(rules_state, p->id, gov).cost;
	return std::max((p->unit_count - free_units(rules_state, p, gov) - free_of_maintenance(rules_state, p)) * cost, 0);
}

// The parts of a turn's money that several functions inline: its cities'
// commerce with their corruption, their specialists' and tiles' gold, their
// improvements' upkeep under a government that charges it, and what it pays
// the players in the game, by their ids.
int32_t commerce(civ3::GameState& rules_state, Player* p) {
	return sum_cities(rules_state, p, [](City* city) {
		return int32_t{city->yields[City::commerce_net]} + int32_t{city->yields[City::corruption]};
	});
}
int32_t specialists_gold(civ3::GameState& rules_state, Player* p) {
	int32_t sum = 0;
	each_city(rules_state, p, [&](City* city) {
		sum = sum + city->specialist_commerce(rules_state, gold_kind, false);
	});
	return sum;
}
int32_t upkeep(civ3::GameState& rules_state, Player* p, int32_t gov) {
	if (civ3::scenario::government(rules_state, gov)->requires_maintenance == 0) return 0;
	return sum_cities(rules_state, p, [](City* city) { return int32_t{city->upkeep}; });
}
int32_t paid_to_others(civ3::GameState& rules_state, Player* p) {
	int32_t sum = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (rules_state.game.player_bits & civ3::bit(civ3::player(rules_state, q)->id)) sum = sum + p->unknown_e30[q];
	return sum;
}

} // namespace

void civ3::Player::set_treasury(int32_t amount) {
	Player* p = this;
	players::split_treasury(p->gold_key, p->gold_rest, amount);
}

namespace civ3::players {

void split_treasury(int32_t& key, int32_t& rest, int32_t total) {
	if (total < 0) total = 0;
	const uint32_t time = platform::timer::milliseconds();
	const int32_t k = total > 0 ? (static_cast<int32_t>(time % static_cast<uint32_t>(total))) - split_offset
	                            : (static_cast<int32_t>(time % split_none)) - split_none_offset;
	key = k;
	rest = total - k;
}

} // namespace civ3::players

// While a city builds capitalization (BLDG flag 0x80000), its status bit
// 0x20 is set, else cleared; then its science goes to the research and its gold
// to the treasury.
void civ3::Player::collect_income(civ3::GameState& rules_state) {
	Player* p = this;
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
		City* city = civ3::find_city(rules_state, i);
		if (!owns(p, city)) continue;
		const auto buildings = rules_state.scenario.buildings;
		const bool flagged = city->order.type == order_improvement &&
		                     (buildings[city->order.id].flags & biq::Building::capitalization) != 0;
		city->status = flagged ? city->status | status_capitalizing : city->status & ~status_capitalizing;
		const int32_t bulbs = p->research_bulbs;
		p->research_bulbs = city->net_commerce(rules_state, science, false) + bulbs;
		const int32_t income = city->net_commerce(rules_state, gold_kind, false);
		p->set_treasury(income + p->treasury());
	}
}

int32_t civ3::Player::cities_gold(civ3::GameState& rules_state) {
	Player* p = this;
	return specialists_gold(rules_state, p);
}

// The original leaves the player in ecx, which a caller reads.
int32_t civ3::Player::cities_corruption(civ3::GameState& rules_state) {
	Player* p = this;
	return sum_cities(rules_state, p, [](City* city) { return int32_t{city->yields[City::corruption]}; });
}

int32_t civ3::Player::gold_paid(civ3::GameState& rules_state) {
	Player* p = this;
	return paid_to_others(rules_state, p);
}

// Its cities' gold, what the players in the game pay it, its cities'
// commerce and corruption, and the wonders' interest, less what it pays
// the players in the game, its cities' science, luxury and corruption, and
// its units' and improvements' maintenance under its government.
int32_t civ3::Player::compute_income(civ3::GameState& rules_state) {
	Player* p = this;
	const int32_t yields = sum_cities(rules_state, p, [](City* city) {
		return int32_t{city->yields[City::commerce_net]} + int32_t{city->yields[City::corruption]};
	});
	int32_t paid_to_it = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (rules_state.game.player_bits & civ3::bit(civ3::player(rules_state, q)->id))
			paid_to_it = paid_to_it + civ3::player(rules_state, q)->unknown_e30[p->id];
	int32_t income = p->cities_gold(rules_state) + paid_to_it;
	income = income + yields;
	const int32_t wonders = p->count_wonders_with_small_flag(rules_state, treasury_interest, nullptr);
	income = income + std::min((wonders * p->treasury()) / interest_divisor, interest_cap);
	const int32_t science_yield = sum_cities(rules_state, p, [](City* city) { return int32_t{city->yields[City::science]}; });
	const int32_t luxury = sum_cities(rules_state, p, [](City* city) { return int32_t{city->yields[City::luxury]}; });
	const int32_t corruption = sum_cities(rules_state, p, [](City* city) { return int32_t{city->yields[City::corruption]}; });
	const int32_t units = p->units_maintenance(rules_state, p->government);
	const int32_t improvements = p->improvements_maintenance(rules_state, p->government);
	int32_t paid = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::players::in_game(rules_state, civ3::player(rules_state, q)))
			paid = paid + p->unknown_e30[q];
	return income - paid - (science_yield + luxury + improvements + corruption + units);
}

// Its cities' commerce, corruption included.
int32_t civ3::Player::gnp(civ3::GameState& rules_state) {
	Player* p = this;
	return commerce(rules_state, p);
}

// Its gross income of a turn: its cities' commerce, what the players in the
// game pay it, its cities' gold, and the wonders' interest.
int32_t civ3::Player::total_income(civ3::GameState& rules_state) {
	Player* p = this;
	int32_t paid_to_it = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (rules_state.game.player_bits & civ3::bit(civ3::player(rules_state, q)->id))
			paid_to_it = paid_to_it + civ3::player(rules_state, q)->unknown_e30[p->id];
	const int32_t income = commerce(rules_state, p) + paid_to_it + specialists_gold(rules_state, p);
	const int32_t wonders = p->count_wonders_with_small_flag(rules_state, treasury_interest, nullptr);
	return std::min((wonders * p->treasury()) / interest_divisor, interest_cap) + income;
}

// What it pays a turn: its units' and improvements' maintenance under its
// government, and what it pays the players in the game.
int32_t civ3::Player::expenses(civ3::GameState& rules_state) {
	Player* p = this;
	const int32_t gov = p->government;
	const int32_t units = unit_costs(rules_state, p, gov);
	return paid_to_others(rules_state, p) + upkeep(rules_state, p, gov) + units;
}

namespace civ3::players {

void unit_support(civ3::GameState& rules_state, int32_t player, int32_t gov, int32_t* cost, int32_t* free) {
	const Support s = support_of(rules_state, player, gov);
	if (cost) (*cost) = s.cost;
	if (free) (*free) = s.free;
}

} // namespace civ3::players

int32_t civ3::Player::free_unit_count(civ3::GameState& rules_state, int32_t gov) {
	Player* p = this;
	return free_units(rules_state, p, gov);
}

int32_t civ3::Player::maintenance_free_units(civ3::GameState& rules_state) {
	Player* p = this;
	return free_of_maintenance(rules_state, p);
}

// The support left over its units, none where they need more than it has.
int32_t civ3::Player::spare_unit_support(civ3::GameState& rules_state, int32_t gov) {
	Player* p = this;
	const int32_t spare = free_of_maintenance(rules_state, p) + free_units(rules_state, p, gov) - p->unit_count;
	return spare < 0 ? 0 : spare;
}

int32_t civ3::Player::units_maintenance(civ3::GameState& rules_state, int32_t gov) {
	Player* p = this;
	return unit_costs(rules_state, p, gov);
}

// The units' gold of a turn from the treasury. Where it is short, the
// treasury empties, and at a difficulty above the first the unit its slot
// 0x34 picks goes, which the screen's player is told of (NOSUPPORT).
void civ3::Player::pay_unit_maintenance(civ3::GameState& rules_state) {
	Player* p = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	const int32_t gov = p->government;
	if (p->city_count == 0) return;
	// The cost as units_maintenance has it, from the counts it is made of, as
	// the original asks for them.
	const int32_t cost = support_of(rules_state, p->id, gov).cost;
	int32_t owed = (p->unit_count - p->maintenance_free_units(rules_state) - p->free_unit_count(rules_state, gov)) * cost;
	if (owed <= 0) return;
	if (owed > p->treasury()) {
		owed = p->treasury();
		if (p->difficulty >= 1) {
			Unit* u = p->unit_to_disband(rules_state);
			if (u) {
				if (civ3::game::the_interface().screen_player() == p->id) {
					const char* const name = u->name[0]
					    ? static_cast<const char*>(u->name.ptr())
					    : static_cast<const char*>(rules_state.scenario.unit_types[u->type].name.ptr());
					civ3::engine::text_param_string(1, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
					const uint32_t flag = civ3::net::is_multiplayer() ? civ3::game::Popup::not_now : 0u;
					popup.text(::source_literals::str_nosupport.ptr(), -1, nullptr, flag);
					popup.show();
				}
				if (civ3::net::is_multiplayer())
					the_mp_object().MpObject::despawn(u->id, 0, 0, 0, 0, 0);
				else
					u->despawn(rules_state, 0, false, false, false, false, false, false);
			}
		}
	}
	p->set_treasury(p->gold_key - owed + p->gold_rest);
}

int32_t civ3::Player::improvements_maintenance(civ3::GameState& rules_state, int32_t gov) {
	Player* p = this;
	return upkeep(rules_state, p, gov);
}

void civ3::Player::recompute_maintenance(civ3::GameState& rules_state) {
	Player* p = this;
	each_city(rules_state, p, [&](City* city) {
		city->upkeep = 0;
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b)
			if (city->has_improvement(rules_state, b, false) && !city->improvement_obsolete(rules_state, b))
				city->upkeep = city->upkeep + city->improvement_maintenance(rules_state, b);
	});
}

// From a city the game's random number picks, the first of its own, in the
// list's order round from there, that gives up a building.
bool civ3::Player::sell_improvement(civ3::GameState& rules_state) {
	Player* p = this;
	const uint32_t start = static_cast<uint32_t>(rules_state.game.random.draw(static_cast<uint32_t>(rules_state.city_list.last + 1))) & 0xFFFF;
	for (int32_t i = 0; i <= rules_state.city_list.last; ++i) {
		const int32_t n = rules_state.city_list.last + 1;
		City* city = civ3::find_city(rules_state, static_cast<int32_t>(static_cast<uint32_t>(i) + start) % n);
		if (owns(p, city) && static_cast<uint8_t>(city->destroy_building(rules_state, p->id)))
			return true;
	}
	return false;
}

// Each rate above the government's cap comes down to it, the cities
// recomputed after each; then the rates, if short of the whole, rise in
// the order tax, science, luxury, each to the cap, a tenth at a time with
// the cities recomputed.
void civ3::Player::limit_rates(civ3::GameState& rules_state) {
	Player* p = this;
	const int32_t cap = civ3::scenario::government(rules_state, p->government)->rate_cap;
	for (int32_t* rate : {&p->luxury_rate, &p->science_rate, &p->tax_rate}) {
		if (*rate > cap) {
			*rate = cap;
			p->recompute_economy(rules_state);
		}
	}
	for (int32_t sum = p->luxury_rate + p->science_rate + p->tax_rate; sum < rates_total; ++sum) {
		if (p->tax_rate < cap) p->tax_rate = p->tax_rate + 1;
		else if (p->science_rate < cap) p->science_rate = p->science_rate + 1;
		else if (p->luxury_rate < cap) p->luxury_rate = p->luxury_rate + 1;
		else return;
		each_city(rules_state, p, [&](City* city) { city->recompute_food_and_yields(rules_state); });
	}
}

void civ3::Player::recompute_economy(civ3::GameState& rules_state) {
	Player* p = this;
	each_city(rules_state, p, [&](City* city) { city->recompute_food_and_yields(rules_state); });
}

void civ3::Player::recompute_gains(civ3::GameState& rules_state) {
	Player* p = this;
	each_city(rules_state, p, [&](City* city) { city->recompute_yields_and_happiness(rules_state); });
}


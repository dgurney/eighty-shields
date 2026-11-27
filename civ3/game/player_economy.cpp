// A player's money (civ3/include/civ3/game/player.h): the treasury, its
// cities' income, the units' and improvements' maintenance, the rates under a
// government's cap, and the net of a turn that the low-treasury warning
// takes.
//
// The treasury is two fields whose sum is the gold, split anew at each
// change by timeGetTime, which the original calls at each split.

#include "civ3/ui/main_screen.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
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
#include "civ3/ui/popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_nosupport, "NOSUPPORT");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Field;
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

int32_t gold(const Player& p) { return plus(p.gold_key(), p.gold_rest()); }
bool human(int32_t id) { return (civ3::the_game().human_players() & bit(id)) != 0; }
int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

civ3::biq::Government government(int32_t g) {
	return civ3::the_scenario().governments()[u32(g)];
}
civ3::biq::Difficulty difficulty(int32_t d) {
	return civ3::the_scenario().difficulties()[u32(d)];
}

// The city in the list's slot i, as the original inlines the lookup.
City city_at(int32_t i) { return civ3::find_city(civ3::the_city_list(), i); }
bool owns(const Player& p, const City& city) { return city && int32_t{city.owner()} == p.id(); }

// Each of its cities, the list's last slot read anew after each.
template <class F> void each_city(const Player& p, F f) {
	for (int32_t i = 0; i <= civ3::the_city_list().last(); ++i)
		if (const City city = city_at(i); owns(p, city)) f(city);
}
template <class F> int32_t sum_cities(const Player& p, F field) {
	int32_t sum = 0;
	each_city(p, [&](const City& city) { sum = plus(sum, field(city)); });
	return sum;
}

void set_gold(const Player& p, int32_t total) {
	civ3::players::split_treasury(p.gold_key(), p.gold_rest(), total);
}

// A government's support of a player's units, as unit_support gives it.
struct Support {
	int32_t cost, free;
};
Support support_of(int32_t player, int32_t gov) {
	const civ3::biq::Government g = government(gov);
	int32_t free = g.free_units();
	int32_t cost = g.unit_cost();
	if (free == -1) {
		cost = 0;
	} else {
		const auto size_of = [&](uint32_t level) {
			return int32_t{civ3::the_scenario().rules().city_level_max_size()[level]};
		};
		for (int32_t i = 0; i <= civ3::the_city_list().last(); ++i) {
			const City city = city_at(i);
			if (!city || u32(city.owner()) != u32(player)) continue;
			const int32_t size = city.population().size();
			const int32_t support = size > size_of(1) ? g.free_units_per_metropolis()
			                      : size > size_of(0) ? g.free_units_per_city() : g.free_units_per_town();
			free = plus(free, support);
		}
	}
	return {cost, free < 0 ? 0 : free};
}

// The units a government supports for free, with an AI's of its difficulty.
int32_t free_units(const Player& p, int32_t gov) {
	int32_t free = support_of(p.id(), gov).free;
	if (!human(p.id())) {
		const civ3::biq::Difficulty d = difficulty(civ3::the_game().difficulty());
		free = plus(plus(free, times(d.bonus_per_city(), p.city_count())), d.additional_free_support());
	}
	return free;
}

// Its units that pay no maintenance: of another race than its own, or of a
// type that needs no support.
int32_t free_of_maintenance(const Player& p) {
	int32_t count = 0;
	const auto types = civ3::the_scenario().unit_types();
	const civ3::IdList units = civ3::the_unit_list();
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = civ3::find_unit(units, i);
		if (u && u.owner() == p.id() && (u.race() != p.race() || types[u32(u.type())].requires_support() == 0))
			++count;
	}
	return count;
}

// The gold of a turn that units beyond those supported cost, none if they
// cost nothing.
int32_t unit_costs(const Player& p, int32_t gov) {
	if (p.city_count() == 0) return 0;
	const int32_t cost = support_of(p.id(), gov).cost;
	return std::max(times(minus(minus(p.unit_count(), free_units(p, gov)), free_of_maintenance(p)), cost), 0);
}

// The parts of a turn's money that several functions inline: its cities'
// commerce with their corruption, their specialists' and tiles' gold, their
// improvements' upkeep under a government that charges it, and what it pays
// the players in the game, by their ids.
int32_t commerce(const Player& p) {
	return sum_cities(p, [](const City& city) {
		return plus(int32_t{city.yields()[City::commerce_net]}, int32_t{city.yields()[City::corruption]});
	});
}
int32_t specialists_gold(const Player& p) {
	int32_t sum = 0;
	each_city(p, [&](const City& city) {
		sum = plus(sum, civ3::cities::specialist_commerce(city, gold_kind, false));
	});
	return sum;
}
int32_t upkeep(const Player& p, int32_t gov) {
	if (government(gov).requires_maintenance() == 0) return 0;
	return sum_cities(p, [](const City& city) { return int32_t{city.upkeep()}; });
}
int32_t paid_to_others(const Player& p) {
	int32_t sum = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::the_game().player_bits() & bit(civ3::player(u32(q)).id())) sum = plus(sum, p.unknown_e30()[u32(q)]);
	return sum;
}

} // namespace

namespace civ3::players {

void set_treasury(Player p, int32_t amount) { set_gold(p, amount); }

void split_treasury(Field<int32_t> key, Field<int32_t> rest, int32_t total) {
	if (total < 0) total = 0;
	const uint32_t time = platform::timer::milliseconds();
	const int32_t k = total > 0 ? minus(static_cast<int32_t>(time % u32(total)), split_offset)
	                            : minus(static_cast<int32_t>(time % split_none), split_none_offset);
	key = k;
	rest = minus(total, k);
}

// While a city builds capitalization (BLDG flag 0x80000), its status bit
// 0x20 is set, else cleared; then its science goes to the research and its gold
// to the treasury.
void collect_income(Player p) {
	for (int32_t i = 0; i <= the_city_list().last(); ++i) {
		const City city = city_at(i);
		if (!owns(p, city)) continue;
		const auto buildings = civ3::the_scenario().buildings();
		const bool flagged = city.order().type() == order_improvement &&
		                     (buildings[u32(city.order().id())].flags() & biq::Building::capitalization) != 0;
		city.status() = flagged ? city.status() | status_capitalizing : city.status() & ~status_capitalizing;
		const int32_t bulbs = p.research_bulbs();
		p.research_bulbs() = plus(cities::net_commerce(city, science, false), bulbs);
		const int32_t income = cities::net_commerce(city, gold_kind, false);
		set_gold(p, plus(income, gold(p)));
	}
}

int32_t cities_gold(Player p) { return specialists_gold(p); }

// The original leaves the player in ecx, which a caller reads.
int32_t cities_corruption(Player p) {
	return sum_cities(p, [](const City& city) { return int32_t{city.yields()[City::corruption]}; });
}

int32_t gold_paid(Player p) { return paid_to_others(p); }

// Its cities' gold, what the players in the game pay it, its cities'
// commerce and corruption, and the wonders' interest, less what it pays
// the players in the game, its cities' science, luxury and corruption, and
// its units' and improvements' maintenance under its government.
int32_t compute_income(Player p) {
	const int32_t yields = sum_cities(p, [](const City& city) {
		return plus(int32_t{city.yields()[City::commerce_net]}, int32_t{city.yields()[City::corruption]});
	});
	int32_t paid_to_it = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (the_game().player_bits() & bit(civ3::player(u32(q)).id()))
			paid_to_it = plus(paid_to_it, civ3::player(u32(q)).unknown_e30()[u32(p.id())]);
	int32_t income = plus(cities_gold(p), paid_to_it);
	income = plus(income, yields);
	const int32_t wonders = count_wonders_with_small_flag(p, treasury_interest, City{0});
	income = plus(income, std::min(times(wonders, gold(p)) / interest_divisor, interest_cap));
	const int32_t science_yield = sum_cities(p, [](const City& city) { return int32_t{city.yields()[City::science]}; });
	const int32_t luxury = sum_cities(p, [](const City& city) { return int32_t{city.yields()[City::luxury]}; });
	const int32_t corruption = sum_cities(p, [](const City& city) { return int32_t{city.yields()[City::corruption]}; });
	const int32_t units = units_maintenance(p, p.government());
	const int32_t improvements = improvements_maintenance(p, p.government());
	int32_t paid = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::players::in_game(civ3::player(u32(q))))
			paid = plus(paid, p.unknown_e30()[u32(q)]);
	return minus(minus(income, paid), plus(plus(plus(science_yield, luxury), plus(improvements, corruption)), units));
}

// Its cities' commerce, corruption included.
int32_t gnp(Player p) { return commerce(p); }

// Its gross income of a turn: its cities' commerce, what the players in the
// game pay it, its cities' gold, and the wonders' interest.
int32_t total_income(Player p) {
	int32_t paid_to_it = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (the_game().player_bits() & bit(civ3::player(u32(q)).id()))
			paid_to_it = plus(paid_to_it, civ3::player(u32(q)).unknown_e30()[u32(p.id())]);
	const int32_t income = plus(plus(commerce(p), paid_to_it), specialists_gold(p));
	const int32_t wonders = count_wonders_with_small_flag(p, treasury_interest, City{0});
	return plus(std::min(times(wonders, gold(p)) / interest_divisor, interest_cap), income);
}

// What it pays a turn: its units' and improvements' maintenance under its
// government, and what it pays the players in the game.
int32_t expenses(Player p) {
	const int32_t gov = p.government();
	const int32_t units = unit_costs(p, gov);
	return plus(paid_to_others(p), plus(upkeep(p, gov), units));
}

void unit_support(int32_t player, int32_t gov, gaddr<int32_t> cost, gaddr<int32_t> free) {
	const Support s = support_of(player, gov);
	if (cost) deref(cost) = s.cost;
	if (free) deref(free) = s.free;
}

int32_t free_unit_count(Player p, int32_t gov) { return free_units(p, gov); }

int32_t maintenance_free_units(Player p) { return free_of_maintenance(p); }

// The support left over its units, none where they need more than it has.
int32_t spare_unit_support(Player p, int32_t gov) {
	const int32_t spare = minus(plus(free_of_maintenance(p), free_units(p, gov)), p.unit_count());
	return spare < 0 ? 0 : spare;
}

int32_t units_maintenance(Player p, int32_t gov) { return unit_costs(p, gov); }

// The units' gold of a turn from the treasury. Where it is short, the
// treasury empties, and at a difficulty above the first the unit its slot
// 0x34 picks goes, which the screen's player is told of (NOSUPPORT).
void pay_unit_maintenance(Player p) {
	const Popup popup{civ3::ui::get_popup_form()};
	const int32_t gov = p.government();
	if (p.city_count() == 0) return;
	// The cost as units_maintenance has it, from the counts it is made of, as
	// the original asks for them.
	const int32_t cost = support_of(p.id(), gov).cost;
	int32_t owed = times(minus(minus(p.unit_count(), maintenance_free_units(p)), free_unit_count(p, gov)), cost);
	if (owed <= 0) return;
	if (owed > gold(p)) {
		owed = gold(p);
		if (p.difficulty() >= 1) {
			const Unit u = p.unit_to_disband();
			if (u) {
				if (screen_player() == p.id()) {
					const gaddr<const char> name = u.name().bytes()[0]
					    ? gaddr<const char>{u.name().ptr()}
					    : gaddr<const char>{the_scenario().unit_types()[u32(u.type())].name().ptr()};
					civ3::engine::text_param_string(1, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
					const uint32_t flag = multiplayer() ? Popup::not_now : 0u;
					popup.set_script_text(gaddr<const char>{civ3::script_path().ptr()}, ::source_literals::str_nosupport.ptr(), -1, 0, flag, 0);
					civ3::ui::popup_show(popup, 0, 0);
				}
				if (multiplayer())
					net::despawn(the_mp_object(), u.id(), 0, 0, 0, 0, 0);
				else
					units::despawn(u, 0, false, false, false, false, false, false);
			}
		}
	}
	set_gold(p, plus(minus(p.gold_key(), owed), p.gold_rest()));
}

int32_t improvements_maintenance(Player p, int32_t gov) { return upkeep(p, gov); }

void recompute_maintenance(Player p) {
	each_city(p, [&](const City& city) {
		city.upkeep() = 0;
		for (int32_t b = 0; b < civ3::the_scenario().building_count(); ++b)
			if (cities::has_improvement(city, b, false) && !cities::improvement_obsolete(city, b))
				city.upkeep() = plus(city.upkeep(), cities::improvement_maintenance(city, b));
	});
}

// From a city the game's random number picks, the first of its own, in the
// list's order round from there, that gives up a building.
bool sell_improvement(Player p) {
	const uint32_t start = u32(random::draw(the_game().random(), u32(plus(the_city_list().last(), 1)))) & 0xFFFF;
	for (int32_t i = 0; i <= the_city_list().last(); ++i) {
		const int32_t n = plus(the_city_list().last(), 1);
		const City city = city_at(static_cast<int32_t>(u32(i) + start) % n);
		if (owns(p, city) && static_cast<uint8_t>(civ3::cities::destroy_building(city, p.id())))
			return true;
	}
	return false;
}

// Each rate above the government's cap comes down to it, the cities
// recomputed after each; then the rates, if short of the whole, rise in
// the order tax, science, luxury, each to the cap, a tenth at a time with
// the cities recomputed.
void limit_rates(Player p) {
	const int32_t cap = government(p.government()).rate_cap();
	for (Field<int32_t> rate : {p.luxury_rate(), p.science_rate(), p.tax_rate()}) {
		if (rate > cap) {
			rate = cap;
			recompute_economy(p);
		}
	}
	for (int32_t sum = plus(plus(p.luxury_rate(), p.science_rate()), p.tax_rate()); sum < rates_total; ++sum) {
		if (p.tax_rate() < cap) p.tax_rate() = p.tax_rate() + 1;
		else if (p.science_rate() < cap) p.science_rate() = p.science_rate() + 1;
		else if (p.luxury_rate() < cap) p.luxury_rate() = p.luxury_rate() + 1;
		else return;
		each_city(p, [&](const City& city) { civ3::cities::recompute_food_and_yields(city); });
	}
}

void recompute_economy(Player p) {
	each_city(p, [&](const City& city) { civ3::cities::recompute_food_and_yields(city); });
}

void recompute_gains(Player p) {
	each_city(p, [&](const City& city) { cities::recompute_yields_and_happiness(city); });
}

} // namespace civ3::players


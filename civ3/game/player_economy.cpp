// A player's money (civ3/include/civ3/game/player.h): the treasury, its
// cities' income, the units' and improvements' maintenance, the rates under a
// government's cap, and the net of a turn that the low-treasury warning
// takes.
//
// The original reads other players' fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. The treasury is two fields whose sum
// is the gold, split anew at each change by timeGetTime, which the
// original calls at each split.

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
#include "civ3/override.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(city_specialist_commerce);
CIV3_HAND_WRITTEN(city_recompute_food_and_yields);
CIV3_HAND_WRITTEN(city_destroy_building);
CIV3_RECOMPILED(player_in_game);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(popup_show);
CIV3_RECOMPILED(mp_despawn);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Player;
using civ3::Unit;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(civ3::Player::Layout);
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
// A city's order of an improvement, the BLDG flag that sets its status bit
// 5 while it builds it [guess: an improvement whose build is wealth or
// research], and the bit.
constexpr int32_t order_improvement = 1;
constexpr uint32_t building_flag_80000 = 0x80000, status_20 = 0x20;
// The rates' sum, in tenths.
constexpr int32_t rates_total = 10;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

int32_t gold(const Player& p) { return plus(p.gold_key(), p.gold_rest()); }
bool human(const Cpu& c, int32_t id) { return (civ3::the_game(c).human_players() & bit(id)) != 0; }
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }
template <class T> Field<T> nth(const Cpu& c, uint32_t first, int32_t q) { return {c.mem, first + u32(q) * player_size}; }

civ3::biq::Government government(const Cpu& c, int32_t g) {
	return civ3::Ptr<civ3::biq::Government>(c.mem, civ3::globals::scenario_governments)[u32(g)];
}
civ3::biq::Difficulty difficulty(const Cpu& c, int32_t d) {
	return civ3::Ptr<civ3::biq::Difficulty>(c.mem, civ3::globals::scenario_difficulties)[u32(d)];
}

// The city in the list's slot i, as the original inlines the lookup.
City city_at(const Cpu& c, int32_t i) { return civ3::find_city(civ3::the_city_list(c), i); }
bool owns(const Player& p, const City& city) { return city && int32_t{city.owner()} == p.id(); }

// Each of its cities, the list's last slot read anew after each.
template <class F> void each_city(const Cpu& c, const Player& p, F f) {
	for (int32_t i = 0; i <= civ3::the_city_list(c).last(); ++i)
		if (const City city = city_at(c, i); owns(p, city)) f(city);
}
template <class F> int32_t sum_cities(const Cpu& c, const Player& p, F field) {
	int32_t sum = 0;
	each_city(c, p, [&](const City& city) { sum = plus(sum, field(city)); });
	return sum;
}

void set_gold(Cpu& c, const Player& p, int32_t total) {
	civ3::players::split_treasury(c, 0, p.gold_key(), p.gold_rest(), total);
}

// A government's support of a player's units, as unit_support gives it.
struct Support {
	int32_t cost, free;
};
Support support_of(const Cpu& c, int32_t player, int32_t gov) {
	const civ3::biq::Government g = government(c, gov);
	int32_t free = g.free_units();
	int32_t cost = g.unit_cost();
	if (free == -1) {
		cost = 0;
	} else {
		const auto size_of = [&](uint32_t level) {
			return int32_t{Field<int32_t>(c.mem, civ3::globals::scenario_city_level_max_size + 4 * level)};
		};
		for (int32_t i = 0; i <= civ3::the_city_list(c).last(); ++i) {
			const City city = city_at(c, i);
			if (!city || u32(city.owner()) != u32(player)) continue;
			const int32_t size = city.population().size();
			const uint32_t level = size > size_of(1) ? 2 : size > size_of(0) ? 1 : 0;
			free = plus(free, Field<int32_t>(c.mem, government(c, gov).free_units_per_town().addr + 4 * level));
		}
	}
	return {cost, free < 0 ? 0 : free};
}

// The units a government supports for free, with an AI's of its difficulty.
int32_t free_units(const Cpu& c, const Player& p, int32_t gov) {
	int32_t free = support_of(c, p.id(), gov).free;
	if (!human(c, p.id())) {
		const civ3::biq::Difficulty d = difficulty(c, civ3::the_game(c).difficulty());
		free = plus(plus(free, times(d.bonus_per_city(), p.city_count())), d.additional_free_support());
	}
	return free;
}

// Its units that pay no maintenance: of another race than its own, or of a
// type that needs no support.
int32_t free_of_maintenance(const Cpu& c, const Player& p) {
	int32_t count = 0;
	const auto types = civ3::Ptr<civ3::biq::UnitType>(c.mem, civ3::globals::scenario_unit_types);
	const civ3::IdList units = civ3::the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u{c.mem, units.object(i)};
		if (u && u.owner() == p.id() && (u.race() != p.race() || types[u32(u.type())].requires_support() == 0))
			++count;
	}
	return count;
}

// The gold of a turn that units beyond those supported cost, none if they
// cost nothing.
int32_t unit_costs(const Cpu& c, const Player& p, int32_t gov) {
	if (p.city_count() == 0) return 0;
	const int32_t cost = support_of(c, p.id(), gov).cost;
	return std::max(times(minus(minus(p.unit_count(), free_units(c, p, gov)), free_of_maintenance(c, p)), cost), 0);
}

// The parts of a turn's money that several functions inline: its cities'
// commerce with their corruption, their specialists' and tiles' gold, their
// improvements' upkeep under a government that charges it, and what it pays
// the players in the game, by their ids.
int32_t commerce(const Cpu& c, const Player& p) {
	return sum_cities(c, p, [](const City& city) {
		return plus(int32_t{city.yields()[City::commerce_net]}, int32_t{city.yields()[City::corruption]});
	});
}
int32_t specialists_gold(Cpu& c, const Player& p) {
	int32_t sum = 0;
	each_city(c, p, [&](const City& city) {
		sum = plus(sum, static_cast<int32_t>(civ3::call_method(c, civ3_city_specialist_commerce, city.addr, {u32(gold_kind), 0})));
	});
	return sum;
}
int32_t upkeep(const Cpu& c, const Player& p, int32_t gov) {
	if (government(c, gov).requires_maintenance() == 0) return 0;
	return sum_cities(c, p, [](const City& city) { return int32_t{city.upkeep()}; });
}
int32_t paid_to_others(const Cpu& c, const Player& p) {
	int32_t sum = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (civ3::the_game(c).player_bits() & bit(nth<int32_t>(c, civ3::globals::players_id, q))) sum = plus(sum, p.unknown_e30()[u32(q)]);
	return sum;
}

} // namespace

namespace civ3::players {

void set_treasury(rc::Cpu& c, Player p, int32_t amount) { set_gold(c, p, amount); }

void split_treasury(rc::Cpu& c, uint32_t depth, Field<int32_t> key, Field<int32_t> rest, int32_t total) {
	if (total < 0) total = 0;
	const uint32_t time = civ3::import_at(c, depth, civ3::imports::timeGetTime);
	const int32_t k = total > 0 ? minus(static_cast<int32_t>(time % u32(total)), split_offset)
	                            : minus(static_cast<int32_t>(time % split_none), split_none_offset);
	key = k;
	rest = minus(total, k);
}

// While a city builds an improvement of BLDG flag 0x80000, its status bit 5
// is set, else cleared; then its science goes to the research and its gold
// to the treasury.
void collect_income(rc::Cpu& c, Player p) {
	for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
		const City city = city_at(c, i);
		if (!owns(p, city)) continue;
		const auto buildings = Ptr<biq::Building>(c.mem, globals::scenario_buildings);
		const bool flagged = city.order().type() == order_improvement &&
		                     (buildings[u32(city.order().id())].flags() & building_flag_80000) != 0;
		city.status() = flagged ? city.status() | status_20 : city.status() & ~status_20;
		const int32_t bulbs = p.research_bulbs();
		p.research_bulbs() = plus(direct<cities::net_commerce>(c, city, science, false), bulbs);
		const int32_t income = direct<cities::net_commerce>(c, city, gold_kind, false);
		set_gold(c, p, plus(income, gold(p)));
	}
}

int32_t cities_gold(rc::Cpu& c, Player p) { return specialists_gold(c, p); }

// The original leaves the player in ecx, which a caller reads.
int32_t cities_corruption(rc::Cpu& c, Player p) {
	return sum_cities(c, p, [](const City& city) { return int32_t{city.yields()[City::corruption]}; });
}

int32_t gold_paid(rc::Cpu& c, Player p) { return paid_to_others(c, p); }

// Its cities' gold, what the players in the game pay it, its cities'
// commerce and corruption, and the wonders' interest, less what it pays
// the players in the game, its cities' science, luxury and corruption, and
// its units' and improvements' maintenance under its government.
int32_t compute_income(rc::Cpu& c, Player p) {
	const int32_t yields = sum_cities(c, p, [](const City& city) {
		return plus(int32_t{city.yields()[City::commerce_net]}, int32_t{city.yields()[City::corruption]});
	});
	int32_t paid_to_it = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (the_game(c).player_bits() & bit(nth<int32_t>(c, globals::players_id, q)))
			paid_to_it = plus(paid_to_it, nth<int32_t>(c, globals::players_unknown_e30 + u32(p.id()) * 4, q));
	int32_t income = plus(direct<cities_gold>(c, p), paid_to_it);
	income = plus(income, yields);
	const int32_t wonders = direct<count_wonders_with_small_flag>(c, p, treasury_interest, City{c, 0});
	income = plus(income, std::min(times(wonders, gold(p)) / interest_divisor, interest_cap));
	const int32_t science_yield = sum_cities(c, p, [](const City& city) { return int32_t{city.yields()[City::science]}; });
	const int32_t luxury = sum_cities(c, p, [](const City& city) { return int32_t{city.yields()[City::luxury]}; });
	const int32_t corruption = sum_cities(c, p, [](const City& city) { return int32_t{city.yields()[City::corruption]}; });
	const int32_t units = direct<units_maintenance>(c, p, p.government());
	const int32_t improvements = direct<improvements_maintenance>(c, p, p.government());
	int32_t paid = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (static_cast<uint8_t>(call_method(c, civ3_player_in_game, globals::players + u32(q) * player_size)))
			paid = plus(paid, p.unknown_e30()[u32(q)]);
	return minus(minus(income, paid), plus(plus(plus(science_yield, luxury), plus(improvements, corruption)), units));
}

// Its cities' commerce, corruption included.
int32_t gnp(rc::Cpu& c, Player p) { return commerce(c, p); }

// Its gross income of a turn: its cities' commerce, what the players in the
// game pay it, its cities' gold, and the wonders' interest.
int32_t total_income(rc::Cpu& c, Player p) {
	int32_t paid_to_it = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q)
		if (the_game(c).player_bits() & bit(nth<int32_t>(c, globals::players_id, q)))
			paid_to_it = plus(paid_to_it, nth<int32_t>(c, globals::players_unknown_e30 + u32(p.id()) * 4, q));
	const int32_t income = plus(plus(commerce(c, p), paid_to_it), specialists_gold(c, p));
	const int32_t wonders = direct<count_wonders_with_small_flag>(c, p, treasury_interest, City{c, 0});
	return plus(std::min(times(wonders, gold(p)) / interest_divisor, interest_cap), income);
}

// What it pays a turn: its units' and improvements' maintenance under its
// government, and what it pays the players in the game.
int32_t expenses(rc::Cpu& c, Player p) {
	const int32_t gov = p.government();
	const int32_t units = unit_costs(c, p, gov);
	return plus(paid_to_others(c, p), plus(upkeep(c, p, gov), units));
}

void unit_support(rc::Cpu& c, int32_t player, int32_t gov, gaddr<int32_t> cost, gaddr<int32_t> free) {
	const Support s = support_of(c, player, gov);
	if (cost.addr) Field<int32_t>(c.mem, cost.addr) = s.cost;
	if (free.addr) Field<int32_t>(c.mem, free.addr) = s.free;
}

int32_t free_unit_count(rc::Cpu& c, Player p, int32_t gov) { return free_units(c, p, gov); }

int32_t maintenance_free_units(rc::Cpu& c, Player p) { return free_of_maintenance(c, p); }

// The support left over its units, none where they need more than it has.
int32_t spare_unit_support(rc::Cpu& c, Player p, int32_t gov) {
	const int32_t spare = minus(plus(free_of_maintenance(c, p), free_units(c, p, gov)), p.unit_count());
	return spare < 0 ? 0 : spare;
}

int32_t units_maintenance(rc::Cpu& c, Player p, int32_t gov) { return unit_costs(c, p, gov); }

// The units' gold of a turn from the treasury. Where it is short, the
// treasury empties, and at a difficulty above the first the unit its slot
// 0x34 picks goes, which the screen's player is told of (NOSUPPORT).
void pay_unit_maintenance(rc::Cpu& c, Player p) {
	const uint32_t popup = call(c, civ3_get_popup_form);
	const int32_t gov = p.government();
	if (p.city_count() == 0) return;
	// The cost as units_maintenance has it, from the counts it is made of, as
	// the original asks for them.
	const int32_t cost = support_of(c, p.id(), gov).cost;
	int32_t owed = times(minus(minus(p.unit_count(), direct<maintenance_free_units>(c, p)), direct<free_unit_count>(c, p, gov)), cost);
	if (owed <= 0) return;
	if (owed > gold(p)) {
		owed = gold(p);
		if (p.difficulty() >= 1) {
			const Unit u{c.mem, call_virtual(c, p.addr, Player::unit_to_disband)};
			if (u) {
				if (screen_player(c) == p.id()) {
					const uint32_t name =
					    rc::rd8(c.mem, u.name().addr)
					        ? u.name().addr
					        : Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())].name().addr;
					call(c, civ3_text_param_string, {1, name, none, none});
					const uint32_t flag = multiplayer(c) ? Popup::not_now : 0u;
					call_virtual(c, popup, Popup::text_slot, {globals::script_path, globals::str_nosupport, none, 0, flag, 0});
					call_method(c, civ3_popup_show, popup, {0, 0});
				}
				if (multiplayer(c))
					call_method(c, civ3_mp_despawn, globals::mp_object, {u32(u.id()), 0, 0, 0, 0, 0});
				else
					direct<units::despawn>(c, u, 0, false, false, false, false, false, false);
			}
		}
	}
	set_gold(c, p, plus(minus(p.gold_key(), owed), p.gold_rest()));
}

int32_t improvements_maintenance(rc::Cpu& c, Player p, int32_t gov) { return upkeep(c, p, gov); }

void recompute_maintenance(rc::Cpu& c, Player p) {
	each_city(c, p, [&](const City& city) {
		city.upkeep() = 0;
		for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count); ++b)
			if (direct<cities::has_improvement>(c, city, b, false) && !direct<cities::improvement_obsolete>(c, city, b))
				city.upkeep() = plus(city.upkeep(), direct<cities::improvement_maintenance>(c, city, b));
	});
}

// From a city the game's random number picks, the first of its own, in the
// list's order round from there, that gives up a building.
bool sell_improvement(rc::Cpu& c, Player p) {
	const uint32_t start = u32(direct<random::draw>(c, the_game(c).random(), u32(plus(the_city_list(c).last(), 1)))) & 0xFFFF;
	for (int32_t i = 0; i <= the_city_list(c).last(); ++i) {
		const int32_t n = plus(the_city_list(c).last(), 1);
		const City city = city_at(c, static_cast<int32_t>(u32(i) + start) % n);
		if (owns(p, city) && static_cast<uint8_t>(call_method(c, civ3_city_destroy_building, city.addr, {u32(p.id())})))
			return true;
	}
	return false;
}

// Each rate above the government's cap comes down to it, the cities
// recomputed after each; then the rates, if short of the whole, rise in
// the order tax, science, luxury, each to the cap, a tenth at a time with
// the cities recomputed.
void limit_rates(rc::Cpu& c, Player p) {
	const int32_t cap = government(c, p.government()).rate_cap();
	for (Field<int32_t> rate : {p.luxury_rate(), p.science_rate(), p.tax_rate()}) {
		if (rate > cap) {
			rate = cap;
			direct<recompute_economy>(c, p);
		}
	}
	for (int32_t sum = plus(plus(p.luxury_rate(), p.science_rate()), p.tax_rate()); sum < rates_total; ++sum) {
		if (p.tax_rate() < cap) p.tax_rate() = p.tax_rate() + 1;
		else if (p.science_rate() < cap) p.science_rate() = p.science_rate() + 1;
		else if (p.luxury_rate() < cap) p.luxury_rate() = p.luxury_rate() + 1;
		else return;
		each_city(c, p, [&](const City& city) { call_method(c, civ3_city_recompute_food_and_yields, city.addr); });
	}
}

void recompute_economy(rc::Cpu& c, Player p) {
	each_city(c, p, [&](const City& city) { call_method(c, civ3_city_recompute_food_and_yields, city.addr); });
}

void recompute_gains(rc::Cpu& c, Player p) {
	each_city(c, p, [&](const City& city) { direct<cities::recompute_yields_and_happiness>(c, city); });
}

} // namespace civ3::players

CIV3_ADAPTER(player_set_treasury, civ3::players::set_treasury);
CIV3_ADAPTER(player_gnp, civ3::players::gnp);
CIV3_ADAPTER(player_total_income, civ3::players::total_income);
CIV3_ADAPTER(player_expenses, civ3::players::expenses);
CIV3_ADAPTER(player_collect_income, civ3::players::collect_income);
CIV3_ADAPTER(player_cities_gold, civ3::players::cities_gold);
CIV3_ADAPTER(player_cities_corruption, civ3::players::cities_corruption);
CIV3_ADAPTER(player_gold_paid, civ3::players::gold_paid);
CIV3_ADAPTER(player_compute_income, civ3::players::compute_income);
CIV3_ADAPTER(government_unit_support, civ3::players::unit_support);
CIV3_ADAPTER(player_free_unit_count, civ3::players::free_unit_count);
CIV3_ADAPTER(player_maintenance_free_units, civ3::players::maintenance_free_units);
CIV3_ADAPTER(player_spare_unit_support, civ3::players::spare_unit_support);
CIV3_ADAPTER(player_units_maintenance, civ3::players::units_maintenance);
CIV3_ADAPTER(player_pay_unit_maintenance, civ3::players::pay_unit_maintenance);
CIV3_ADAPTER(player_improvements_maintenance, civ3::players::improvements_maintenance);
CIV3_ADAPTER(player_recompute_maintenance, civ3::players::recompute_maintenance);
CIV3_ADAPTER(player_sell_improvement, civ3::players::sell_improvement);
CIV3_ADAPTER(player_limit_rates, civ3::players::limit_rates);
CIV3_ADAPTER(player_recompute_economy, civ3::players::recompute_economy);
CIV3_ADAPTER(player_recompute_gains, civ3::players::recompute_gains);

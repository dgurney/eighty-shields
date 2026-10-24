// The city's yields, corruption and happiness (civ3/include/civ3/game/city.h,
// docs/re/cities.md, "Yields, corruption and happiness"): the yields of the
// tiles it works, its production and commerce after corruption and waste,
// the corruption itself, the number of cities a player's corruption rules
// allow for, and its citizens' moods. The code is the same in both releases.
//
// The original reads the owner's fields at addresses of their own (the
// players_ globals) where it indexes them by the owner, and through the
// player's address where it has one (has_tech's `this`); the hand-written
// code reads them the same way, as the tester keeps the two apart. Where the
// original passes the address of a local (neighbor_offset's offsets, the
// happiness's two counts), it stays where the original's frame has it, and
// the calls are below it. Its arithmetic wraps, and its divisions by the
// rules' values trap on a zero divisor as `idiv` does.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/citizen.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/world_size.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/override.h"

CIV3_RECOMPILED(map_food_yield_at);
CIV3_RECOMPILED(map_shield_yield_at);
CIV3_RECOMPILED(map_commerce_yield_at);
CIV3_RECOMPILED(city_tourism);
CIV3_RECOMPILED(city_wealth_income);
CIV3_RECOMPILED(city_set_base_moods);
CIV3_RECOMPILED(city_resisting_citizens);
CIV3_RECOMPILED(count_units_at);
CIV3_RECOMPILED(city_specialist_commerce);
CIV3_RECOMPILED(city_rate_commerce);
CIV3_RECOMPILED(resource_is_luxury);
CIV3_RECOMPILED(city_count_improvements_with_flag);
CIV3_RECOMPILED(city_add_war_happiness);
CIV3_RECOMPILED(city_add_war_weariness);
CIV3_RECOMPILED(city_add_nationality_unhappiness);
CIV3_RECOMPILED(city_change_moods);
CIV3_RECOMPILED(city_count_on_continent);

namespace {

using civ3::Citizen;
using civ3::City;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::biq::Building;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
// The tiles a city works, neighbor_offset's first 21.
constexpr int32_t city_tiles = 21;
// Two bits of a city's status [what: not known]: with the first its tiles'
// food is all it eats, and its yields have no corruption where the caller
// asks; with the second such a caller's corruption is less.
constexpr uint32_t status_1 = 1, status_2 = 2;
// The corruption a government of each kind has (GOVT corruption, C3X's
// names): all of a yield is corrupted with catastrophic, and the distance to
// the capital counts for nothing with communal.
constexpr int32_t minimal = 0, nuisance = 1, problematic = 2, rampant = 3, catastrophic = 4, communal = 5;
// What a building with the flag of reducing corruption, the city's being the
// capital and a wonder in it that reduces corruption count, and the most
// they halve the cap by (of nine tenths of the yield).
constexpr int32_t capital_reducers = 10, wonder_reducers = 7, cap_tenths = 9;
// The yields of a city's tiles (calc_tile_yield_at's kinds).
enum Kind : int32_t { food = 0, shields = 1, commerce = 2 };
// What the commerce's rates are in, and the factor a building's 50% gives.
constexpr int32_t rate_tenths = 10, base_factor = 2;
// The most luxury resources that count for the happiness.
constexpr int32_t max_luxuries = 11;
// count_units_at's filter of the units that keep order in a city [guess:
// military police], and its other arguments, none.
constexpr uint32_t police_filter = 4, any = 0xFFFFFFFFu;
// The flags of the wonders that double science (count_wonders_with_flag's).
constexpr uint32_t doubles_research = 0x10;
// The small wonders' flag that reduces corruption (the Forbidden Palace's).
constexpr uint32_t reduces_corruption = Building::reduces_corruption;
// The trait of a civilization that its optimal number of cities counts.
constexpr uint32_t optimal_cities_trait = 1;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
int32_t negated(int32_t v) { return static_cast<int32_t>(0u - u32(v)); }
// `idiv`, which traps on a zero divisor and on the one quotient that does not fit.
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

int32_t building_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
Building building(const Cpu& c, int32_t b) {
	return civ3::Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)];
}
civ3::biq::Citizen citizen_type(const Cpu& c, int32_t t) {
	return civ3::Ptr<civ3::biq::Citizen>(c.mem, civ3::globals::scenario_citizens)[u32(t)];
}
civ3::biq::Government government(const Cpu& c, int32_t g) {
	return civ3::Ptr<civ3::biq::Government>(c.mem, civ3::globals::scenario_governments)[u32(g)];
}
civ3::biq::Difficulty difficulty(const Cpu& c, int32_t d) {
	return civ3::Ptr<civ3::biq::Difficulty>(c.mem, civ3::globals::scenario_difficulties)[u32(d)];
}
// The world size's optimal number of cities.
int32_t optimal_cities(const Cpu& c) {
	const int32_t size = Field<int32_t>(c.mem, civ3::globals::map_world_size);
	return civ3::Ptr<civ3::biq::WorldSize>(c.mem, civ3::globals::scenario_world_sizes)[u32(size)].optimal_cities();
}
int32_t rule(const Cpu& c, uint32_t global) { return Field<int32_t>(c.mem, global); }

Player owner(const Cpu& c, const City& city) { return civ3::player(c, city.owner()); }
// The owner's field at its players_ global.
template <class T> T owner_field(const Cpu& c, const City& city, uint32_t first) {
	return Field<T>(c.mem, first + city.owner() * player_size);
}

// The array the owner's pointer at its players_ global points to.
template <class T> civ3::Ptr<Field<T>> owner_array(const Cpu& c, const City& city, uint32_t first) {
	return {c.mem, first + city.owner() * player_size};
}

// The tile's index as the original inlines tile_at's, unchecked, of 16-bit
// coordinates.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
bool on_map(const Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return x >= 0 && x < map.width() && y >= 0 && y < map.height();
}

// Whether the owner knows the tech that makes a building obsolete, which
// none below 0 does.
bool obsolete(Cpu& c, uint32_t depth, const City& city, int32_t b) {
	const int32_t tech = building(c, b).obsolete_by();
	return tech >= 0 && civ3::direct_at<civ3::players::has_tech>(c, depth, owner(c, city), tech);
}

// The city of an id of the city list, inlined: none for -1 too.
City city_of(const Cpu& c, int32_t id) { return civ3::find_city(civ3::the_city_list(c), id); }

// A citizen of the city's list by its slot, as the original inlines the
// lookup: none without slots, outside them or in an empty one.
Citizen citizen_at(const Cpu& c, const City& city, int32_t i) { return {c.mem, city.citizens().object(i)}; }

// The original's comparison of two cities' distances to the capital, inlined
// in corrupted_yield's loop over the owner's cities: `other` is nearer by the
// map's own measure (the larger of the axes' distances less a quarter of
// the smaller's share), or as near and founded earlier or with a lower id.
// A founding date compares by its unit, then the year (0 for 1), month or
// week as its unit has them.
bool nearer_capital(Cpu& c, const City& other, const City& city, const City& capital, int32_t distance) {
	const Map map = civ3::the_map(c);
	const int32_t dx = civ3::direct<civ3::map::distance_x>(c, map, capital.x(), other.x());
	const int32_t ax = dx < 0 ? negated(dx) : dx;
	const int32_t dy = civ3::direct<civ3::map::distance_y>(c, map, capital.y(), other.y());
	const int32_t ay = dy < 0 ? negated(dy) : dy;
	const int32_t larger = ax > ay ? ax : ay, smaller = ax < ay ? ax : ay;
	const int32_t d = minus(larger, plus(minus(plus(ay, ax) / 2, smaller), 1) / 2);
	if (d < distance) return true;
	if (d != distance) return false;
	const civ3::Date mine = city.founded(), theirs = other.founded();
	const auto year = [](const civ3::Date& date) { return date.year() ? date.year().get() : 1; };
	const bool same_year = year(theirs) == year(mine);
	switch (theirs.unit()) {
	case civ3::Date::years:
		if (year(theirs) < year(mine)) return true;
		break;
	case civ3::Date::months:
		if (year(theirs) < year(mine) || (same_year && plus(theirs.month(), 1) < plus(mine.month(), 1))) return true;
		break;
	case civ3::Date::weeks:
		// The original tests the years for equality where it means less.
		if (same_year) return true;
		break;
	default: break;
	}
	bool tie;
	switch (theirs.unit()) {
	case civ3::Date::years: tie = same_year; break;
	case civ3::Date::months: tie = same_year && plus(theirs.month(), 1) == plus(mine.month(), 1); break;
	case civ3::Date::weeks: tie = same_year && plus(theirs.week(), 1) == plus(mine.week(), 1); break;
	default: tie = false; break;
	}
	return tie && other.id() < city.id();
}

} // namespace

namespace civ3::cities {

// The kind's slot holds the owner's byte meanwhile, which nothing reads.
int32_t tile_yield_at(rc::Cpu& c, City city, int32_t kind, int32_t x, int32_t y) {
	rc::HostFn fn;
	switch (kind) {
	case food: fn = civ3_map_food_yield_at; break;
	case shields: fn = civ3_map_shield_yield_at; break;
	case commerce: fn = civ3_map_commerce_yield_at; break;
	default: return 0;
	}
	const uint8_t player = city.owner();
	const uint32_t terrain = tile_there(c, 0, x, y).call_virtual(c, Tile::terrain_type);
	return static_cast<int32_t>(
		method_at(c, 0, fn, globals::map, {u32(x), u32(y), terrain, player, 0, city.addr}));
}

// neighbor_offset's offsets are locals: for the city's own tile 0x18 and 0x14
// below the entry esp, for each tile around it 0x10 and 0x14, and again 0xc
// and 8 for one in its area.
void recompute_yields_and_happiness(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x18;
	const uint32_t entry = c.esp;
	for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
	const auto place = [&](int32_t n, uint32_t dx, uint32_t dy, int32_t& x, int32_t& y) {
		direct_at<map::neighbor_offset>(c, depth, n, gaddr<int32_t>(entry - dx), gaddr<int32_t>(entry - dy));
		const Map map = the_map(c);
		x = direct_at<map::wrap_x>(c, depth, map, plus(city.x(), Field<int32_t>(c.mem, entry - dx)));
		y = direct_at<map::wrap_y>(c, depth, map, plus(city.y(), Field<int32_t>(c.mem, entry - dy)));
		return on_map(c, x, y);
	};
	const auto add_yields = [&](int32_t x, int32_t y) {
		for (int32_t k = food; k <= commerce; ++k)
			city.tile_yields()[u32(k)] += direct_at<tile_yield_at>(c, depth, city, k, x, y);
	};
	int32_t x, y;
	if (place(0, 0x18, 0x14, x, y)) add_yields(x, y);
	for (int32_t n = 1; n < city_tiles; ++n) {
		if (!place(n, 0x10, 0x14, x, y) || tile_there(c, depth, x, y).city_area() != city.id()) continue;
		if (place(n, 0xc, 8, x, y)) add_yields(x, y);
	}

	if ((city.status() & status_1) == status_1) {
		city.yields()[City::food_eaten] = city.tile_yields()[food];
	} else {
		const int32_t size = city.population().size();
		int32_t resisting = 0;
		for (int32_t i = 0; i <= city.citizens().last(); ++i) {
			const Citizen z{c.mem, direct_at<id_list::object>(c, depth, city.citizens(), i)};
			if (z && z.status() != 0) ++resisting;
		}
		city.yields()[City::food_eaten] = times(minus(size, resisting), rule(c, globals::scenario_food_per_citizen));
	}
	city.yields()[City::food_surplus] = minus(city.tile_yields()[food], city.yields()[City::food_eaten]);
	direct<recompute_production>(c, city);
	direct<recompute_commerce>(c, city);
	direct<recompute_happiness>(c, city);
}

// The production bonus is in quarters: 4 is the shields as they are. Of the
// buildings that replace others, only the one of the largest bonus counts,
// where the city has the one it replaces.
void recompute_production(rc::Cpu& c, City city) {
	const int32_t waste = direct<corrupted_yield>(c, city, city.tile_yields()[shields], true);
	city.yields()[City::shield_waste] = waste;
	city.yields()[City::shields_net] = minus(city.tile_yields()[shields], waste);
	int32_t quarters = 4, replacing = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!direct<has_improvement>(c, city, b, true) || obsolete(c, 0, city, b)) continue;
		const Building bldg = building(c, b);
		if (bldg.flags() & Building::replaces_other_buildings) {
			if (direct<has_improvement>(c, city, bldg.required_building(), true)) {
				const int32_t production = building(c, b).production();
				if (replacing <= production) replacing = production;
			}
		} else {
			quarters = plus(quarters, bldg.production());
		}
	}
	city.yields()[City::shields_net] = times(plus(quarters, replacing), city.yields()[City::shields_net]) / 4;
}

// The rates are the owner's in tenths, rounded, the luxury's given way to the
// science's where the two would take more than there is; a building of a 50%
// bonus adds one half to its kind, and a wonder that doubles science in the
// city two.
void recompute_commerce(rc::Cpu& c, City city) {
	int32_t tourism = 0;
	const int32_t tiles = city.tile_yields()[commerce];
	for (int32_t b = 0; b < building_count(c); ++b)
		if (direct<has_improvement>(c, city, b, true))
			tourism = plus(tourism, static_cast<int32_t>(method_at(c, 0, civ3_city_tourism, city.addr, {u32(b)})));
	const int32_t total = plus(tourism, tiles);
	const int32_t corruption = direct<corrupted_yield>(c, city, total, false);
	city.yields()[City::corruption] = corruption;
	const int32_t net = minus(total, corruption);
	city.yields()[City::commerce_net] = net;
	const int32_t luxury_rate = owner_field<int32_t>(c, city, globals::players_luxury_rate);
	city.yields()[City::luxury] = plus(times(luxury_rate, net), 5) / rate_tenths;
	const int32_t science_rate = owner_field<int32_t>(c, city, globals::players_science_rate);
	const int32_t science = plus(times(science_rate, net), 5) / rate_tenths;
	city.yields()[City::science] = science;
	if (plus(science, city.yields()[City::luxury]) > net) city.yields()[City::luxury] = minus(net, science);

	int32_t luxury_factor = base_factor, science_factor = base_factor, tax_factor = base_factor;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!direct<has_improvement>(c, city, b, true) || obsolete(c, 0, city, b)) continue;
		const uint32_t flags = building(c, b).flags();
		if (flags & Building::luxury_50) ++luxury_factor;
		if (flags & Building::research_50) ++science_factor;
		if (flags & Building::tax_50) ++tax_factor;
	}
	city.yields()[City::tax] =
		minus(minus(city.yields()[City::commerce_net], city.yields()[City::science]), city.yields()[City::luxury]);
	const int32_t wonders = direct<players::count_wonders_with_flag>(c, owner(c, city), doubles_research, city);
	science_factor = plus(science_factor, times(wonders, 2));
	city.yields()[City::luxury] = times(luxury_factor, city.yields()[City::luxury]) / 2;
	city.yields()[City::science] = times(science_factor, city.yields()[City::science]) / 2;
	city.yields()[City::tax] = times(tax_factor, city.yields()[City::tax]) / 2;
	city.yields()[City::tax] += static_cast<int32_t>(call_method(c, civ3_city_wealth_income, city.addr));
	for (uint32_t k = City::luxury; k <= City::tax; ++k)
		if (city.yields()[k] < 0) city.yields()[k] = 0;
	city.yields()[City::commerce_net] =
		plus(plus(city.yields()[City::tax], city.yields()[City::science]), city.yields()[City::luxury]);

	for (uint32_t k = City::specialist_luxury; k <= City::specialist_tax; ++k) city.yields()[k] = 0;
	for (int32_t i = 0; i <= city.citizens().last(); ++i) {
		const Citizen z = citizen_at(c, city, i);
		if (!z || z.status() != 0) continue;
		const civ3::biq::Citizen type = citizen_type(c, z.worker_type());
		city.yields()[City::specialist_luxury] += type.luxury();
		city.yields()[City::specialist_science] += type.research();
		city.yields()[City::specialist_tax] += type.tax();
	}
}

// The two counts are locals 8 and 4 below the entry esp, whose addresses the
// callees that add to them get, and the calls are below them: `happy` is the
// faces that make citizens happy (content ones, then unhappy ones) or, below
// 0, unhappy, `content` those that make unhappy citizens content or, below
// 0, happy ones content.
void recompute_happiness(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 8;
	const gaddr<int32_t> happy_at(c.esp - 8), content_at(c.esp - 4);
	Field<int32_t> happy(c.mem, happy_at.addr), content(c.mem, content_at.addr);
	using Mood = Citizen::Mood;
	happy = 0;
	content = 0;
	method_at(c, depth, civ3_city_set_base_moods, city.addr);
	direct_at<add_happiness_from_buildings>(c, depth, city, content_at, happy_at);
	if (city.draft_unhappy_turns() > 0) {
		const int32_t faces = plus(quotient(c, minus(city.draft_unhappy_turns(), 1),
		                                    rule(c, globals::scenario_draft_turn_penalty), "city_recompute_happiness"),
		                           1);
		happy -= faces;
		city.unhappiness()[City::unhappy_draft] += static_cast<uint8_t>(faces);
	}
	if (static_cast<int32_t>(method_at(c, depth, civ3_city_resisting_citizens, city.addr, {any})) <= 0) {
		const int32_t police = static_cast<int32_t>(
			call_at(c, depth, civ3_count_units_at, {u32(city.x()), u32(city.y()), police_filter, any, 0, any}));
		const int32_t limit =
			government(c, owner_field<int32_t>(c, city, globals::players_government)).military_police_limit();
		content += limit < 0 || police < 0 ? 0 : police > limit ? limit : police;
	}
	const int32_t specialists =
		static_cast<int32_t>(method_at(c, depth, civ3_city_specialist_commerce, city.addr, {0, 0}));
	const int32_t luxury =
		plus(specialists, static_cast<int32_t>(method_at(c, depth, civ3_city_rate_commerce, city.addr, {0, 0})));
	happy += quotient(c, luxury, rule(c, globals::scenario_citizens_per_happy_face), "city_recompute_happiness");
	int32_t luxuries = 0;
	for (int32_t g = 0; g < Field<int32_t>(c.mem, globals::scenario_good_count); ++g) {
		if (!direct_at<has_resource>(c, depth, city, g)) continue;
		const uint32_t good = Field<uint32_t>(c.mem, globals::scenario_goods) + u32(g) * sizeof(biq::Resource::Layout);
		if (static_cast<uint8_t>(method_at(c, depth, civ3_resource_is_luxury, good)) && luxuries < max_luxuries)
			++luxuries;
	}
	int32_t faces = luxuries;
	if (static_cast<int32_t>(method_at(c, depth, civ3_city_count_improvements_with_flag, city.addr,
	                                   {Building::increases_luxury_trade})) > 0)
		faces = Field<int32_t>(c.mem, globals::marketplace_luxury_faces + 4 * u32(luxuries));
	const int32_t propaganda = city.propaganda_unhappy();
	city.unhappiness()[City::unhappy_propaganda] += static_cast<uint8_t>(propaganda);
	happy += minus(faces, propaganda);
	if (city.rush_unhappy_turns() > 0) {
		const int32_t rushed = plus(quotient(c, minus(city.rush_unhappy_turns(), 1),
		                                     rule(c, globals::scenario_riot_chance), "city_recompute_happiness"),
		                            1);
		happy -= rushed;
		city.unhappiness()[City::unhappy_oppression] += static_cast<uint8_t>(rushed);
	}
	method_at(c, depth, civ3_city_add_war_happiness, city.addr, {content_at.addr, happy_at.addr});
	method_at(c, depth, civ3_city_add_war_weariness, city.addr, {content_at.addr, happy_at.addr});
	method_at(c, depth, civ3_city_add_nationality_unhappiness, city.addr, {content_at.addr, happy_at.addr});

	const auto moods = [&](int32_t n, Mood from, Mood to) {
		return static_cast<int32_t>(method_at(c, depth, civ3_city_change_moods, city.addr, {u32(n), u32(from), u32(to)}));
	};
	// The faces that make citizens happier go to the content first, half as
	// many again to the unhappy, and one unhappy citizen is made content where
	// that leaves one face over; those that make them unhappier the same way
	// round.
	const auto spread = [&](int32_t n, Mood towards, Mood away) {
		const int32_t first = moods(n, Citizen::content, towards);
		const int32_t second = moods(minus(n, first) / 2, away, towards);
		if (n > plus(first, times(second, 2))) moods(1, away, Citizen::content);
	};
	int32_t a = happy, b = content;
	if (a >= 0 && b <= 0) {
		if (a > negated(b)) {
			a = plus(a, b);
			b = 0;
		} else {
			b = plus(b, a);
			a = 0;
		}
		spread(a, Citizen::happy, Citizen::unhappy);
		moods(negated(b), Citizen::happy, Citizen::content);
	} else if (a <= 0 && b >= 0) {
		if (b > negated(a)) {
			b = plus(b, a);
			a = 0;
		} else {
			a = plus(a, b);
			b = 0;
		}
		spread(negated(a), Citizen::unhappy, Citizen::happy);
		moods(b, Citizen::unhappy, Citizen::content);
	} else if (a > 0) {
		moods(b, Citizen::unhappy, Citizen::content);
		spread(a, Citizen::happy, Citizen::unhappy);
	} else {
		moods(negated(b), Citizen::happy, Citizen::content);
		spread(negated(a), Citizen::unhappy, Citizen::happy);
	}

	// The causes of unhappiness as percentages of their sum, once a citizen
	// is unhappy, through the x87 as the original's float arithmetic.
	int32_t unhappy_citizens = 0;
	for (int32_t i = 0; i <= city.citizens().last(); ++i) {
		const Citizen z = citizen_at(c, city, i);
		if (z && z.mood() == Citizen::unhappy) ++unhappy_citizens;
	}
	const auto causes = city.unhappiness();
	if (unhappy_citizens == 0) {
		for (uint32_t k = 0; k < City::unhappy_causes; ++k) causes[k] = 0;
		return;
	}
	int32_t sum = 0;
	for (uint32_t k = 0; k < City::unhappy_causes; ++k) sum = plus(sum, causes[k]);
	if (sum == 0) return;
	rc::fpush(c, static_cast<double>(sum));
	for (uint32_t k = 0; k < City::unhappy_causes; ++k) {
		rc::fpush(c, static_cast<double>(causes[k].get()));
		rc::farith(c, 0, FST(1), '/', false);
		rc::farith(c, 0, rc::ldf32(c.mem, globals::float_100), '*', false);
		causes[k] = static_cast<uint8_t>(direct_at<crt::_ftol>(c, depth));
	}
	rc::fpop(c);
}

// The capital, its distance and the reducers decide the share: the
// corruption of a government of each kind goes by the distance to the
// capital or the nearest wonder that reduces corruption (in quarters of the
// distance, or a quarter of the map's size), more without a trade route to
// the capital, at least 2 and at most a quarter of the map's size, halved for
// each reducer; and by how many of the owner's cities are nearer the capital
// than this one (half the owner's cities for communal), beyond the optimal
// number. The citizens' corruption takes from it, the difficulty scales it,
// and it is at most the share of nine tenths the reducers leave.
int32_t corrupted_yield(rc::Cpu& c, City city, int32_t yield, bool reduced) {
	const char* fn = "city_compute_corrupted_yield";
	if (yield <= 0) return 0;
	if (reduced && (city.status() & status_1) == status_1) return yield;
	const City capital = city_of(c, owner_field<int32_t>(c, city, globals::players_capital));
	if (!capital) return 0;
	const int32_t gov = owner_field<int32_t>(c, city, globals::players_government);
	const int32_t kind = government(c, gov).corruption();
	if (kind == catastrophic) return yield;

	int32_t reducers = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!direct<has_improvement>(c, city, b, true) || direct<improvement_obsolete>(c, city, b)) continue;
		if (building(c, b).flags() & Building::reduces_city_corruption) ++reducers;
	}
	if (city.id() == owner_field<int32_t>(c, city, globals::players_capital)) reducers = plus(reducers, capital_reducers);
	const int32_t world = optimal_cities(c);
	int32_t optimal = direct<players::optimal_city_count>(c, owner(c, city));
	optimal = plus(optimal, times(world, reducers) / 4);
	if (reduced && (city.status() & status_2)) optimal = plus(optimal, world / 4);

	const Map map = the_map(c);
	const int32_t capital_distance = direct<map::distance>(c, map, capital.x(), capital.y(), city.x(), city.y());
	int32_t distance = capital_distance;
	for (int32_t b = 0; b < building_count(c); ++b) {
		const Building bldg = building(c, b);
		const int32_t required = bldg.required_government();
		if ((required != gov && required != -1) || !(bldg.small_wonder_flags() & reduces_corruption)) continue;
		City wonder{c, 0};
		const uint32_t kinds = bldg.characteristics();
		if (kinds & Building::small_wonder) {
			wonder = city_of(c, owner_array<int32_t>(c, city, globals::players_small_wonder_cities)[u32(b)]);
		} else if (kinds & Building::wonder) {
			wonder = city_of(c, direct<game::wonder_city>(c, the_game(c), b));
			if (wonder && wonder.owner() != city.owner()) wonder = City{c, 0};
		}
		if (!wonder) continue;
		if (wonder == city) reducers = plus(reducers, wonder_reducers);
		const int32_t d = direct<map::distance>(c, map, wonder.x(), wonder.y(), city.x(), city.y());
		if (d < distance) distance = d;
	}

	const int32_t quarter = plus(map.height(), map.width()) / 4;
	int32_t share = quarter;
	switch (kind) {
	case minimal: share = times(distance, 3) / 4; break;
	case nuisance:
	case problematic: share = distance; break;
	case rampant: share = times(distance, 3) / 2; break;
	case communal: share = quarter / 4; break;
	default: break;
	}
	const int32_t capital_id = owner_field<int32_t>(c, city, globals::players_capital);
	if (capital_id == -1 ||
	    !direct<trade_net::connected>(c, TradeNet(c, globals::trade_net), city,
	                                  City{c, direct<id_list::object>(c, the_city_list(c), capital_id)},
	                                  static_cast<int32_t>(city.owner())))
		share = times(share, 5) / 4;
	const int32_t most = plus(map.height(), map.width()) / 4;
	if (most < 2 || share < 2) share = 2;
	else if (share > most) share = most;
	if (reduced && (city.status() & status_2)) share = plus(share, 1) / 2;
	for (int32_t r = reducers; r > 0; --r) share = plus(share, 1) / 2;
	const int32_t scaled = times(share, yield);

	int32_t nearer = 0;
	if (kind == communal) {
		nearer = owner_field<int32_t>(c, city, globals::players_city_count) / 2;
	} else {
		const IdList cities = the_city_list(c);
		for (int32_t id = 0; id <= cities.last(); ++id) {
			const City other = city_of(c, id);
			if (!other || other.owner() != city.owner() || other == city) continue;
			if (nearer_capital(c, other, city, capital, capital_distance)) ++nearer;
		}
	}
	if (nearer >= optimal) nearer = minus(times(nearer, 2), optimal);
	const int32_t divisor = times(quarter, optimal);
	const int32_t numerator =
		plus(plus(times(quarter, plus(times(nearer, yield), 1) / 2), times(scaled, optimal)), divisor / 2);
	int32_t corruption = quotient(c, numerator, divisor, fn);

	int32_t specialists = 0;
	for (int32_t i = 0; i <= city.citizens().last(); ++i) {
		const Citizen z = citizen_at(c, city, i);
		if (z && z.status() == 0) specialists = plus(specialists, citizen_type(c, z.worker_type()).corruption());
	}
	corruption = specialists < corruption ? minus(corruption, specialists) : 0;
	const int32_t level = owner_field<int32_t>(c, city, globals::players_difficulty);
	corruption = times(difficulty(c, level).corruption_percent(), corruption) / 100;
	const int32_t left = minus(cap_tenths, reducers);
	const int32_t cap = times(left < 0 ? 0 : left, yield) / 10;
	if (cap < 0 || corruption < 0) return 0;
	return corruption > cap ? cap : corruption;
}

// `content` counts the faces of the buildings' contentment (the second
// argument the original takes and never reads): a wonder counts where its
// government allows it and it is not obsolete for the owner, and a building
// that its owner's other cities have adds the effect it has on all cities,
// once per other city (or per city of the continent, for a building of
// continental effects). A wonder that doubles a building's happiness
// doubles each.
void add_happiness_from_buildings(rc::Cpu& c, City city, gaddr<int32_t> content_at, gaddr<int32_t>) {
	Field<int32_t> content(c.mem, content_at.addr);
	for (int32_t b = 0; b < building_count(c); ++b) {
		const Player p = owner(c, city);
		const auto doubled = [&](int32_t v) {
			return direct<players::has_wonder_doubling_happiness_of>(c, owner(c, city), b) ? times(v, 2) : v;
		};
		if (building(c, b).characteristics() & Building::wonder) {
			const int32_t required = building(c, b).required_government();
			if (required != -1 && required != p.government()) continue;
			const int32_t tech = building(c, b).obsolete_by();
			if (tech != -1 && direct<players::has_tech>(c, p, tech)) continue;
		}
		int32_t others = owner_array<int16_t>(c, city, globals::players_building_counts)[u32(b)];
		if (direct<has_improvement>(c, city, b, true) && !obsolete(c, 0, city, b)) {
			--others;
			if (const int32_t h = building(c, b).happy(); h > 0) content += doubled(h);
			if (const int32_t u = building(c, b).unhappy(); u > 0) {
				const int32_t v = doubled(u);
				content -= v;
				city.unhappiness()[City::unhappy_this_city_improvements] += static_cast<uint8_t>(v);
			}
		}
		if (others == 0) continue;
		if (building(c, b).characteristics() & Building::continental_mood_effects)
			others = static_cast<int32_t>(method_at(c, 0, civ3_city_count_on_continent, city.addr, {u32(b)}));
		if (const int32_t h = times(building(c, b).happy_all_cities(), others); h > 0) content += doubled(h);
		if (const int32_t u = times(building(c, b).unhappy_all_cities(), others); u > 0) {
			const int32_t v = doubled(u);
			content -= v;
			city.unhappiness()[City::unhappy_other_city_improvements] += static_cast<uint8_t>(v);
		}
	}
}

} // namespace civ3::cities

namespace civ3::players {

// Of the world size's optimal number: an eighth more for each small wonder
// that reduces corruption (all of it under communal corruption), a quarter
// more for a civilization of the trait, more for the government's kind of
// corruption and for an AI at the higher difficulties, scaled by the
// player's difficulty, and at least 1.
int32_t optimal_city_count(rc::Cpu& c, Player p) {
	const int32_t world = optimal_cities(c);
	const int32_t kind = government(c, p.government()).corruption();
	const int32_t wonders = direct<count_wonders_with_small_flag>(c, p, reduces_corruption, City{c, 0});
	int32_t n = plus(world, times(times(wonders, world), 3) / (kind != communal ? 8 : 1));
	const biq::Civilization civ = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(p.race())];
	if (static_cast<uint8_t>(civ.call_virtual(c, biq::Civilization::has_trait, {optimal_cities_trait})))
		n = plus(n, world / 4);
	switch (government(c, p.government()).corruption()) {
	case minimal:
	case nuisance: n = plus(n, world / 8); break;
	case problematic: n = plus(n, world / 16); break;
	case communal: n = plus(n, times(world, 2)); break;
	default: break;
	}
	const Game game = the_game(c);
	if (!(game.human_players() & 1u << (u32(p.id()) & 31))) {
		const int32_t level = game.difficulty();
		if (level > 4) n = plus(n, world / 2);
		else if (level > 3) n = plus(n, world / 4);
		else if (level > 2) n = plus(n, world / 8);
	}
	n = times(difficulty(c, p.difficulty()).optimal_cities_percent(), n) / 100;
	return n < 1 ? 1 : n;
}

} // namespace civ3::players

CIV3_ADAPTER(city_tile_yield_at, civ3::cities::tile_yield_at);
CIV3_ADAPTER(city_recompute_yields_and_happiness, civ3::cities::recompute_yields_and_happiness);
CIV3_ADAPTER(city_recompute_production, civ3::cities::recompute_production);
CIV3_ADAPTER(city_recompute_commerce, civ3::cities::recompute_commerce);
CIV3_ADAPTER(city_recompute_happiness, civ3::cities::recompute_happiness);
CIV3_ADAPTER(city_compute_corrupted_yield, civ3::cities::corrupted_yield);
CIV3_ADAPTER(city_add_happiness_from_buildings, civ3::cities::add_happiness_from_buildings);
CIV3_ADAPTER(player_optimal_city_count, civ3::players::optimal_city_count);

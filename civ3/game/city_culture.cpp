// A city's culture (civ3/include/civ3/game/city.h): what its buildings earn
// it a turn, and what it and each of its buildings gather.
//
// The owner's culture is the player's Culture object, which the original
// reads at an address of its own (players_culture) indexed by the owner.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/culture.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/territory.h"
#include "civ3/override.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(culture_building_points);
CIV3_HAND_WRITTEN(city_count_citizens_of_race);
CIV3_HAND_WRITTEN(city_citizen_count);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(player_leader_gender);
CIV3_HAND_WRITTEN(government_leader_title);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_HAND_WRITTEN(map_view_refresh);
CIV3_HAND_WRITTEN(main_screen_tile_on_screen);

namespace {

using civ3::City;
using civ3::Field;
using civ3::biq::Building;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(civ3::Player::Layout);
// The government whose cities gather no culture (GOVT corruption, C3X's
// catastrophic: anarchy's in Conquests).
constexpr int32_t catastrophic = 4;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t positive(int32_t v) { return v <= 0 ? 0 : v; }

int32_t building_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
Building building(const Cpu& c, int32_t b) {
	return civ3::Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)];
}
template <class T> Field<T> owner_field(const Cpu& c, const City& city, uint32_t first) {
	return {c.mem, first + city.owner() * player_size};
}

// The culture a building earns the city a turn, its owner's Culture's
// reckoning [likely: doubled after a thousand years, halved for a player
// of the first difficulty].
int32_t points(Cpu& c, const City& city, int32_t b) {
	return static_cast<int32_t>(civ3::method_at(c, 0, civ3_culture_building_points,
	                                            civ3::globals::players_culture + city.owner() * player_size,
	                                            {u32(b), city.addr}));
}

// Whether a building it has earns culture: not obsolete for its owner, or a
// wonder. The original asks improvement_obsolete in update_culture and
// inlines its test elsewhere.
bool earns(Cpu& c, const City& city, int32_t b, bool inline_test) {
	if (!civ3::direct<civ3::cities::has_improvement>(c, city, b, true)) return false;
	bool obsolete;
	if (inline_test) {
		const int32_t tech = building(c, b).obsolete_by();
		obsolete = tech >= 0 && civ3::direct<civ3::players::has_tech>(c, civ3::player(c, city.owner()), tech);
	} else {
		obsolete = civ3::direct<civ3::cities::improvement_obsolete>(c, city, b);
	}
	return !obsolete || (building(c, b).characteristics() & Building::wonder);
}

// The income from its buildings, never below 0 as it adds.
void add_income(Cpu& c, const City& city, bool inline_test) {
	city.culture_income() = 0;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!earns(c, city, b, inline_test)) continue;
		const int32_t income = city.culture_income();
		city.culture_income() = positive(plus(points(c, city, b), income));
	}
}

} // namespace

namespace civ3::cities {

void recompute_culture_income(rc::Cpu& c, City city) { add_income(c, city, true); }

// A xenophobic government's city gathers none while fewer than 51% of its
// citizens are of its owner's race (the x87's compare, as the original's).
// Each building's own culture grows by what it earns (its owner's reckoning
// again), and the city's culture of its owner by the income.
void update_culture(rc::Cpu& c, City city) {
	add_income(c, city, false);
	const biq::Government gov = Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(
		owner_field<int32_t>(c, city, globals::players_government))];
	if (gov.corruption() == catastrophic) return;
	if (gov.xenophobic()) {
		const uint32_t race = u32(owner_field<int32_t>(c, city, globals::players_race));
		const int32_t natives = static_cast<int32_t>(method_at(c, 0, civ3_city_count_citizens_of_race, city.addr, {race}));
		const int32_t citizens = static_cast<int32_t>(call_method(c, civ3_city_citizen_count, city.addr));
		if (citizens > 0) {
			rc::fpush(c, static_cast<double>(natives));
			rc::farith(c, 0, static_cast<double>(citizens), '/', false);
			rc::fcom(c, FST(0), rc::ldf32(c.mem, globals::float_0_51));
			rc::fpop(c);
			if (c.fpu.sw & 0x0100) return;
		}
	}
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!earns(c, city, b, true)) continue;
		const int32_t culture = city.buildings().entries()[u32(b)].culture();
		const int32_t earned = points(c, city, b);
		city.buildings().entries()[u32(b)].culture() = plus(earned, culture);
	}
	city.culture()[city.owner()] = positive(plus(city.culture()[city.owner()], city.culture_income()));
	method_at(c, 0, civ3_city_recompute_cultural_level, city.addr, {0, 0, 0});
}

// Its cultural level, by its owner's culture in it: 1, and one more for
// each power of the border factor it reaches, up to 6. Where it changed (or
// with `force`), kept, the map's borders recomputed and the view refreshed
// (but with `keep_borders`), its tiles worked anew where both levels are
// at most 2, and the map redrawn where its new reach is on the screen.
// Unless forced or quiet, the screen's player hears of a city's borders
// growing (the popup the first time outside a network game, the map's
// messages after) or shrinking.
void recompute_cultural_level(rc::Cpu& c, City city, bool force, bool quiet, bool keep_borders) {
	constexpr uint32_t depth = 0x14;
	constexpr uint32_t none = 0xFFFFFFFFu;
	// The players' flag that the screen's player has seen the borders' popup.
	constexpr uint32_t borders_told = 8;
	constexpr int32_t most_levels = 6;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const int32_t factor = Field<int32_t>(c.mem, globals::scenario_border_factor);
	int32_t level = 1;
	for (int32_t needed = factor; level < most_levels; ++level, needed = static_cast<int32_t>(static_cast<uint32_t>(needed) * static_cast<uint32_t>(factor)))
		if (city.culture()[city.owner()] < needed) break;
	const int32_t old = city.culture_level();
	if (!force && level == old) return;
	city.culture_level() = level;
	const auto x = static_cast<uint32_t>(int32_t{city.x()}), y = static_cast<uint32_t>(int32_t{city.y()});
	if (!keep_borders) {
		direct_at<territory::recompute_borders>(c, depth, the_map(c));
		method_at(c, depth, civ3_map_view_refresh, globals::map_view, {x, y, static_cast<uint32_t>(level)});
	}
	if (old <= 2 && level <= 2) virtual_at(c, depth, city.addr, City::assign_citizens, {1});
	const int32_t screen = Field<int32_t>(c.mem, globals::screen_player);
	const auto message = [&](uint32_t key) {
		method_at(c, depth, civ3_main_screen_map_message, globals::main_screen, {x, y, key, 1});
	};
	if (!force && !quiet && int32_t{city.owner()} == screen) {
		if (level > old) {
			Field<uint32_t> flags(c.mem, globals::players_flags + static_cast<uint32_t>(screen) * sizeof(Player::Layout));
			if ((flags & borders_told) || static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
				message(globals::str_culture_border);
			} else {
				const uint8_t own = city.owner();
				const int32_t government = Field<int32_t>(c.mem, globals::players_government + own * sizeof(Player::Layout));
				const uint32_t gender = method_at(c, depth, civ3_player_leader_gender, player(c, own).addr, {none, none});
				const uint32_t title = method_at(c, depth, civ3_government_leader_title, globals::leader_titles,
				                                 {static_cast<uint32_t>(government), gender});
				call_at(c, depth, civ3_text_param_string, {0, title, none, none});
				call_at(c, depth, civ3_text_param_string, {1, city.name().addr, none, none});
				// The popup's flag of a network game, which it is not here.
				const uint32_t networked = static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) ? 0x4000u : 0u;
				virtual_at(c, depth, popup, Popup::text_slot,
				           {globals::script_path, globals::str_culture_border_verbose, none, 0, networked, 0});
				method_at(c, depth, civ3_popup_show, popup, {0, 0});
				flags |= borders_told;
			}
		} else {
			message(globals::str_culture_border_over);
		}
	}
	const int32_t reach = level > old ? level : old;
	if (static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_tile_on_screen, globals::main_screen,
	                                   {x, y, static_cast<uint32_t>(-reach), static_cast<uint32_t>(-reach)})))
		Field<uint8_t>(c.mem, globals::map_redraw) = 1;
}

} // namespace civ3::cities

namespace civ3::culture {

// The ratio of the two in a hundred, rounded on the x87 at the guest's
// precision, and the CULT record of the largest ratio_percent it reaches,
// the first among equals; else the scenario's lowest, or 0.
int32_t opinion(rc::Cpu& c, int32_t mine, int32_t theirs) {
	rc::fpush(c, static_cast<double>(mine));
	rc::farith(c, 0, rc::ldf32(c.mem, globals::float_100), '*', false);
	rc::farith(c, 0, static_cast<double>(theirs), '/', false);
	rc::farith(c, 0, rc::ldf32(c.mem, globals::float_half), '+', false);
	const auto ratio = static_cast<int32_t>(direct<crt::_ftol>(c));
	const Scenario s = the_scenario(c);
	int32_t best = -1;
	for (int32_t i = 0; i < s.culture_count(); ++i) {
		const int32_t r = s.cultures()[u32(i)].ratio_percent();
		if (best != -1 && r <= s.cultures()[u32(best)].ratio_percent()) continue;
		if (ratio >= r) best = i;
	}
	if (best != -1) return best;
	best = s.lowest_culture_ratio_index();
	return best == -1 ? 0 : best;
}

// The original adds the cities' income through the city list inlined.
void add_turn(rc::Cpu& c, Culture self) {
	const int32_t p = self.owner();
	const biq::Government gov = Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(
		Field<int32_t>(c.mem, globals::players_government + u32(p) * player_size))];
	if (gov.corruption() == catastrophic) return;
	self.per_turn() = 0;
	const IdList cities = the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (city && int32_t{city.owner()} == p) self.per_turn() = plus(self.per_turn(), city.culture_income());
	}
	self.per_turn() = positive(self.per_turn());
	const int32_t total = plus(self.total(), self.per_turn());
	self.total() = total < 0 ? 0 : total;
	self.level() = direct<biq::rules::culture_level>(c, the_scenario(c).rules(), self.total());
}

} // namespace civ3::culture

CIV3_ADAPTER(city_recompute_culture_income, civ3::cities::recompute_culture_income);
CIV3_ADAPTER(city_update_culture, civ3::cities::update_culture);
CIV3_ADAPTER(culture_opinion, civ3::culture::opinion);
CIV3_ADAPTER(culture_add_turn, civ3::culture::add_turn);
CIV3_ADAPTER(city_recompute_cultural_level, civ3::cities::recompute_cultural_level);

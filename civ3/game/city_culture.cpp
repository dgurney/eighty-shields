// A city's culture (civ3/include/civ3/game/city.h): what its buildings earn
// it a turn, and what it and each of its buildings gather.
//
// The owner's culture is the player's Culture object, which the original
// reads at an address of its own (players_culture) indexed by the owner.

#include "civ3/net/screen_views.h"
#include "civ3/ui/animator.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/game/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/culture.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/territory.h"
#include "civ3/ui/popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_culture_border, "CULTUREBORDER");
CIV3_STRING(str_culture_border_over, "CULTUREBORDEROVER");
CIV3_STRING(str_culture_border_verbose, "CULTUREBORDERVERBOSE");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Field;
using civ3::biq::Building;
using rc::Cpu;

// The government whose cities gather no culture (GOVT corruption, C3X's
// catastrophic: anarchy's in Conquests).
constexpr int32_t catastrophic = 4;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t positive(int32_t v) { return v <= 0 ? 0 : v; }

int32_t building_count(const Cpu& c) { return civ3::the_scenario(c).building_count(); }
Building building(const Cpu& c, int32_t b) {
	return civ3::the_scenario(c).buildings()[u32(b)];
}

// The culture a building earns the city a turn, its owner's Culture's
// reckoning [likely: doubled after a thousand years, halved for a player
// of the first difficulty].
int32_t points(Cpu& c, const City& city, int32_t b) {
	return civ3::direct_at<civ3::culture::building_points>(c, 0,
		civ3::player(c, city.owner()).culture(), b, civ3::City(c, city.addr));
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
	const biq::Government gov = civ3::the_scenario(c).governments()[u32(
		civ3::player(c, city.owner()).government())];
	if (gov.corruption() == catastrophic) return;
	if (gov.xenophobic()) {
		const uint32_t race = u32(civ3::player(c, city.owner()).race());
		const int32_t natives = civ3::direct_at<civ3::cities::count_citizens_of_race>(c, 0,
			civ3::City(c, city.addr), static_cast<int32_t>(race));
		const int32_t citizens = civ3::direct<civ3::cities::citizen_count>(c,
			civ3::City(c, city.addr));
		if (citizens > 0) {
			const double share = static_cast<double>(natives) / static_cast<double>(citizens);
			if (share < static_cast<double>(::civ3::source_literals::float_0_51.get())) return;
		}
	}
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!earns(c, city, b, true)) continue;
		const int32_t culture = city.buildings().entries()[u32(b)].culture();
		const int32_t earned = points(c, city, b);
		city.buildings().entries()[u32(b)].culture() = plus(earned, culture);
	}
	city.culture()[city.owner()] = positive(plus(city.culture()[city.owner()], city.culture_income()));
	civ3::direct_at<civ3::cities::recompute_cultural_level>(c, 0, civ3::City(c, city.addr), false, false, false);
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
	const uint32_t popup = civ3::direct_at<civ3::ui::get_popup_form>(c, depth).addr;
	const int32_t factor = civ3::the_scenario(c).rules().border_factor();
	int32_t level = 1;
	for (int32_t needed = factor; level < most_levels; ++level, needed = static_cast<int32_t>(static_cast<uint32_t>(needed) * static_cast<uint32_t>(factor)))
		if (city.culture()[city.owner()] < needed) break;
	const int32_t old = city.culture_level();
	if (!force && level == old) return;
	city.culture_level() = level;
	const auto x = static_cast<uint32_t>(int32_t{city.x()}), y = static_cast<uint32_t>(int32_t{city.y()});
	if (!keep_borders) {
		direct_at<territory::recompute_borders>(c, depth, the_map(c));
		civ3::direct_at<civ3::ui::map_view_refresh>(c, depth, civ3::net::screens::map_view(c),
			static_cast<int32_t>(x), static_cast<int32_t>(y), level);
	}
	if (old <= 2 && level <= 2) city.assign_citizens_at(c, depth, 1);
	const int32_t screen = civ3::the_main_screen(c).screen_player();
	const auto message = [&](uint32_t key) {
		civ3::direct_at<civ3::ui::main_screen_map_message>(c, depth, civ3::the_main_screen(c),
			static_cast<int32_t>(x), static_cast<int32_t>(y), key, 1);
	};
	if (!force && !quiet && int32_t{city.owner()} == screen) {
		if (level > old) {
			Field<uint32_t> flags = civ3::player(c, screen).flags();
			if ((flags & borders_told) || static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth))) {
				message(::source_literals::str_culture_border.ptr().addr);
			} else {
				const uint8_t own = city.owner();
				const int32_t government = civ3::player(c, own).government();
				const int32_t gender = direct_at<civ3::players::leader_gender>(c, depth + 8, player(c, own));
				const uint32_t title = civ3::direct_at<civ3::biq::government::leader_title>(c, depth,
					civ3::biq::government::leader_title_receiver(c).addr, government, static_cast<int32_t>(gender)).addr;
				civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, title, static_cast<int32_t>(none),
					static_cast<int32_t>(none));
				civ3::direct_at<civ3::engine::text_param_string>(c, depth, 1, city.name().addr,
					static_cast<int32_t>(none), static_cast<int32_t>(none));
				// The popup's flag of a network game, which it is not here.
				const uint32_t networked = static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) ? 0x4000u : 0u;
				civ3::Popup(c, popup).set_script_text_at(c, depth, civ3::gaddr<const char>(civ3::script_path(c).addr), ::source_literals::str_culture_border_verbose.ptr(), -1, 0, networked, 0);
				civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup), 0, 0);
				flags |= borders_told;
			}
		} else {
			message(::source_literals::str_culture_border_over.ptr().addr);
		}
	}
	const int32_t reach = level > old ? level : old;
	if (civ3::direct_at<civ3::ui::main_screen_tile_on_screen>(c, depth,
		civ3::the_main_screen(c), static_cast<int32_t>(x), static_cast<int32_t>(y), -reach, -reach))
		civ3::the_animator(c).map_redraw() = 1;
}

} // namespace civ3::cities

namespace civ3::culture {

// The ratio of the two in a hundred, rounded and truncated, and the CULT
// record of the largest ratio_percent it reaches, the first among equals;
// else the scenario's lowest, or 0.
int32_t opinion(rc::Cpu& c, gaddr<void>, int32_t mine, int32_t theirs) {
	const double pct = static_cast<double>(mine) * static_cast<double>(::civ3::source_literals::float_100.get()) /
	                   static_cast<double>(theirs) +
	                   static_cast<double>(::civ3::source_literals::float_half.get());
	const int32_t ratio = civ3::ftol(pct);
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
	const biq::Government gov = civ3::the_scenario(c).governments()[u32(
		civ3::player(c, p).government())];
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

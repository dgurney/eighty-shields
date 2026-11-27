// City and player culture accumulation and border expansion.

#include "civ3/net/screen_views.h"
#include "civ3/ui/animator.h"
#include "civ3/engine/snippets.h"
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

constexpr int32_t catastrophic = 4;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t positive(int32_t v) { return v <= 0 ? 0 : v; }

int32_t building_count() { return civ3::the_scenario().building_count(); }
Building building(int32_t b) {
	return civ3::the_scenario().buildings()[u32(b)];
}

int32_t points(const City& city, int32_t b) {
	return civ3::culture::building_points(civ3::player(city.owner()).culture(), b, city);
}

bool earns(const City& city, int32_t b) {
	if (!civ3::cities::has_improvement(city, b, true)) return false;
	return !civ3::cities::improvement_obsolete(city, b) || (building(b).characteristics() & Building::wonder);
}

void add_income(const City& city) {
	city.culture_income() = 0;
	for (int32_t b = 0; b < building_count(); ++b) {
		if (!earns(city, b)) continue;
		const int32_t income = city.culture_income();
		city.culture_income() = positive(plus(points(city, b), income));
	}
}

} // namespace

namespace civ3::cities {

void recompute_culture_income(City city) { add_income(city); }

void update_culture(City city) {
	add_income(city);
	const biq::Government gov = civ3::the_scenario().governments()[u32(
		civ3::player(city.owner()).government())];
	if (gov.corruption() == catastrophic) return;
	if (gov.xenophobic()) {
		const uint32_t race = u32(civ3::player(city.owner()).race());
		const int32_t natives = civ3::cities::count_citizens_of_race(city, static_cast<int32_t>(race));
		const int32_t citizens = civ3::cities::citizen_count(city);
		if (citizens > 0) {
			const double share = static_cast<double>(natives) / static_cast<double>(citizens);
			if (share < static_cast<double>(::civ3::source_literals::float_0_51.get())) return;
		}
	}
	for (int32_t b = 0; b < building_count(); ++b) {
		if (!earns(city, b)) continue;
		const int32_t culture = city.buildings().entries()[u32(b)].culture();
		const int32_t earned = points(city, b);
		city.buildings().entries()[u32(b)].culture() = plus(earned, culture);
	}
	city.culture()[city.owner()] = positive(plus(city.culture()[city.owner()], city.culture_income()));
	civ3::cities::recompute_cultural_level(city, false, false, false);
}

void recompute_cultural_level(City city, bool force, bool quiet, bool keep_borders) {
	constexpr uint32_t none = 0xFFFFFFFFu;
	constexpr uint32_t borders_told = 8;
	constexpr int32_t most_levels = 6;
	const Popup popup(civ3::ui::get_popup_form());
	const int32_t factor = civ3::the_scenario().rules().border_factor();
	int32_t level = 1;
	for (int32_t needed = factor; level < most_levels; ++level, needed = static_cast<int32_t>(static_cast<uint32_t>(needed) * static_cast<uint32_t>(factor)))
		if (city.culture()[city.owner()] < needed) break;
	const int32_t old = city.culture_level();
	if (!force && level == old) return;
	city.culture_level() = level;
	const auto x = static_cast<uint32_t>(int32_t{city.x()}), y = static_cast<uint32_t>(int32_t{city.y()});
	if (!keep_borders) {
		territory::recompute_borders(the_map());
		civ3::ui::map_view_refresh(civ3::net::screens::map_view(), static_cast<int32_t>(x), static_cast<int32_t>(y), level);
	}
	if (old <= 2 && level <= 2) city.assign_citizens(1);
	const int32_t screen = civ3::the_main_screen().screen_player();
	const auto message = [&](gaddr<const char> key) {
		civ3::ui::main_screen_map_message(civ3::the_main_screen(), static_cast<int32_t>(x), static_cast<int32_t>(y), key, 1);
	};
	if (!force && !quiet && int32_t{city.owner()} == screen) {
		if (level > old) {
			Field<uint32_t> flags = civ3::player(screen).flags();
			if ((flags & borders_told) || static_cast<uint8_t>(civ3::net::is_multiplayer())) {
				message(::source_literals::str_culture_border.ptr());
			} else {
				const uint8_t own = city.owner();
				const int32_t government = civ3::player(own).government();
				const int32_t gender = civ3::players::leader_gender(player(own));
				const gaddr<char> title = civ3::biq::government::leader_title(civ3::biq::government::leader_title_receiver().ptr(), government, static_cast<int32_t>(gender));
				civ3::engine::text_param_string(0, title, static_cast<int32_t>(none), static_cast<int32_t>(none));
				civ3::engine::text_param_string(1, city.name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
				const uint32_t networked = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? 0x4000u : 0u;
				popup.set_script_text(civ3::script_path().ptr().as<const char>(), ::source_literals::str_culture_border_verbose.ptr(), -1, 0, networked, 0);
				civ3::ui::popup_show(popup, 0, 0);
				flags |= borders_told;
			}
		} else {
			message(::source_literals::str_culture_border_over.ptr());
		}
	}
	const int32_t reach = level > old ? level : old;
	if (civ3::ui::main_screen_tile_on_screen(civ3::the_main_screen(), static_cast<int32_t>(x), static_cast<int32_t>(y), -reach, -reach))
		civ3::the_animator().map_redraw() = 1;
}

} // namespace civ3::cities

namespace civ3::culture {

int32_t opinion(gaddr<void>, int32_t mine, int32_t theirs) {
	const double pct = static_cast<double>(mine) * static_cast<double>(::civ3::source_literals::float_100.get()) /
	                   static_cast<double>(theirs) +
	                   static_cast<double>(::civ3::source_literals::float_half.get());
	const int32_t ratio = civ3::ftol(pct);
	const Scenario s = the_scenario();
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

void add_turn(Culture self) {
	const int32_t p = self.owner();
	const biq::Government gov = civ3::the_scenario().governments()[u32(
		civ3::player(p).government())];
	if (gov.corruption() == catastrophic) return;
	self.per_turn() = 0;
	const IdList cities = the_city_list();
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (city && int32_t{city.owner()} == p) self.per_turn() = plus(self.per_turn(), city.culture_income());
	}
	self.per_turn() = positive(self.per_turn());
	const int32_t total = plus(self.total(), self.per_turn());
	self.total() = total < 0 ? 0 : total;
	self.level() = biq::rules::culture_level(the_scenario().rules(), self.total());
}

} // namespace civ3::culture

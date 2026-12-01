// City and player culture accumulation and border expansion.

#include "civ3/game/interface.h"
#include "civ3/game/paths.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/culture.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/territory.h"
#include "civ3/game/state.h"
#include <algorithm>

namespace {
namespace source_literals {

CIV3_STRING(str_culture_border, "CULTUREBORDER");
CIV3_STRING(str_culture_border_over, "CULTUREBORDEROVER");
CIV3_STRING(str_culture_border_verbose, "CULTUREBORDERVERBOSE");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::biq::Building;

constexpr int32_t catastrophic = 4;

int32_t points(civ3::GameState& rules_state, City* city, int32_t b) {
	return (&civ3::player(rules_state, city->owner)->culture)->building_points(rules_state, b, city);
}

bool earns(civ3::GameState& rules_state, City* city, int32_t b) {
	if (!city->has_improvement(rules_state, b, true)) return false;
	return !city->improvement_obsolete(rules_state, b) || (civ3::scenario::building(rules_state, b)->characteristics & Building::wonder);
}

void add_income(civ3::GameState& rules_state, City* city) {
	city->culture_income = 0;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!earns(rules_state, city, b)) continue;
		const int32_t income = city->culture_income;
		city->culture_income = std::max<int32_t>(points(rules_state, city, b) + income, 0);
	}
}

} // namespace

void civ3::City::recompute_culture_income(civ3::GameState& rules_state) {
	City* city = this;
	add_income(rules_state, city);
}

void civ3::City::update_culture(civ3::GameState& rules_state) {
	City* city = this;
	add_income(rules_state, city);
	biq::Government* gov = &rules_state.scenario.governments[
		civ3::player(rules_state, city->owner)->government];
	if (gov->corruption == catastrophic) return;
	if (gov->xenophobic) {
		const uint32_t race = static_cast<uint32_t>(civ3::player(rules_state, city->owner)->race);
		const int32_t natives = city->count_citizens_of_race(static_cast<int32_t>(race));
		const int32_t citizens = city->citizen_count();
		if (citizens > 0) {
			const double share = static_cast<double>(natives) / static_cast<double>(citizens);
			if (share < static_cast<double>(::civ3::source_literals::float_0_51.get())) return;
		}
	}
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!earns(rules_state, city, b)) continue;
		const int32_t culture = city->buildings.entries[b].culture;
		const int32_t earned = points(rules_state, city, b);
		city->buildings.entries[b].culture = earned + culture;
	}
	city->culture[city->owner] = std::max<int32_t>(city->culture[city->owner] + city->culture_income, 0);
	city->recompute_cultural_level(rules_state, false, false, false);
}

void civ3::City::recompute_cultural_level(civ3::GameState& rules_state, bool force, bool quiet, bool keep_borders) {
	City* city = this;
	constexpr uint32_t none = 0xFFFFFFFFu;
	constexpr uint32_t borders_told = 8;
	constexpr int32_t most_levels = 6;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	const int32_t factor = rules_state.scenario.rules.border_factor;
	int32_t level = 1;
	for (int32_t needed = factor; level < most_levels; ++level, needed = static_cast<int32_t>(static_cast<uint32_t>(needed) * static_cast<uint32_t>(factor)))
		if (city->culture[city->owner] < needed) break;
	const int32_t old = city->culture_level;
	if (!force && level == old) return;
	city->culture_level = level;
	const auto x = static_cast<uint32_t>(int32_t{city->x}), y = static_cast<uint32_t>(int32_t{city->y});
	if (!keep_borders) {
		rules_state.scenario.map.recompute_borders(rules_state);
		civ3::game::the_interface().refresh_map(static_cast<int32_t>(x), static_cast<int32_t>(y), level);
	}
	if (old <= 2 && level <= 2) city->assign_citizens(rules_state, 1);
	const int32_t screen = civ3::game::the_interface().screen_player();
	const auto message = [&](const char* key) {
		civ3::game::the_interface().map_message(static_cast<int32_t>(x), static_cast<int32_t>(y), key, 1);
	};
	if (!force && !quiet && int32_t{city->owner} == screen) {
		if (level > old) {
			uint32_t& flags = civ3::player(rules_state, screen)->flags;
			if ((flags & borders_told) || static_cast<uint8_t>(civ3::net::is_multiplayer())) {
				message(::source_literals::str_culture_border.ptr());
			} else {
				const uint8_t own = city->owner;
				const int32_t government = civ3::player(rules_state, own)->government;
				const int32_t gender = player(rules_state, own)->leader_gender(rules_state);
				char* const title = civ3::biq::government::leader_title(rules_state, &rules_state.leader_titles, government, static_cast<int32_t>(gender));
				civ3::engine::text_param_string(0, title, static_cast<int32_t>(none), static_cast<int32_t>(none));
				civ3::engine::text_param_string(1, city->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
				const uint32_t networked = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? 0x4000u : 0u;
				popup.text(::source_literals::str_culture_border_verbose.ptr(), -1, nullptr, networked);
				popup.show();
				flags |= borders_told;
			}
		} else {
			message(::source_literals::str_culture_border_over.ptr());
		}
	}
	const int32_t reach = level > old ? level : old;
	if (civ3::game::the_interface().tile_on_screen(static_cast<int32_t>(x), static_cast<int32_t>(y), -reach, -reach))
		civ3::game::the_interface().redraw_map();
}

namespace civ3::culture {

int32_t opinion(civ3::GameState& rules_state, void*, int32_t mine, int32_t theirs) {
	const double pct = static_cast<double>(mine) * static_cast<double>(::civ3::source_literals::float_100.get()) /
	                   static_cast<double>(theirs) +
	                   static_cast<double>(::civ3::source_literals::float_half.get());
	const int32_t ratio = civ3::ftol(pct);
	Scenario* s = &rules_state.scenario;
	int32_t best = -1;
	for (int32_t i = 0; i < s->culture_count; ++i) {
		const int32_t r = s->cultures[i].ratio_percent;
		if (best != -1 && r <= s->cultures[best].ratio_percent) continue;
		if (ratio >= r) best = i;
	}
	if (best != -1) return best;
	best = s->lowest_culture_ratio_index;
	return best == -1 ? 0 : best;
}

} // namespace civ3::culture

void civ3::Culture::add_turn(civ3::GameState& rules_state) {
	Culture* self = this;
	const int32_t p = self->owner;
	biq::Government* gov = &rules_state.scenario.governments[
		civ3::player(rules_state, p)->government];
	if (gov->corruption == catastrophic) return;
	self->per_turn = 0;
	IdList* cities = &rules_state.city_list;
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* city = find_city(cities, i);
		if (city && int32_t{city->owner} == p) self->per_turn = self->per_turn + city->culture_income;
	}
	self->per_turn = std::max<int32_t>(self->per_turn, 0);
	const int32_t total = self->total + self->per_turn;
	self->total = total < 0 ? 0 : total;
	self->level = rules_state.scenario.rules.culture_level(self->total);
}


// Espionage mission setup, cost/level selection, UI prompts, and AI mission choice.

#include "civ3/engine/files.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/globals.h"
#include "civ3/game/map_queries.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "platform/timer.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/culture.h"
#include "civ3/game/biq/espionage.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/espionage.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_LITERAL(espionage_government_chance, int32_t[4], {
	-30, 0, 10, 25
});
CIV3_LITERAL(espionage_level_chance, int32_t[3], {
	-20, 0, 10
});
CIV3_LITERAL(espionage_level_cost, int32_t[3], {
	100, 150, 200
});
CIV3_STRING(str_espionage_exposure_immune, "ESPIONAGE_MISSION_EXPOSE_MOLE_IMMUNE");
CIV3_STRING(str_espionage_investigation_immune, "ESPIONAGE_MISSION_INVESTIGATE_CITY_IMMUNE");
CIV3_STRING(str_espionage_no_civs_without_spies, "ESPIONAGE_NO_CIVS_WITHOUT_MOLES");
CIV3_STRING(str_espionage_no_embassies, "ESPIONAGE_NO_EMBASSIES_AT_THIS_TIME");
CIV3_STRING(str_espionage_propaganda_immune, "ESPIONAGE_MISSION_INITIATE_PROPAGANDA_IMMUNE");
CIV3_STRING(str_espionage_sabotage_immune, "ESPIONAGE_MISSION_SABOTAGE_PRODUCTION_IMMUNE");
CIV3_STRING(str_espionage_safety_level, "ESPIONAGE_SAFETY_LEVEL");
CIV3_STRING(str_espionage_start_embassy, "ESPIONAGE_START_MISSION_ESTABLISH_EMBASSY");
CIV3_STRING(str_espionage_start_exposure, "ESPIONAGE_START_MISSION_EXPOSE_MOLE");
CIV3_STRING(str_espionage_start_investigation, "ESPIONAGE_START_MISSION_INVESTIGATE_CITY");
CIV3_STRING(str_espionage_start_planting, "ESPIONAGE_START_MISSION_PLANT_MOLE");
CIV3_STRING(str_espionage_start_propaganda, "ESPIONAGE_START_MISSION_INITIATE_PROPAGANDA");
CIV3_STRING(str_espionage_start_sabotage, "ESPIONAGE_START_MISSION_SABOTAGE_PRODUCTION");
CIV3_STRING(str_espionage_steal_map_immune, "ESPIONAGE_MISSION_STEAL_WORLD_MAP_IMMUNE");
CIV3_STRING(str_espionage_steal_plans_immune, "ESPIONAGE_MISSION_STEAL_PLANS_IMMUNE");
CIV3_STRING(str_espionage_steal_tech_immune, "ESPIONAGE_MISSION_STEAL_TECH_IMMUNE");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Espionage;
using civ3::EspionageChoice;
using namespace civ3;
using civ3::Player;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr int32_t diplomat_chance = 60, spy_chance = 75, most_chance = 95;
constexpr int32_t level_percent[3] = {100, 150, 200};
// The level an AI takes.
constexpr int32_t ai_level = 1;
// The chances the starts set up without a level: an embassy's and an
// investigation's, a spy's planting.
constexpr int32_t sure = 100, planting_chance = 50;
// The draw by which the AI chooses a mission, by its mood toward the
// target; draws 0 to 9 name one.
constexpr uint32_t mood_draws[5] = {200000, 20000, 2000, 200, 20};
// The treasury's split when a mission is paid.
constexpr uint32_t split_none = 0xd431, split_none_offset = 0x8235, split_offset = 0x3039;
// The relation of spies caught, which halves the AI's draw.
constexpr uint32_t relation_spies_caught = 4;
// The kinds of espionage object.
constexpr int32_t kind_diplomat = 1, kind_spy = 2;

City* city_at(civ3::GameState& rules_state, int32_t id) { return static_cast<City*>(rules_state.city_list.object(id)); }
int32_t capital(civ3::GameState& rules_state, int32_t q) { return civ3::player(rules_state, q)->capital; }
// Whether player q's government is immune to a mission.
bool immune(civ3::GameState& rules_state, int32_t q, int32_t m) {
	return civ3::scenario::government(rules_state, civ3::player(rules_state, q)->government)->immune_to == m;
}
civ3::biq::Espionage* record(civ3::GameState& rules_state, int32_t m) { return &rules_state.scenario.espionage[m]; }
int32_t treasury(civ3::GameState& rules_state, int32_t q) {
	return civ3::player(rules_state, q)->gold_rest + civ3::player(rules_state, q)->gold_key;
}
// An entry of one of the levels' tables, read past its end for an index out
// of range, as the original does.
int32_t table(const int32_t* at, int32_t i) { return at[i]; }
void text_param(uint32_t index, char* text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}

// The game's popup with a text, shown.
void tell(civ3::game::Popup& popup, const char* text) {
	popup.text(text, static_cast<int32_t>(none), nullptr, 0);
	popup.show();
}
// A start's message that the target offers nothing, on the game's popup:
// its capital's name and its adjective.
void tell_immune(civ3::GameState& rules_state, civ3::game::Popup& popup, int32_t target, const char* text) {
	text_param(0, city_at(rules_state, capital(rules_state, target))->name.ptr());
	text_param(1, civ3::player(rules_state, target)->civ_adjective(rules_state));
	tell(popup, text);
}
// The game's temporary string, appended to as the original inlines strcat.
// Format "name (cost Gold)" into temp_str.
void choice_text(civ3::GameState& rules_state, Espionage* e, char* name, int32_t m, int32_t city) {
	civ3::temp_append(name);
	civ3::temp_append(::civ3::source_literals::str_space.ptr());
	civ3::temp_append(::civ3::source_literals::str_open_paren.ptr());
	civ3::FixedString<16> digits{};
	civ3::crt::write_decimal(digits.ptr(), e->mission_cost(rules_state, m, city));
	civ3::temp_append(digits.ptr());
	civ3::temp_append(::civ3::source_literals::str_space.ptr());
	civ3::temp_append(civ3::the_text_buffer().check_ptr(rules_state.text_labels[civ3::labels::gold / sizeof(uint32_t)]));
	civ3::temp_append(::civ3::source_literals::str_close_paren.ptr());
}

// The mission set up and carried out, or in a network game a person's sent
// to the host.
bool go(civ3::GameState& rules_state, Espionage* e, int32_t chance, int32_t city, int32_t cost, int32_t m) {
	if (civ3::net::is_multiplayer() && civ3::game::player_is_human(rules_state, civ3::player(rules_state, e->owner)->id)) {
		civ3::the_mp_object().MpObject::send_espionage(chance, city, none, cost, m, e->kind);
		return true;
	}
	e->set_up(rules_state, chance, city, -1, cost, m);
	e->carry_out(rules_state);
	return true;
}

// The starts on a player, the embassy's and the spy's planting: a person
// on the screen whose target is itself chooses among the players a filter
// passes ("no embassies", or "no civilizations without spies", where none
// does), at their capitals' cost; the mission runs against the capital at a
// set chance.
template <class Filter>
bool start_on_player(civ3::GameState& rules_state, Espionage* e, int32_t target, int32_t m, int32_t chance, const char* prompt, const char* nothing, Filter filter) {
	if (e->owner == civ3::game::the_interface().screen_player() && target == e->owner) {
		civ3::game::Popup popup(civ3::game::PopupKind::own);
		popup.text(prompt, static_cast<int32_t>(none), nullptr, civ3::game::Popup::cancel);
		int32_t count = 0;
		for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
			Player* q = civ3::player(rules_state, j);
			if (j == e->owner || !(rules_state.game.player_bits & civ3::bit(q->id)) || q->capital == -1) continue;
			if (!(civ3::player(rules_state, e->owner)->contact[j] & 1) || !filter(j)) continue;
			if (civ3::scenario::government(rules_state, q->government)->immune_to == m) continue;
			++count;
			civ3::temp_str()[0] = 0;
			choice_text(rules_state, e, q->civ_formal_name(rules_state), m, q->capital);
			popup.add_choice(civ3::temp_str().ptr(), j);
		}
		if (count == 0) {
			civ3::game::Popup form(civ3::game::PopupKind::shared);
			tell(form, nothing);
			target = -1;
		} else {
			target = popup.show();
		}
		popup.end(civ3::game::PopupEnd::destruct);
	}
	if (target < 0) return false;
	const int32_t city = capital(rules_state, target);
	const int32_t cost = e->mission_cost(rules_state, m, city);
	return go(rules_state, e, chance, city, cost, m);
}

// Start a theft mission (tech, world map, or plans) against `target`'s capital.
bool start_theft(civ3::GameState& rules_state, Espionage* e, int32_t target, EspionageChoice* choice, int32_t m, const char* immune_text) {
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	if (e->owner == civ3::game::the_interface().screen_player() && immune(rules_state, target, m)) {
		tell_immune(rules_state, popup, target, immune_text);
		return false;
	}
	int32_t chance_storage{};
	int32_t cost_storage{};
	int32_t& cost = cost_storage, &chance = chance_storage;
	if (e->choose_level(rules_state, m, capital(rules_state, target), &cost, &chance, choice) < 0)
		return false;
	return go(rules_state, e, chance, capital(rules_state, target), cost, m);
}

// A person on the screen's choice of one of the target's cities that it
// has explored and that are not its own, whose government is not immune:
// "name (cost Gold)" with `costs` (the cost of the city by its id, or by
// its slot with `by_slot`, as the propaganda's list asks), else the name
// alone. -1 where there is
// none (the "immune" message) or the choice is cancelled; `found` says
// which.
int32_t choose_city(civ3::GameState& rules_state, Espionage* e, int32_t target, int32_t m, bool costs, bool by_slot, const char* prompt, const char* immune_text, bool& found) {
	civ3::game::Popup popup(civ3::game::PopupKind::own);
	text_param(0, city_at(rules_state, capital(rules_state, target))->name.ptr());
	popup.text(prompt, static_cast<int32_t>(none), nullptr, civ3::game::Popup::cancel);
	int32_t count = 0;
	civ3::IdList* cities = &rules_state.city_list;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city = city_at(rules_state, id);
		if (!city || city->owner == e->owner || city->owner != target) continue;
		civ3::Map* map = &rules_state.scenario.map;
		const int32_t index = static_cast<int32_t>(
			(static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(int32_t{city->y}) + ((static_cast<uint32_t>(city->x) & 0xFFFF) >> 1)) & 0xFFFF);
		civ3::Tile* tile = map->tile(rules_state, index);
		if (!(tile->explored & civ3::bit(civ3::player(rules_state, e->owner)->id))) continue;
		if (immune(rules_state, city->owner, m)) continue;
		++count;
		if (costs) {
			civ3::temp_str()[0] = 0;
			choice_text(rules_state, e, city->name.ptr(), m, by_slot ? id : city->id);
			popup.add_choice(civ3::temp_str().ptr(), id);
		} else {
			popup.add_choice(city->name.ptr(), id);
		}
	}
	int32_t chosen = -1;
	found = count != 0;
	if (!found) {
		civ3::game::Popup form(civ3::game::PopupKind::shared);
		tell_immune(rules_state, form, target, immune_text);
	} else {
		chosen = popup.show();
	}
	popup.end(civ3::game::PopupEnd::destruct);
	return chosen;
}

} // namespace

int32_t civ3::Espionage::mission_cost(civ3::GameState& rules_state, int32_t m, int32_t id) {
	Espionage* e = this;
	City* city = city_at(rules_state, id);
	if (!city) return 0;
	const int32_t size = city->population.size;
	int32_t base = 0;
	switch (m) {
	case espionage::mission::establish_embassy: base = record(rules_state, m)->base_cost + size; break;
	case espionage::mission::investigate_city: base = record(rules_state, m)->base_cost * size; break;
	case espionage::mission::steal_tech: {
		const auto sizes = rules_state.scenario.world_sizes;
		const int32_t rate = sizes[rules_state.scenario.map.world.world_size].tech_rate;
		base = (civ3::player(rules_state, city->owner)->tech_count * rate * record(rules_state, m)->base_cost) / 100;
		break;
	}
	case espionage::mission::steal_world_map: {
		Map* map = &rules_state.scenario.map;
		base = (map->width + map->height) / 2 * record(rules_state, m)->base_cost;
		break;
	}
	case espionage::mission::plant_spy: base = record(rules_state, m)->base_cost; break;
	case espionage::mission::steal_plans: base = civ3::player(rules_state, city->owner)->unit_count * record(rules_state, m)->base_cost; break;
	case espionage::mission::propaganda: {
		const int32_t v = record(rules_state, m)->base_cost * size;
		const auto culture = [&](int32_t q) { return int32_t{civ3::player(rules_state, q)->culture.total}; };
		const int32_t treasuries =
			civ3::checked_div(v / 2 * treasury(rules_state, city->owner), treasury(rules_state, e->owner), "Espionage::mission_cost");
		const int32_t cultures = civ3::checked_div(culture(city->owner) * v, culture(e->owner), "Espionage::mission_cost");
		base = cultures + v + treasuries;
		break;
	}
	case espionage::mission::sabotage_production: base = record(rules_state, m)->base_cost * city->shields; break;
	case espionage::mission::expose_spy: base = record(rules_state, m)->base_cost; break;
	default: break;
	}
	civ3::map::nearest_city(rules_state, int32_t{city->x}, int32_t{city->y}, e->owner, static_cast<int32_t>(none), static_cast<int32_t>(none), static_cast<int32_t>(none), nullptr);
	const int32_t (&most)[3] = rules_state.scenario.rules.city_level_max_size;
	const int32_t level = size > most[1] ? 2 : size > most[0] ? 1 : 0;
	base = base + (level + 1) * rules_state.nearest_city_distance;
	const int32_t natives = static_cast<int32_t>(
		static_cast<uint32_t>(city->count_citizens_of_race(civ3::player(rules_state, e->owner)->race)));
	return civ3::checked_div((size * 2 - natives + 1) * base, city->population.size * 2 + 1, "Espionage::mission_cost");
}

int32_t civ3::Espionage::choose_level(civ3::GameState& rules_state, int32_t m, int32_t city, int32_t* cost, int32_t* chance, EspionageChoice* choice) {
	Espionage* e = this;
	const int32_t full = e->mission_cost(rules_state, m, city);
	const int32_t base = e->kind == kind_diplomat ? diplomat_chance : spy_chance;
	int32_t level = ai_level;
	if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, e->owner)->id)) {
		if (choice) {
			level = static_cast<EspionageChoice*>(choice)->level;
			if (level < 0) return level;
		} else {
			if (e->owner != civ3::game::the_interface().screen_player()) return -1;
			// The original's code holds the percentages rather than the table.
			for (uint32_t k = 0; k < 3; ++k)
				civ3::engine::text_param_int(k, (level_percent[k] * full) / 100);
			civ3::game::Popup popup(civ3::game::PopupKind::own);
			// The original calls the base popup's text slot directly.
			popup.base_text(::source_literals::str_espionage_safety_level.ptr(), 0);
			level = popup.show();
			popup.end(civ3::game::PopupEnd::destruct);
			if (level < 0) return level;
		}
	}
	(*cost) = (table(::source_literals::espionage_level_cost.ptr(), level) * full) / 100;
	const int32_t sum = table(::source_literals::espionage_level_chance.ptr(), level) + base;
	(*chance) = sum < 0 ? 0 : sum > most_chance ? most_chance : sum;
	return level;
}

void civ3::Espionage::set_up(civ3::GameState& rules_state, int32_t chance, int32_t id, int32_t unknown_34, int32_t cost, int32_t m) {
	Espionage* e = this;
	int32_t extra = chance;
	if (e->kind == kind_diplomat || e->kind == kind_spy) {
		biq::Government* g = civ3::scenario::government(rules_state, civ3::player(rules_state, e->owner)->government);
		extra = table(::source_literals::espionage_government_chance.ptr(), e->kind == kind_diplomat ? g->diplomat_level : g->spy_level);
	}
	const int32_t sum = extra + chance;
	e->chance = static_cast<uint8_t>(sum < 0 ? 0 : sum > sure ? sure : sum);
	e->city = id;
	e->city_owner = city_at(rules_state, id)->owner;
	e->unknown_34 = unknown_34;
	e->cost = cost;
	e->mission = m;
}

void civ3::Espionage::carry_out(civ3::GameState& rules_state) {
	Espionage* e = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	if (!city_at(rules_state, e->city)) return;
	const int32_t owner = e->owner;
	if (treasury(rules_state, owner) < e->cost) {
		if (owner != civ3::game::the_interface().screen_player()) return;
		tell(popup, ::civ3::source_literals::str_notenoughgold.ptr());
		return;
	}
	int32_t total = treasury(rules_state, owner) - e->cost;
	if (total < 0) total = 0;
	const uint32_t time = platform::timer::milliseconds();
	const int32_t key = total > 0 ? (static_cast<int32_t>(time % static_cast<uint32_t>(total))) - split_offset
	                              : (static_cast<int32_t>(time % split_none)) - split_none_offset;
	civ3::player(rules_state, owner)->gold_key = key;
	civ3::player(rules_state, owner)->gold_rest = total - key;
	switch (e->mission) {
	case espionage::mission::establish_embassy: e->establish_embassy(rules_state); break;
	case espionage::mission::investigate_city: e->investigate_city(rules_state); break;
	case espionage::mission::steal_tech: e->steal_tech(rules_state); break;
	case espionage::mission::steal_world_map: e->steal_world_map(rules_state); break;
	case espionage::mission::plant_spy: e->plant_spy(rules_state); break;
	case espionage::mission::steal_plans: e->steal_plans(rules_state); break;
	case espionage::mission::propaganda: e->spread_propaganda(rules_state); break;
	case espionage::mission::sabotage_production: e->sabotage_production(rules_state); break;
	case espionage::mission::expose_spy: e->expose_spy(rules_state); break;
	default: break;
	}
	civ3::game::the_interface().refresh(civ3::game::Screen::main_gui);
}

bool civ3::Espionage::start(civ3::GameState& rules_state, int32_t m, int32_t target, EspionageChoice* choice) {
	Espionage* e = this;
	switch (m) {
	case espionage::mission::establish_embassy: return e->start_embassy(rules_state, target, choice);
	case espionage::mission::investigate_city: return e->start_investigation(rules_state, target, choice);
	case espionage::mission::steal_tech: return e->start_tech_theft(rules_state, target, choice);
	case espionage::mission::steal_world_map: return e->start_map_theft(rules_state, target, choice);
	case espionage::mission::plant_spy: return e->start_planting(rules_state, target, choice);
	case espionage::mission::steal_plans: return e->start_plans_theft(rules_state, target, choice);
	case espionage::mission::propaganda: return e->start_propaganda(rules_state, target, choice);
	case espionage::mission::sabotage_production: return e->start_sabotage(rules_state, target, choice);
	case espionage::mission::expose_spy: return e->start_exposure(rules_state, target, choice);
	default: return false;
	}
}

// Against a player at peace without an embassy.
bool civ3::Espionage::start_embassy(civ3::GameState& rules_state, int32_t target, EspionageChoice*) {
	Espionage* e = this;
	return start_on_player(rules_state, e, target, espionage::mission::establish_embassy, sure, ::source_literals::str_espionage_start_embassy.ptr(), ::source_literals::str_espionage_no_embassies.ptr(), [&](int32_t j) {
		                       return !civ3::player(rules_state, e->owner)->at_war[j] &&
		                              !civ3::player(rules_state, e->owner)->embassy[j];
	                       });
}

// Only a person on the screen investigates; with the screen's choice, its
// city.
bool civ3::Espionage::start_investigation(civ3::GameState& rules_state, int32_t target, EspionageChoice* choice) {
	Espionage* e = this;
	int32_t id = -1;
	bool chose = true;
	if (e->owner == civ3::game::the_interface().screen_player()) {
		if (choice) {
			id = static_cast<EspionageChoice*>(choice)->city;
		} else {
			id = choose_city(rules_state, e, target, espionage::mission::investigate_city, true, false, ::source_literals::str_espionage_start_investigation.ptr(), ::source_literals::str_espionage_investigation_immune.ptr(), chose);
		}
	}
	if (!chose || !civ3::game::player_is_human(rules_state, civ3::player(rules_state, e->owner)->id) || e->owner != civ3::game::the_interface().screen_player() || id < 0) return false;
	const int32_t cost = e->mission_cost(rules_state, espionage::mission::investigate_city, id);
	return go(rules_state, e, sure, id, cost, espionage::mission::investigate_city);
}

bool civ3::Espionage::start_tech_theft(civ3::GameState& rules_state, int32_t target, EspionageChoice* choice) {
	Espionage* e = this;
	return start_theft(rules_state, e, target, choice, espionage::mission::steal_tech, ::source_literals::str_espionage_steal_tech_immune.ptr());
}

bool civ3::Espionage::start_map_theft(civ3::GameState& rules_state, int32_t target, EspionageChoice* choice) {
	Espionage* e = this;
	return start_theft(rules_state, e, target, choice, espionage::mission::steal_world_map, ::source_literals::str_espionage_steal_map_immune.ptr());
}

// Against a player it has no spy in.
bool civ3::Espionage::start_planting(civ3::GameState& rules_state, int32_t target, EspionageChoice*) {
	Espionage* e = this;
	return start_on_player(rules_state, e, target, espionage::mission::plant_spy, planting_chance, ::source_literals::str_espionage_start_planting.ptr(), ::source_literals::str_espionage_no_civs_without_spies.ptr(), [&](int32_t j) { return !civ3::player(rules_state, e->owner)->spy[j]; });
}

bool civ3::Espionage::start_plans_theft(civ3::GameState& rules_state, int32_t target, EspionageChoice* choice) {
	Espionage* e = this;
	return start_theft(rules_state, e, target, choice, espionage::mission::steal_plans, ::source_literals::str_espionage_steal_plans_immune.ptr());
}

// An AI's city is its own choice (player_ai_propaganda_target); a person on
// the screen's, the screen's or the popup's. The chance is the scenario's
// culture opinion of the target's culture against its own, at no level.
bool civ3::Espionage::start_propaganda(civ3::GameState& rules_state, int32_t target, EspionageChoice* choice) {
	Espionage* e = this;
	int32_t id;
	if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, e->owner)->id)) {
		id = civ3::player(rules_state, e->owner)->ai_propaganda_target(rules_state, target);
	} else {
		if (e->owner != civ3::game::the_interface().screen_player()) return false;
		if (choice) {
			id = static_cast<EspionageChoice*>(choice)->city;
		} else {
			bool found;
			id = choose_city(rules_state, e, target, espionage::mission::propaganda, true, true, ::source_literals::str_espionage_start_propaganda.ptr(), ::source_literals::str_espionage_propaganda_immune.ptr(), found);
		}
	}
	if (id < 0) return false;
	const int32_t owner = city_at(rules_state, id)->owner;
	const int32_t cost = e->mission_cost(rules_state, espionage::mission::propaganda, id);
	const auto culture_total = [&](int32_t q) { return civ3::player(rules_state, q)->culture.total; };
	const int32_t opinion = culture::opinion(rules_state, &rules_state.unknown_00a2a7e8, culture_total(e->owner), culture_total(owner));
	const int32_t chance = rules_state.scenario.cultures[opinion].propaganda_chance;
	return go(rules_state, e, chance, id, cost, espionage::mission::propaganda);
}

bool civ3::Espionage::start_sabotage(civ3::GameState& rules_state, int32_t target, EspionageChoice* choice) {
	Espionage* e = this;
	int32_t id = -1;
	bool chose = true;
	if (e->owner == civ3::game::the_interface().screen_player()) {
		if (choice)
			id = static_cast<EspionageChoice*>(choice)->city;
		else
			id = choose_city(rules_state, e, target, espionage::mission::sabotage_production, false, false, ::source_literals::str_espionage_start_sabotage.ptr(), ::source_literals::str_espionage_sabotage_immune.ptr(), chose);
		if (!chose) return false;
	}
	if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, e->owner)->id))
		id = civ3::player(rules_state, e->owner)->ai_sabotage_target(rules_state, target);
	else if (e->owner != civ3::game::the_interface().screen_player())
		return false;
	if (id < 0) return false;
	int32_t chance_storage{};
	int32_t cost_storage{};
	int32_t& cost = cost_storage, &chance = chance_storage;
	if (e->choose_level(rules_state, espionage::mission::sabotage_production, id, &cost, &chance, choice) < 0) return false;
	return go(rules_state, e, chance, id, cost, espionage::mission::sabotage_production);
}

// A person on the screen whose target is itself chooses among the players
// in the game it has contact with whose government is not immune, by name.
// Against the capital, at a level.
bool civ3::Espionage::start_exposure(civ3::GameState& rules_state, int32_t target, EspionageChoice* choice) {
	Espionage* e = this;
	if (e->owner == civ3::game::the_interface().screen_player() && target == e->owner) {
		civ3::game::Popup popup(civ3::game::PopupKind::own);
		popup.text(::source_literals::str_espionage_start_exposure.ptr(), static_cast<int32_t>(none), nullptr, civ3::game::Popup::cancel);
		int32_t count = 0;
		for (int32_t j = 1; j < int32_t{Player::count}; ++j) {
			Player* q = civ3::player(rules_state, j);
			if (j == e->owner || !(rules_state.game.player_bits & civ3::bit(q->id))) continue;
			if (!(civ3::player(rules_state, e->owner)->contact[j] & 1)) continue;
			if (civ3::scenario::government(rules_state, q->government)->immune_to == espionage::mission::expose_spy) continue;
			++count;
			popup.add_choice(static_cast<const char*>(q->civ_formal_name(rules_state)), j);
		}
		if (count == 0) {
			civ3::game::Popup form(civ3::game::PopupKind::shared);
			tell_immune(rules_state, form, target, ::source_literals::str_espionage_exposure_immune.ptr());
			target = -1;
		} else {
			target = popup.show();
		}
		popup.end(civ3::game::PopupEnd::destruct);
	}
	if (target < 0) return false;
	int32_t chance_storage{};
	int32_t cost_storage{};
	int32_t& cost = cost_storage, &chance = chance_storage;
	if (e->choose_level(rules_state, espionage::mission::expose_spy, capital(rules_state, target), &cost, &chance, choice) < 0) return false;
	return go(rules_state, e, chance, capital(rules_state, target), cost, espionage::mission::expose_spy);
}

// The diplomat's and the spy's can_run_mission (slot 0x14): the diplomat
// acts for an owner with a capital and a tech of flag 1 [guess: Writing],
// the spy for one with a small wonder of flag 0x80 (the intelligence
// agency); neither under the scenario's transition government (anarchy).
uint8_t civ3::DiplomatEspionage::can_run_mission(civ3::GameState& rules_state) {
	Espionage* e = static_cast<civ3::Espionage*>(this);
	const int32_t owner = e->owner;
	if (civ3::player(rules_state, owner)->capital == -1) return 0;
	if (!civ3::player(rules_state, owner)->knows_tech_with_flags(rules_state, 1u)) return 0;
	return civ3::player(rules_state, e->owner)->government != rules_state.scenario.transition_government ? 1 : 0;
}

uint8_t civ3::SpyEspionage::can_run_mission(civ3::GameState& rules_state) {
	Espionage* e = static_cast<civ3::Espionage*>(this);
	if (civ3::player(rules_state, e->owner)->count_wonders_with_small_flag(rules_state, 0x80u, nullptr) <= 0) return 0;
	return civ3::player(rules_state, e->owner)->government != rules_state.scenario.transition_government ? 1 : 0;
}

// Whether e's kind of agent may run mission m against player q: one the
// ESPN record lets it run, and for the embassy and the planting the screen's
// own player (which the screen gives where there is none yet); else another,
// for a diplomat one it has an embassy with and isn't at war with, for a spy
// one it has a spy planted with.
bool civ3::Espionage::can_run(civ3::GameState& rules_state, int32_t m, int32_t q) {
	Espionage* e = this;
	const uint32_t kind = record(rules_state, m)->performed_by & e->kind;
	if (!kind) return false;
	const int32_t owner = e->owner;
	if (m == espionage::mission::establish_embassy || m == espionage::mission::plant_spy) return q == owner;
	if (q == owner) return false;
	Player* actor = civ3::player(rules_state, owner);
	const uint32_t other = static_cast<uint32_t>(q);
	if (kind == 1 && actor->embassy[static_cast<int32_t>(other)] && !actor->is_at_war_with(other)) return true;
	return kind == 2 && actor->spy[static_cast<int32_t>(other)];
}

void civ3::Player::choose_espionage(civ3::GameState& rules_state, Espionage* e, int32_t q) {
	Player* p = this;
	const int32_t mood = static_cast<int32_t>(p->mood_toward(rules_state, q, 0));
	uint32_t n = static_cast<uint32_t>(mood) < 5 ? mood_draws[mood] : 0;
	if (p->at_war[q] || p->relations[q][static_cast<int32_t>(relation_spies_caught)] > 0) n = static_cast<uint32_t>(static_cast<int32_t>(n) / 2);
	const int32_t draw = rules_state.game.random.draw(n) & 0xFFFF;
	const auto may = [&](int32_t m) { return (e->kind & record(rules_state, m)->performed_by) != 0 && !immune(rules_state, q, m); };
	using namespace espionage;
	switch (draw) {
	case 0:
	case 1:
		if (may(espionage::mission::steal_tech) && p->tech_count < civ3::player(rules_state, q)->tech_count)
			e->start(rules_state, espionage::mission::steal_tech, q, static_cast<EspionageChoice*>(nullptr));
		break;
	case 2:
		if (may(espionage::mission::steal_world_map) && static_cast<int32_t>(p->map_value(rules_state, q, false)) > 0)
			e->start(rules_state, espionage::mission::steal_world_map, q, static_cast<EspionageChoice*>(nullptr));
		break;
	case 3:
		if (may(espionage::mission::steal_plans)) e->start(rules_state, espionage::mission::steal_plans, q, static_cast<EspionageChoice*>(nullptr));
		break;
	case 4:
	case 5:
		if (may(espionage::mission::propaganda)) e->start(rules_state, espionage::mission::propaganda, q, static_cast<EspionageChoice*>(nullptr));
		break;
	case 6:
	case 7:
		if (may(espionage::mission::sabotage_production)) e->start(rules_state, espionage::mission::sabotage_production, q, static_cast<EspionageChoice*>(nullptr));
		break;
	case 8:
	case 9:
		if (may(espionage::mission::expose_spy) && civ3::player(rules_state, q)->spy[p->id])
			e->start(rules_state, espionage::mission::expose_spy, q, static_cast<EspionageChoice*>(nullptr));
		break;
	default: break;
	}
}


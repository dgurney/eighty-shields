// Espionage mission outcomes, embassy establishment, and spy capture handling.

#include "civ3/engine/files.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/snippets.h"
#include "civ3/globals.h"
#include "civ3/game/unit_state.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/exe_names.h"
#include "civ3/game/city.h"
#include "civ3/game/espionage.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/sight.h"
#include "civ3/game/unit.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/tech.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_espionage_caught_exposing_spy, "ESPIONAGE_CAUGHT_EXPOSING_MOLE");
CIV3_STRING(str_espionage_caught_exposing_spy_success, "ESPIONAGE_CAUGHT_EXPOSING_MOLE_SUCCESS");
CIV3_STRING(str_espionage_caught_sabotaging, "ESPIONAGE_CAUGHT_SABOTAGING");
CIV3_STRING(str_espionage_caught_sabotaging_success, "ESPIONAGE_CAUGHT_SABOTAGING_SUCCESS");
CIV3_STRING(str_espionage_caught_spy, "ESPIONAGE_CAUGHT_MOLE");
CIV3_STRING(str_espionage_caught_stealing_map, "ESPIONAGE_CAUGHT_STEALING_MAP");
CIV3_STRING(str_espionage_caught_stealing_plans, "ESPIONAGE_CAUGHT_STEALING_PLANS");
CIV3_STRING(str_espionage_caught_stealing_plans_success, "ESPIONAGE_CAUGHT_STEALING_PLANS_SUCCESS");
CIV3_STRING(str_espionage_caught_stealing_tech, "ESPIONAGE_CAUGHT_STEALING_TECH");
CIV3_STRING(str_espionage_embassy_success, "ESPIONAGE_MISSION_ESTABLISH_EMBASSY_SUCCESS");
CIV3_STRING(str_espionage_expose_spy_failure, "ESPIONAGE_MISSION_EXPOSE_MOLE_FAILURE");
CIV3_STRING(str_espionage_expose_spy_success, "ESPIONAGE_MISSION_EXPOSE_MOLE_SUCCESS");
CIV3_STRING(str_espionage_exposed, "_EXPOSED");
CIV3_STRING(str_espionage_foreign_embassy, "ESPIONAGE_FOREIGN_EMBASSY_ESTABLISHED");
CIV3_STRING(str_espionage_investigation_success, "ESPIONAGE_MISSION_INVESTIGATE_CITY_SUCCESS");
CIV3_STRING(str_espionage_missed_exposing_spy, "ESPIONAGE_MISSED_EXPOSING_MOLE");
CIV3_STRING(str_espionage_missed_propaganda, "ESPIONAGE_MISSED_PROPAGANDA");
CIV3_STRING(str_espionage_missed_propaganda_lost_city, "ESPIONAGE_MISSED_PROPAGANDA_LOST_CITY");
CIV3_STRING(str_espionage_missed_sabotaging, "ESPIONAGE_MISSED_SABOTAGING");
CIV3_STRING(str_espionage_missed_stealing_plans, "ESPIONAGE_MISSED_STEALING_PLANS");
CIV3_STRING(str_espionage_plant_spy_failure, "ESPIONAGE_MISSION_PLANT_MOLE_FAILURE");
CIV3_STRING(str_espionage_plant_spy_success, "ESPIONAGE_MISSION_PLANT_MOLE_SUCCESS");
CIV3_STRING(str_espionage_propaganda_failure, "ESPIONAGE_MISSION_INITIATE_PROPAGANDA_FAILURE");
CIV3_STRING(str_espionage_propaganda_success, "ESPIONAGE_MISSION_INITIATE_PROPAGANDA_SUCCESS");
CIV3_STRING(str_espionage_sabotage_failure, "ESPIONAGE_MISSION_SABOTAGE_PRODUCTION_FAILURE");
CIV3_STRING(str_espionage_sabotage_success, "ESPIONAGE_MISSION_SABOTAGE_PRODUCTION_SUCCESS");
CIV3_STRING(str_espionage_steal_map_caught, "ESPIONAGE_MISSION_STEAL_WORLD_MAP_FAILURE_CAUGHT");
CIV3_STRING(str_espionage_steal_map_failure, "ESPIONAGE_MISSION_STEAL_WORLD_MAP_FAILURE");
CIV3_STRING(str_espionage_steal_map_success, "ESPIONAGE_MISSION_STEAL_WORLD_MAP_SUCCESS");
CIV3_STRING(str_espionage_steal_plans_failure, "ESPIONAGE_MISSION_STEAL_PLANS_FAILURE");
CIV3_STRING(str_espionage_steal_plans_success, "ESPIONAGE_MISSION_STEAL_PLANS_SUCCESS");
CIV3_STRING(str_espionage_steal_tech_caught, "ESPIONAGE_MISSION_STEAL_TECH_FAILURE_CAUGHT");
CIV3_STRING(str_espionage_steal_tech_failure, "ESPIONAGE_MISSION_STEAL_TECH_FAILURE");
CIV3_STRING(str_espionage_steal_tech_success, "ESPIONAGE_MISSION_STEAL_TECH_SUCCESS");
CIV3_STRING(str_espionage_steal_tech_unable, "ESPIONAGE_MISSION_STEAL_TECH_UNABLE");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Espionage;
using namespace civ3;
using civ3::Map;
using civ3::Player;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t embassy_picture_kind = 2;
// The draws: of 100 against the chance, and the second's thresholds.
constexpr uint32_t percent = 100;
constexpr int32_t theft_succeeds = 80, plans_exposed = 10, sabotage_exposed = 20, exposure_exposed = 10;
// The tiles that an investigation and an embassy reveal (neighbor_offset's
// first 21) around a city.
constexpr int32_t revealed = 21;
// The kind of espionage object whose capture loses its spy in the victim.
constexpr int32_t kind_spy = 2;
// The contact bit that stolen plans set (the other's units seen [guess]),
// and the network's kind of that change.
constexpr uint32_t contact_plans = 0x40, mp_contact_plans = 0x40;
// Propaganda: what each unit in the city, the capital and an improvement
// of flag 0x80 take off the chance, what the city's status 2 takes off and
// status 1 adds, what a citizen of the spy's race adds, the chance's most,
// and the share of the citizens it must win.
constexpr int32_t per_unit = 5, capital_penalty = 40, improvement_penalty = 20, status_effect = 10, own_race = 20;
constexpr int32_t propaganda_most = 95, propaganda_share = 75;
constexpr int32_t unit_filter = 4, propaganda_flag = 0x80;
// The science advisor, on which a person chooses the tech it steals.
constexpr uint32_t science_advisor = 5;
// The relation of spies caught.
constexpr uint32_t relation_spies_caught = 4;
// The labels that a theft gives a person's science advisor.
constexpr uint32_t order_improvement = 1, order_unit = 2;

City* city_at(civ3::GameState& rules_state, int32_t id) { return static_cast<City*>(rules_state.city_list.object(id)); }
// The name of player q's capital, as the original reads it of no city too.
char* capital_name(civ3::GameState& rules_state, int32_t q) {
	return city_at(rules_state, civ3::player(rules_state, q)->capital)->name.ptr();
}
int32_t draw(civ3::GameState& rules_state, uint32_t limit) {
	return rules_state.game.random.draw(limit) & 0xFFFF;
}

// The game's temporary string, set, and appended to, as the original
// inlines strcpy's and strcat's.
void set_key(const char* s) {
	civ3::temp_str()[0] = 0;
	civ3::temp_append(s);
}

void text(uint32_t index, const char* s) {
	civ3::engine::text_param_string(index, s, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
char* government_title(civ3::GameState& rules_state, int32_t q) {
	const int32_t government = civ3::player(rules_state, q)->government;
	const int32_t gender = civ3::player(rules_state, q)->leader_gender(rules_state);
	return civ3::biq::government::leader_title(rules_state, &rules_state.leader_titles, government, gender);
}
template <auto Name>
char* of_player(civ3::GameState& rules_state, int32_t q) {
	return (civ3::player(rules_state, q)->*Name)(rules_state);
}
void tell(civ3::game::Popup& popup, const char* key) {
	popup.text(key, static_cast<int32_t>(none), nullptr, 0);
	popup.show();
}
void summary(const char* key) {
	civ3::game::the_interface().notice(key, civ3::game::NoticeAction::none);
}
// The spy's leader as the victim learns of it: the title, name and noun.
void spy_texts(civ3::GameState& rules_state, int32_t spy) {
	text(0, government_title(rules_state, spy));
	text(1, of_player<&Player::leader_name>(rules_state, spy));
	text(2, of_player<&Player::civ_noun>(rules_state, spy));
}

// The incident of e's spy caught by the city's owner.
void caught(civ3::GameState& rules_state, Espionage* e, City* city) {
	civ3::player(rules_state, city->owner)->spy_caught(rules_state, e->owner, e->kind == kind_spy);
}

// The thefts of a tech and of the world map caught: the incident, then the
// spy's person told on the screen of the capital, the city, the victim's
// leader's title and name, or the victim's person told in the log.
void theft_caught(civ3::GameState& rules_state, Espionage* e, City* city, civ3::game::Popup& popup, const char* told, const char* logged) {
	caught(rules_state, e, city);
	if (e->owner == civ3::game::the_interface().screen_player()) {
		text(0, capital_name(rules_state, city->owner));
		text(1, city->name.ptr());
		text(2, of_player<&Player::leader_title>(rules_state, city->owner));
		text(3, of_player<&Player::leader_name>(rules_state, city->owner));
		tell(popup, told);
	} else if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
		spy_texts(rules_state, e->owner);
		summary(logged);
	}
}

template <class Wrap>
void reveal_around(civ3::GameState& rules_state, Player* p, int32_t x, int32_t y, int32_t* dx, int32_t* dy, Wrap wrap) {
	for (int32_t n = 0; n < revealed; ++n) {
		civ3::map::neighbor_offset(n, dx, dy);
		const auto [nx, ny] = wrap(x + (*dx), y + (*dy));
		Map* map = &rules_state.scenario.map;
		if (nx < 0 || nx >= map->width || ny < 0 || ny >= map->height) continue;
		p->reveal_tile(rules_state, nx, ny);
	}
}

// The thefts' and the sabotage's key, the expose's suffix, and the
// exposure's draw: the second key a success may end with.
void key_exposed(civ3::GameState& rules_state, Espionage* e, int32_t below, bool& exposed) {
	exposed = draw(rules_state, percent) < below;
	if (exposed && e->owner == civ3::game::the_interface().screen_player()) civ3::temp_append(::source_literals::str_espionage_exposed.ptr());
}

} // namespace

bool civ3::Player::establish_embassy(civ3::GameState& rules_state, int32_t q) {
	Player* p = this;
	int32_t dx_storage{}, dy_storage{};
	p->embassy[q] = 1;
	City* capital = city_at(rules_state, civ3::player(rules_state, q)->capital);
	if (!capital) return false;
	Map* map = &rules_state.scenario.map;
	reveal_around(rules_state, p, capital->x, capital->y, &dx_storage, &dy_storage, [&](int32_t x, int32_t y) {
		              const uint32_t wraps = map->wrap_flags;
		              if (wraps & Map::wraps_x) x = x < 0 ? x + map->width : x >= map->width ? x - map->width : x;
		              if (wraps & Map::wraps_y) y = y < 0 ? y + map->height : y >= map->height ? y - map->height : y;
		              return std::pair{x, y};
	              });
	return true;
}

// The victim's count of spies caught; a spy (`by_spy`, of kind 2) is lost
// in it; an AI victim declares war where its slot roll_to_declare_war says.
void civ3::Player::spy_caught(civ3::GameState& rules_state, int32_t spy, bool by_spy) {
	Player* victim = this;
	victim->relations[spy][static_cast<int32_t>(relation_spies_caught)] += 1;
	if (by_spy) civ3::player(rules_state, spy)->spy[victim->id] = 0;
	if (rules_state.game.human_players & civ3::bit(victim->id)) return;
	if (static_cast<uint8_t>(victim->roll_to_declare_war(rules_state, spy)))
		victim->declare_war(rules_state, spy, 0);
}

// Embassies both ways. The spy's person sees the city on a popup of its own
// with the embassy's picture, then the city; the other's is told in the
// log. A failure is silent.
void civ3::Espionage::establish_embassy(civ3::GameState& rules_state) {
	Espionage* e = this;
	City* city = city_at(rules_state, e->city);
	if (!city || draw(rules_state, percent) >= e->chance) return;
	civ3::player(rules_state, e->owner)->establish_embassy(rules_state, int32_t{city->owner});
	civ3::player(rules_state, city->owner)->establish_embassy(rules_state, e->owner);
	if (e->owner == civ3::game::the_interface().screen_player()) {
		civ3::game::Popup popup(civ3::game::PopupKind::own);
		text(0, government_title(rules_state, e->owner));
		text(1, of_player<&Player::civ_adjective>(rules_state, city->owner));
		const int32_t (&most)[3] = rules_state.scenario.rules.city_level_max_size;
		const int32_t size = city->population.size;
		const uint32_t level = size > most[1] ? 2 : size > most[0] ? 1 : 0;
		text(2, rules_state.scenario.rules.city_level_names[level].ptr());
		text(3, city->name.ptr());
		popup.text(::source_literals::str_espionage_embassy_success.ptr(), -1, nullptr, 0);
		popup.picture(civ3::game::PopupPicture::embassy, 0, static_cast<int32_t>(embassy_picture_kind));
		popup.show();
		city->zoom_to(0);
		popup.end(civ3::game::PopupEnd::destroy);
		return;
	}
	if (int32_t{city->owner} != civ3::game::the_interface().screen_player()) return;
	text(0, government_title(rules_state, city->owner));
	text(1, of_player<&Player::leader_name>(rules_state, e->owner));
	text(2, of_player<&Player::civ_noun>(rules_state, e->owner));
	summary(::source_literals::str_espionage_foreign_embassy.ptr());
}

// The 21 tiles around the city revealed to the spy; its person sees the
// city. A failure is silent.
void civ3::Espionage::investigate_city(civ3::GameState& rules_state) {
	Espionage* e = this;
	int32_t result_storage{};
	int32_t result_value{};
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	City* city = city_at(rules_state, e->city);
	if (!city || draw(rules_state, percent) >= e->chance) return;
	Map* map = &rules_state.scenario.map;
	reveal_around(rules_state, civ3::player(rules_state, e->owner), city->x, city->y, &result_storage, &result_value, [&](int32_t x, int32_t y) {
		              const int32_t nx = map->wrap_x(x);
		              return std::pair{nx, map->wrap_y(y)};
	              });
	if (e->owner != civ3::game::the_interface().screen_player()) return;
	text(0, capital_name(rules_state, city->owner));
	text(1, city->name.ptr());
	tell(popup, ::source_literals::str_espionage_investigation_success.ptr());
	city->zoom_to(0);
}

// At a second draw under 80 a tech the city's owner knows and the spy does
// not (one whose era is not -1): an AI takes the one it values most
// (player_best_tech_from), a person on the screen picks it on the science
// advisor, which offers the techs of the victim's era as the spy's.
// Without one, the spy's person is told it was unable.
void civ3::Espionage::steal_tech(civ3::GameState& rules_state) {
	Espionage* e = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	City* city = city_at(rules_state, e->city);
	if (!city) return;
	if (draw(rules_state, percent) >= e->chance) {
		theft_caught(rules_state, e, city, popup, ::source_literals::str_espionage_steal_tech_caught.ptr(), ::source_literals::str_espionage_caught_stealing_tech.ptr());
		return;
	}
	const int32_t victim = city->owner;
	if (draw(rules_state, percent) >= theft_succeeds) {
		if (e->owner != civ3::game::the_interface().screen_player()) return;
		text(0, capital_name(rules_state, victim));
		text(1, city->name.ptr());
		tell(popup, ::source_literals::str_espionage_steal_tech_failure.ptr());
		return;
	}
	bool found = false;
	const int32_t techs = rules_state.scenario.tech_count;
	for (int32_t t = 0; t < techs && !found; ++t) {
		if (!civ3::player(rules_state, victim)->has_tech(rules_state, t)) continue;
		if (civ3::player(rules_state, e->owner)->has_tech(rules_state, t)) continue;
		if (rules_state.scenario.techs[t].era != -1) found = true;
	}
	if (!found) {
		if (e->owner != civ3::game::the_interface().screen_player()) return;
		text(0, capital_name(rules_state, victim));
		text(1, of_player<&Player::civ_noun>(rules_state, victim));
		text(2, government_title(rules_state, e->owner));
		tell(popup, ::source_literals::str_espionage_steal_tech_unable.ptr());
		return;
	}
	if (e->owner == civ3::game::the_interface().screen_player()) {
		text(0, capital_name(rules_state, victim));
		text(1, of_player<&Player::civ_noun>(rules_state, victim));
		tell(popup, ::source_literals::str_espionage_steal_tech_success.ptr());
	}
	if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, e->owner)->id)) {
		const int32_t tech = static_cast<int32_t>(
			static_cast<uint32_t>(civ3::player(rules_state, e->owner)->best_tech_from(rules_state, victim)));
		if (tech == -1) return;
		if (civ3::net::is_multiplayer())
			the_mp_object().MpObject::unlock_technology(e->owner, tech, 0, 1, 1);
		else
			civ3::player(rules_state, e->owner)->unlock_technology(rules_state, tech, 0, 1, 1);
		return;
	}
	if (e->owner != civ3::game::the_interface().screen_player()) return;
	int32_t& era = civ3::player(rules_state, victim)->era;
	const int32_t kept = era;
	era = civ3::player(rules_state, e->owner)->era;
	civ3::game::the_interface().set_tech_tree_theft(e->owner, victim);
	rules_state.advisor_city = city;
	civ3::game::the_interface().open_advisor(static_cast<int32_t>(science_advisor));
	civ3::player(rules_state, city->owner)->era = kept;
}

// At a second draw under 80 the city's owner's map revealed to the spy.
void civ3::Espionage::steal_world_map(civ3::GameState& rules_state) {
	Espionage* e = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	City* city = city_at(rules_state, e->city);
	if (!city) return;
	if (draw(rules_state, percent) >= e->chance) {
		theft_caught(rules_state, e, city, popup, ::source_literals::str_espionage_steal_map_caught.ptr(), ::source_literals::str_espionage_caught_stealing_map.ptr());
		return;
	}
	if (draw(rules_state, percent) >= theft_succeeds) {
		if (e->owner != civ3::game::the_interface().screen_player()) return;
		text(0, capital_name(rules_state, city->owner));
		text(1, city->name.ptr());
		tell(popup, ::source_literals::str_espionage_steal_map_failure.ptr());
		return;
	}
	civ3::player(rules_state, city->owner)->reveal_map(rules_state, e->owner, false);
	if (e->owner != civ3::game::the_interface().screen_player()) return;
	text(0, capital_name(rules_state, city->owner));
	text(1, of_player<&Player::civ_noun>(rules_state, city->owner));
	tell(popup, ::source_literals::str_espionage_steal_map_success.ptr());
}

// A spy planted (the owner's capital revealed to it), unless one was caught
// there before (unknown_d90, which the player's turn clears at one draw in
// 3): then, as on a failure, the incident and unknown_d90 set.
void civ3::Espionage::plant_spy(civ3::GameState& rules_state) {
	Espionage* e = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	City* city = city_at(rules_state, e->city);
	if (!city) return;
	uint8_t& was_caught = civ3::player(rules_state, e->owner)->unknown_d90[city->owner];
	if (!was_caught && draw(rules_state, percent) < e->chance) {
		civ3::player(rules_state, e->owner)->spy[city->owner] = 1;
		if (City* capital = city_at(rules_state, civ3::player(rules_state, city->owner)->capital))
			civ3::player(rules_state, e->owner)->reveal_tile(rules_state, int32_t{capital->x}, int32_t{capital->y});
		if (e->owner != civ3::game::the_interface().screen_player()) return;
		text(0, city->name.ptr());
		tell(popup, ::source_literals::str_espionage_plant_spy_success.ptr());
		return;
	}
	caught(rules_state, e, city);
	was_caught = 1;
	if (e->owner == civ3::game::the_interface().screen_player()) {
		text(0, city->name.ptr());
		text(1, of_player<&Player::leader_title>(rules_state, city->owner));
		text(2, of_player<&Player::leader_name>(rules_state, city->owner));
		tell(popup, ::source_literals::str_espionage_plant_spy_failure.ptr());
	} else if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
		spy_texts(rules_state, e->owner);
		summary(::source_literals::str_espionage_caught_spy.ptr());
	}
}

// A success shows the spy the city's owner's units (contact bit 0x40, which
// a network game sends where a person is either), and is exposed at a
// second draw under 10; a failure is always exposed. Exposed, the
// incident; the victim's person told in the log either way. The spy's
// person is told on the screen, the key built in temp_str.
void civ3::Espionage::steal_plans(civ3::GameState& rules_state) {
	Espionage* e = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	City* city = city_at(rules_state, e->city);
	if (!city) return;
	const bool screen = e->owner == civ3::game::the_interface().screen_player();
	if (screen) {
		text(0, city->name.ptr());
		text(1, of_player<&Player::leader_title>(rules_state, city->owner));
		text(2, of_player<&Player::leader_name>(rules_state, city->owner));
	}
	const bool succeeded = draw(rules_state, percent) < e->chance;
	bool exposed = true;
	if (succeeded) {
		if (e->owner == civ3::game::the_interface().screen_player()) {
			civ3::temp_str()[0] = 0;
			civ3::FixedString<0x18> pronoun{};
			civ3::player(rules_state, city->owner)->leader_pronoun(rules_state, pronoun.ptr(), 0x18);
			text(3, pronoun.ptr());
			civ3::temp_append(::source_literals::str_espionage_steal_plans_success.ptr());
		}
		key_exposed(rules_state, e, plans_exposed, exposed);
		const int32_t victim = city->owner;
		if (civ3::net::is_multiplayer() && (civ3::game::player_is_human(rules_state, civ3::player(rules_state, e->owner)->id) || civ3::game::player_is_human(rules_state, civ3::player(rules_state, victim)->id)))
			the_mp_object().MpObject::send_diplomacy(e->owner, victim, mp_contact_plans, 0);
		else
			civ3::player(rules_state, e->owner)->contact[victim] |= contact_plans;
	} else if (e->owner == civ3::game::the_interface().screen_player()) {
		set_key(::source_literals::str_espionage_steal_plans_failure.ptr());
	}
	if (exposed) {
		if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
			spy_texts(rules_state, e->owner);
			summary(succeeded ? ::source_literals::str_espionage_caught_stealing_plans_success.ptr()
			                            : ::source_literals::str_espionage_caught_stealing_plans.ptr());
		}
		caught(rules_state, e, city);
	} else if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
		summary(::source_literals::str_espionage_missed_stealing_plans.ptr());
	}
	if (e->owner == civ3::game::the_interface().screen_player()) tell(popup, civ3::temp_str().ptr());
}

// Each of the city's citizens draws against the chance, less 5 for each of
// its units, 40 in the capital, 20 for an improvement of flag 0x80, 10 for
// status 2, plus 10 for status 1 and the bribery modifier of the spy's
// government against the owner's, plus 20 for one of the spy's race, at
// most 95. With three in four won the spy captures the city; then, or
// lost, the city's unhappiness from propaganda is at least the citizens
// won.
void civ3::Espionage::spread_propaganda(civ3::GameState& rules_state) {
	Espionage* e = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	City* city = city_at(rules_state, e->city);
	if (!city) return;
	int32_t base = -per_unit * map::count_units_at(rules_state, int32_t{city->x}, int32_t{city->y}, static_cast<uint32_t>(unit_filter), -1, 0, -1);
	if (city->id == civ3::player(rules_state, city->owner)->capital) base -= capital_penalty;
	if (static_cast<uint32_t>(city->count_improvements_with_flag(rules_state, static_cast<uint32_t>(propaganda_flag)))) base -= improvement_penalty;
	if ((city->status & 2) == 2) base -= status_effect;
	if ((city->status & 1) == 1) base += status_effect;
	const auto governments = rules_state.scenario.governments;
	civ3::biq::GovernmentRelation* relations = governments[civ3::player(rules_state, e->owner)->government].relations;
	base = base + relations[civ3::player(rules_state, city->owner)->government]
	                      .bribery_modifier;
	int32_t won = 0;
	IdList* citizens = &city->citizens;
	for (int32_t i = 0; i <= citizens->last; ++i) {
		Citizen* z = find_citizen(citizens, i);
		if (!z) continue;
		int32_t chance = int32_t{e->chance} + base;
		if (z->race == civ3::player(rules_state, e->owner)->race) chance = chance + own_race;
		chance = chance < 0 ? 0 : chance > propaganda_most ? propaganda_most : chance;
		if (draw(rules_state, percent) < chance) ++won;
	}
	const int32_t size = city->population.size;
	if (size == 0 || (won * 100 == INT32_MIN && size == -1)) divide_error("Espionage::spread_propaganda");
	const bool captured = (won * 100) / size >= propaganda_share;
	const auto unhappy = [&] {
		city->propaganda_unhappy = city->propaganda_unhappy > won ? int32_t{city->propaganda_unhappy} : won;
		city->recompute_happiness(rules_state);
	};
	if (captured) {
		civ3::player(rules_state, e->owner)->capture_city(rules_state, city, nullptr, true, true);
		if (int32_t{city->owner} != e->owner) unhappy();
	} else {
		unhappy();
	}
	if (e->owner == civ3::game::the_interface().screen_player()) {
		text(0, city->name.ptr());
		text(1, capital_name(rules_state, city->owner));
		tell(popup, captured ? ::source_literals::str_espionage_propaganda_success.ptr() : ::source_literals::str_espionage_propaganda_failure.ptr());
	} else if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
		text(0, city->name.ptr());
		summary(captured ? ::source_literals::str_espionage_missed_propaganda_lost_city.ptr() : ::source_literals::str_espionage_missed_propaganda.ptr());
	}
}

// A success halves the city's shields, but no further than the cost of its
// order (city_order_cost, asked again where that is less), and is exposed
// at a second draw under 20; a failure is always exposed. The spy's person
// learns what the city built.
void civ3::Espionage::sabotage_production(civ3::GameState& rules_state) {
	Espionage* e = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	City* city = city_at(rules_state, e->city);
	if (!city) return;
	if (e->owner == civ3::game::the_interface().screen_player()) {
		text(0, city->name.ptr());
		text(4, capital_name(rules_state, city->owner));
	}
	const bool succeeded = draw(rules_state, percent) < e->chance;
	bool exposed = true;
	if (succeeded) {
		if (e->owner == civ3::game::the_interface().screen_player()) {
			set_key(::source_literals::str_espionage_sabotage_success.ptr());
			const int32_t id = city->order.id;
			if (city->order.type == int32_t{order_improvement})
				text(1, rules_state.scenario.buildings[id].name.ptr());
			else if (city->order.type == int32_t{order_unit})
				text(1, rules_state.scenario.unit_types[id].name.ptr());
		}
		key_exposed(rules_state, e, sabotage_exposed, exposed);
		const int32_t half = city->shields / 2;
		const int32_t cost = city->order_cost(rules_state);
		city->shields = half < cost ? half : city->order_cost(rules_state);
	} else if (e->owner == civ3::game::the_interface().screen_player()) {
		set_key(::source_literals::str_espionage_sabotage_failure.ptr());
	}
	if (exposed) {
		if (e->owner == civ3::game::the_interface().screen_player()) {
			text(2, of_player<&Player::leader_title>(rules_state, city->owner));
			text(3, of_player<&Player::leader_name>(rules_state, city->owner));
		} else if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
			spy_texts(rules_state, e->owner);
			text(3, city->name.ptr());
			summary(succeeded ? ::source_literals::str_espionage_caught_sabotaging_success.ptr() : ::source_literals::str_espionage_caught_sabotaging.ptr());
		}
		caught(rules_state, e, city);
	} else if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
		text(0, city->name.ptr());
		summary(::source_literals::str_espionage_missed_sabotaging.ptr());
	}
	if (e->owner == civ3::game::the_interface().screen_player()) tell(popup, civ3::temp_str().ptr());
}

// Where the city's owner has a spy in the spy's player, a success loses it
// and is exposed at a second draw under 10; a failure, or no spy, is always
// exposed. Nothing without the spy's own capital.
void civ3::Espionage::expose_spy(civ3::GameState& rules_state) {
	Espionage* e = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	City* city = city_at(rules_state, e->city);
	City* own = city_at(rules_state, civ3::player(rules_state, e->owner)->capital);
	if (!city || !own) return;
	if (e->owner == civ3::game::the_interface().screen_player()) {
		text(0, own->name.ptr());
		text(1, of_player<&Player::leader_title>(rules_state, city->owner));
		text(2, of_player<&Player::leader_name>(rules_state, city->owner));
	}
	const bool failed = draw(rules_state, percent) >= e->chance;
	uint8_t& spy = civ3::player(rules_state, city->owner)->spy[e->owner];
	const bool succeeded = spy && !failed;
	bool exposed = true;
	if (succeeded) {
		if (e->owner == civ3::game::the_interface().screen_player()) set_key(::source_literals::str_espionage_expose_spy_success.ptr());
		key_exposed(rules_state, e, exposure_exposed, exposed);
		spy = 0;
	} else if (e->owner == civ3::game::the_interface().screen_player()) {
		set_key(::source_literals::str_espionage_expose_spy_failure.ptr());
	}
	if (exposed) {
		if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
			spy_texts(rules_state, e->owner);
			text(3, own->name.ptr());
			summary(succeeded ? ::source_literals::str_espionage_caught_exposing_spy_success.ptr()
			                            : ::source_literals::str_espionage_caught_exposing_spy.ptr());
		}
		caught(rules_state, e, city);
	} else if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) {
		text(0, own->name.ptr());
		summary(::source_literals::str_espionage_missed_exposing_spy.ptr());
	}
	if (e->owner == civ3::game::the_interface().screen_player()) tell(popup, civ3::temp_str().ptr());
}


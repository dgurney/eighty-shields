// The missions' outcomes (civ3/include/civ3/game/espionage.h): each draws
// against the mission's chance, then for most a second draw for the result or
// for the spy being exposed, and tells the two players; an embassy opened,
// and the incident of a spy caught.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. The locals whose addresses the
// original passes on (neighbor_offset's offsets, the pronoun's buffer, the
// embassy's popup) stay where its frame has them, and the calls go below
// them, at the depths of the original's.

#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/game/unit_state.h"
#include "civ3/ui/aerial_view_parts.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/override.h"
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
#include "civ3/ui/game_popup.h"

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
using civ3::gaddr;
CIV3_GLOBAL(embassy_picture, embassy_picture, Sprite);
CIV3_GLOBAL(technology_thief, advisor_spy, int32_t);
CIV3_GLOBAL(technology_victim, advisor_victim, int32_t);
CIV3_GLOBAL(technology_target_city, advisor_city, gaddr<City>);

constexpr uint32_t none = 0xFFFFFFFFu;
// The embassy's game popup on the stack below the entry esp.

// The embassy picture's kind for popup_picture_set.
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }

int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
Player player_at(int32_t q) { return player(u32(q)); }
bool human(int32_t q) {
	return (civ3::the_game().human_players() & bit(civ3::player(q).id())) != 0;
}
City city_at(int32_t id) { return {the_city_list().object(id).as<City>()}; }
// The name of player q's capital, as the original reads it of no city too.
gaddr<char> capital_name(int32_t q) {
	return city_at(civ3::player(q).capital()).name().ptr();
}
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
int32_t draw(uint32_t limit) {
	return civ3::random::draw(civ3::the_game().random(), limit) & 0xFFFF;
}

// The game's temporary string, set, and appended to, as the original
// inlines strcpy's and strcat's.
void append(gaddr<const char> s) { civ3::bytes_of(temp_str()).strcat(Bytes(s)); }
void set_key(gaddr<const char> s) {
	civ3::temp_str().bytes()[0] = 0;
	append(s);
}

void text(uint32_t index, gaddr<const char> s) {
	civ3::engine::text_param_string(index, s, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
// What a message says of player q: its leader's title by its government
// and gender, the leader's name, title and pronoun, its noun and adjective.
// The original pushes two -1 before each that text_param_string then takes
// as its last two.
gaddr<char> government_title(int32_t q) {
	const int32_t government = civ3::player(q).government();
	const int32_t gender = players::leader_gender(player_at(q));
	return civ3::biq::government::leader_title(leader_titles().ptr(), government, gender);
}
template <auto Name>
civ3::gaddr<char> of_player(int32_t q) {
	return Name(player_at(q));
}
void tell(Popup popup, gaddr<const char> key) {
	popup.set_script_text(civ3::script_path().ptr(), key, static_cast<int32_t>(none), 0, 0, 0);
	civ3::ui::popup_show(popup, 0, 0);
}
void summary(gaddr<const char> key) {
	civ3::ui::main_gui_show_notice(the_main_gui(), key, nullptr);
}
// The spy's leader as the victim learns of it: the title, name and noun.
void spy_texts(int32_t spy) {
	text(0, government_title(spy));
	text(1, of_player<players::leader_name>(spy));
	text(2, of_player<players::civ_noun>(spy));
}

// The incident of e's spy caught by the city's owner.
void caught(const Espionage& e, const City& city) {
	civ3::players::spy_caught(player_at(city.owner()), e.owner(), e.kind() == kind_spy);
}

// The thefts of a tech and of the world map caught: the incident, then the
// spy's person told on the screen of the capital, the city, the victim's
// leader's title and name, or the victim's person told in the log.
void theft_caught(const Espionage& e, const City& city, Popup popup, gaddr<const char> told, gaddr<const char> logged) {
	caught(e, city);
	if (e.owner() == screen_player()) {
		text(0, capital_name(city.owner()));
		text(1, city.name().ptr());
		text(2, of_player<players::leader_title>(city.owner()));
		text(3, of_player<players::leader_name>(city.owner()));
		tell(popup, told);
	} else if (int32_t{city.owner()} == screen_player()) {
		spy_texts(e.owner());
		summary(logged);
	}
}

// The tiles around (x, y) that neighbor_offset's first `count` give,
// revealed to p where on the map: the offsets dx and dy at the original's
// places, the wrap by the map's (map_wrap_x and _y, or as the embassy
// inlines them).
template <class Wrap>
void reveal_around(const Player& p, int32_t x, int32_t y, gaddr<int32_t> dx, gaddr<int32_t> dy, Wrap wrap) {
	for (int32_t n = 0; n < revealed; ++n) {
		civ3::map::neighbor_offset(n, dx, dy);
		const auto [nx, ny] = wrap(plus(x, deref(dx)), plus(y, deref(dy)));
		const Map map = civ3::the_map();
		if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
		civ3::players::reveal_tile(p, nx, ny);
	}
}

// The thefts' and the sabotage's key, the expose's suffix, and the
// exposure's draw: the second key a success may end with.
void key_exposed(const Espionage& e, int32_t below, bool& exposed) {
	exposed = draw(percent) < below;
	if (exposed && e.owner() == screen_player()) append(::source_literals::str_espionage_exposed.ptr());
}

} // namespace

namespace civ3::players {

// Its embassy with q: the tiles around q's capital revealed to it. False
// without q's capital. The offsets of neighbor_offset are its argument's
// slot (q, read by then) and a local, and the original inlines the wrap.
bool establish_embassy(Player p, int32_t q) {
	civ3::storage_t<int32_t> result_storage{};
	int32_t q_slot_storage = q;
	p.embassy()[u32(q)] = 1;
	const City capital = city_at(civ3::player(q).capital());
	if (!capital) return false;
	const Map map = the_map();
	reveal_around(p, capital.x(), capital.y(), civ3::local_view<int32_t>(q_slot_storage).ptr(), civ3::local_view<int32_t>(result_storage).ptr(), [&](int32_t x, int32_t y) {
		              const uint32_t wraps = map.wrap_flags();
		              if (wraps & Map::wraps_x) x = x < 0 ? plus(x, map.width()) : x >= map.width() ? x - map.width() : x;
		              if (wraps & Map::wraps_y) y = y < 0 ? plus(y, map.height()) : y >= map.height() ? y - map.height() : y;
		              return std::pair{x, y};
	              });
	return true;
}

// The victim's count of spies caught; a spy (`by_spy`, of kind 2) is lost
// in it; an AI victim declares war where its slot roll_to_declare_war says.
void spy_caught(Player victim, int32_t spy, bool by_spy) {
	victim.relations()[u32(spy)][relation_spies_caught] += 1;
	if (by_spy) civ3::player(spy).spy()[u32(victim.id())] = 0;
	if (the_game().human_players() & bit(victim.id())) return;
	if (static_cast<uint8_t>(victim.roll_to_declare_war(spy)))
		declare_war(victim, spy, 0);
}

} // namespace civ3::players

namespace civ3::espionage {

// Embassies both ways. The spy's person sees the city on a popup of its own
// with the embassy's picture, then the city; the other's is told in the
// log. A failure is silent.
void establish_embassy(Espionage e) {
	const City city = city_at(e.city());
	if (!city || draw(percent) >= e.chance()) return;
	players::establish_embassy(player_at(e.owner()), int32_t{city.owner()});
	players::establish_embassy(player_at(city.owner()), e.owner());
	if (e.owner() == screen_player()) {
		civ3::storage_t<GamePopup> game_popup_storage{};
		const GamePopup game_popup = civ3::local_view<GamePopup>(game_popup_storage);
		const Popup popup = game_popup.popup();
		civ3::ui::construct_game_popup(game_popup);
		text(0, government_title(e.owner()));
		text(1, of_player<players::civ_adjective>(city.owner()));
		const Array<Field<int32_t>, 3> most = ui::aerial::city_level_max_sizes();
		const int32_t size = city.population().size();
		const uint32_t level = size > most[1] ? 2 : size > most[0] ? 1 : 0;
		text(2, the_scenario().rules().city_level_names()[level].ptr());
		text(3, city.name().ptr());
		popup.set_script_text(script_path().ptr(), ::source_literals::str_espionage_embassy_success.ptr(), -1, 0, 0, 0);
		const Sprite picture = embassy_picture();
		popup.unknown_13d8() = popup.picture_grid().pictures().count() == 0 ? picture.ptr() : nullptr;
		ui::popup_picture_set(popup.picture_grid(), picture.ptr(), nullptr, embassy_picture_kind);
		civ3::ui::popup_show(popup, 0, 0);
		civ3::cities::zoom_to(city, 0);
		civ3::ui::destroy_game_popup(game_popup);
		return;
	}
	if (int32_t{city.owner()} != screen_player()) return;
	text(0, government_title(city.owner()));
	text(1, of_player<players::leader_name>(e.owner()));
	text(2, of_player<players::civ_noun>(e.owner()));
	summary(::source_literals::str_espionage_foreign_embassy.ptr());
}

// The 21 tiles around the city revealed to the spy; its person sees the
// city. A failure is silent.
void investigate_city(Espionage e) {
	civ3::storage_t<int32_t> result_storage{};
	civ3::storage_t<int32_t> result_value{};
	const Popup popup = Popup(ui::get_popup_form());
	const City city = city_at(e.city());
	if (!city || draw(percent) >= e.chance()) return;
	const Map map = the_map();
	reveal_around(player_at(e.owner()), city.x(), city.y(), civ3::local_view<int32_t>(result_storage).ptr(), civ3::local_view<int32_t>(result_value).ptr(), [&](int32_t x, int32_t y) {
		              const int32_t nx = map::wrap_x(map, x);
		              return std::pair{nx, map::wrap_y(map, y)};
	              });
	if (e.owner() != screen_player()) return;
	text(0, capital_name(city.owner()));
	text(1, city.name().ptr());
	tell(popup, ::source_literals::str_espionage_investigation_success.ptr());
	civ3::cities::zoom_to(city, 0);
}

// At a second draw under 80 a tech the city's owner knows and the spy does
// not (one whose era is not -1): an AI takes the one it values most
// (player_best_tech_from), a person on the screen picks it on the science
// advisor, which offers the techs of the victim's era as the spy's.
// Without one, the spy's person is told it was unable.
void steal_tech(Espionage e) {
	const Popup popup = Popup(ui::get_popup_form());
	const City city = city_at(e.city());
	if (!city) return;
	if (draw(percent) >= e.chance()) {
		theft_caught(e, city, popup, ::source_literals::str_espionage_steal_tech_caught.ptr(), ::source_literals::str_espionage_caught_stealing_tech.ptr());
		return;
	}
	const int32_t victim = city.owner();
	if (draw(percent) >= theft_succeeds) {
		if (e.owner() != screen_player()) return;
		text(0, capital_name(victim));
		text(1, city.name().ptr());
		tell(popup, ::source_literals::str_espionage_steal_tech_failure.ptr());
		return;
	}
	bool found = false;
	const int32_t techs = civ3::the_scenario().tech_count();
	for (int32_t t = 0; t < techs && !found; ++t) {
		if (!players::has_tech(player_at(victim), t)) continue;
		if (players::has_tech(player_at(e.owner()), t)) continue;
		if (civ3::the_scenario().techs()[u32(t)].era() != -1) found = true;
	}
	if (!found) {
		if (e.owner() != screen_player()) return;
		text(0, capital_name(victim));
		text(1, of_player<players::civ_noun>(victim));
		text(2, government_title(e.owner()));
		tell(popup, ::source_literals::str_espionage_steal_tech_unable.ptr());
		return;
	}
	if (e.owner() == screen_player()) {
		text(0, capital_name(victim));
		text(1, of_player<players::civ_noun>(victim));
		tell(popup, ::source_literals::str_espionage_steal_tech_success.ptr());
	}
	if (!human(e.owner())) {
		const int32_t tech = static_cast<int32_t>(
			static_cast<uint32_t>(civ3::players::best_tech_from(player_at(e.owner()), victim)));
		if (tech == -1) return;
		if (multiplayer())
			net::unlock_technology(the_mp_object(), e.owner(), tech, 0, 1, 1);
		else
			civ3::players::unlock_technology(player_at(e.owner()), tech, 0, 1, 1);
		return;
	}
	if (e.owner() != screen_player()) return;
	Field<int32_t> era = civ3::player(victim).era();
	const int32_t kept = era;
	era = civ3::player(e.owner()).era();
	technology_thief() = e.owner();
	technology_victim() = victim;
	technology_target_city() = city;
	civ3::ui::advisors_open(civ3::the_advisors(), static_cast<int32_t>(science_advisor));
	civ3::player(city.owner()).era() = kept;
}

// At a second draw under 80 the city's owner's map revealed to the spy.
void steal_world_map(Espionage e) {
	const Popup popup = Popup(ui::get_popup_form());
	const City city = city_at(e.city());
	if (!city) return;
	if (draw(percent) >= e.chance()) {
		theft_caught(e, city, popup, ::source_literals::str_espionage_steal_map_caught.ptr(), ::source_literals::str_espionage_caught_stealing_map.ptr());
		return;
	}
	if (draw(percent) >= theft_succeeds) {
		if (e.owner() != screen_player()) return;
		text(0, capital_name(city.owner()));
		text(1, city.name().ptr());
		tell(popup, ::source_literals::str_espionage_steal_map_failure.ptr());
		return;
	}
	players::reveal_map(player_at(city.owner()), e.owner(), false);
	if (e.owner() != screen_player()) return;
	text(0, capital_name(city.owner()));
	text(1, of_player<players::civ_noun>(city.owner()));
	tell(popup, ::source_literals::str_espionage_steal_map_success.ptr());
}

// A spy planted (the owner's capital revealed to it), unless one was caught
// there before (unknown_d90, which the player's turn clears at one draw in
// 3): then, as on a failure, the incident and unknown_d90 set.
void plant_spy(Espionage e) {
	const Popup popup = Popup(ui::get_popup_form());
	const City city = city_at(e.city());
	if (!city) return;
	Field<uint8_t> was_caught = civ3::player(e.owner()).unknown_d90()[city.owner()];
	if (!was_caught && draw(percent) < e.chance()) {
		civ3::player(e.owner()).spy()[city.owner()] = 1;
		if (const City capital = city_at(civ3::player(city.owner()).capital()))
			players::reveal_tile(player_at(e.owner()), int32_t{capital.x()}, int32_t{capital.y()});
		if (e.owner() != screen_player()) return;
		text(0, city.name().ptr());
		tell(popup, ::source_literals::str_espionage_plant_spy_success.ptr());
		return;
	}
	caught(e, city);
	was_caught = 1;
	if (e.owner() == screen_player()) {
		text(0, city.name().ptr());
		text(1, of_player<players::leader_title>(city.owner()));
		text(2, of_player<players::leader_name>(city.owner()));
		tell(popup, ::source_literals::str_espionage_plant_spy_failure.ptr());
	} else if (int32_t{city.owner()} == screen_player()) {
		spy_texts(e.owner());
		summary(::source_literals::str_espionage_caught_spy.ptr());
	}
}

// A success shows the spy the city's owner's units (contact bit 0x40, which
// a network game sends where a person is either), and is exposed at a
// second draw under 10; a failure is always exposed. Exposed, the
// incident; the victim's person told in the log either way. The spy's
// person is told on the screen, the key built in temp_str.
void steal_plans(Espionage e) {
	const Popup popup = Popup(ui::get_popup_form());
	const City city = city_at(e.city());
	if (!city) return;
	const bool screen = e.owner() == screen_player();
	if (screen) {
		text(0, city.name().ptr());
		text(1, of_player<players::leader_title>(city.owner()));
		text(2, of_player<players::leader_name>(city.owner()));
	}
	const bool succeeded = draw(percent) < e.chance();
	bool exposed = true;
	if (succeeded) {
		if (e.owner() == screen_player()) {
			civ3::temp_str().bytes()[0] = 0;
			// The pronoun's buffer is the original's local, 0x18 below the entry esp.
			civ3::storage_t<char[0x18]> pronoun_storage{};
			const Text<0x18> pronoun = civ3::local_view<char[0x18]>(pronoun_storage);
			// The original passes eax, which leader_pronoun leaves as the buffer
			// (text_change_case's result, the text it is given).
			text(3, (civ3::players::leader_pronoun(player_at(city.owner()), pronoun.ptr(), 0x18), pronoun.ptr()));
			append(::source_literals::str_espionage_steal_plans_success.ptr());
		}
		key_exposed(e, plans_exposed, exposed);
		const int32_t victim = city.owner();
		if (multiplayer() && (human(e.owner()) || human(victim)))
			net::send_diplomacy(the_mp_object(), e.owner(), victim, mp_contact_plans, 0);
		else
			player_at(e.owner()).contact()[u32(victim)] |= contact_plans;
	} else if (e.owner() == screen_player()) {
		set_key(::source_literals::str_espionage_steal_plans_failure.ptr());
	}
	if (exposed) {
		if (int32_t{city.owner()} == screen_player()) {
			spy_texts(e.owner());
			summary(succeeded ? ::source_literals::str_espionage_caught_stealing_plans_success.ptr()
			                            : ::source_literals::str_espionage_caught_stealing_plans.ptr());
		}
		caught(e, city);
	} else if (int32_t{city.owner()} == screen_player()) {
		summary(::source_literals::str_espionage_missed_stealing_plans.ptr());
	}
	if (e.owner() == screen_player()) tell(popup, civ3::temp_str().ptr());
}

// Each of the city's citizens draws against the chance, less 5 for each of
// its units, 40 in the capital, 20 for an improvement of flag 0x80, 10 for
// status 2, plus 10 for status 1 and the bribery modifier of the spy's
// government against the owner's, plus 20 for one of the spy's race, at
// most 95. With three in four won the spy captures the city; then, or
// lost, the city's unhappiness from propaganda is at least the citizens
// won.
void spread_propaganda(Espionage e) {
	const Popup popup = Popup(ui::get_popup_form());
	const City city = city_at(e.city());
	if (!city) return;
	int32_t base = times(-per_unit, map::count_units_at(int32_t{city.x()}, int32_t{city.y()}, u32(unit_filter), -1, 0, -1));
	if (city.id() == civ3::player(city.owner()).capital()) base -= capital_penalty;
	if (static_cast<uint32_t>(civ3::cities::count_improvements_with_flag(city, u32(propaganda_flag)))) base -= improvement_penalty;
	if ((city.status() & 2) == 2) base -= status_effect;
	if ((city.status() & 1) == 1) base += status_effect;
	const auto governments = civ3::the_scenario().governments();
	const civ3::Ptr<civ3::biq::GovernmentRelation> relations = governments[u32(civ3::player(e.owner()).government())].relations();
	base = plus(base, relations[u32(civ3::player(city.owner()).government())]
	                      .bribery_modifier());
	int32_t won = 0;
	const IdList citizens = city.citizens();
	for (int32_t i = 0; i <= citizens.last(); ++i) {
		const Citizen z = find_citizen(citizens, i);
		if (!z) continue;
		int32_t chance = plus(int32_t{e.chance()}, base);
		if (z.race() == civ3::player(e.owner()).race()) chance = plus(chance, own_race);
		chance = chance < 0 ? 0 : chance > propaganda_most ? propaganda_most : chance;
		if (draw(percent) < chance) ++won;
	}
	const int32_t size = city.population().size();
	if (size == 0 || (times(won, 100) == INT32_MIN && size == -1)) divide_error("espionage_spread_propaganda");
	const bool captured = times(won, 100) / size >= propaganda_share;
	const auto unhappy = [&] {
		city.propaganda_unhappy() = city.propaganda_unhappy() > won ? int32_t{city.propaganda_unhappy()} : won;
		cities::recompute_happiness(city);
	};
	if (captured) {
		players::capture_city(player_at(e.owner()), city, Unit{0}, true, true);
		if (int32_t{city.owner()} != e.owner()) unhappy();
	} else {
		unhappy();
	}
	if (e.owner() == screen_player()) {
		text(0, city.name().ptr());
		text(1, capital_name(city.owner()));
		tell(popup, captured ? ::source_literals::str_espionage_propaganda_success.ptr() : ::source_literals::str_espionage_propaganda_failure.ptr());
	} else if (int32_t{city.owner()} == screen_player()) {
		text(0, city.name().ptr());
		summary(captured ? ::source_literals::str_espionage_missed_propaganda_lost_city.ptr() : ::source_literals::str_espionage_missed_propaganda.ptr());
	}
}

// A success halves the city's shields, but no further than the cost of its
// order (city_order_cost, asked again where that is less), and is exposed
// at a second draw under 20; a failure is always exposed. The spy's person
// learns what the city built.
void sabotage_production(Espionage e) {
	const Popup popup = Popup(ui::get_popup_form());
	const City city = city_at(e.city());
	if (!city) return;
	if (e.owner() == screen_player()) {
		text(0, city.name().ptr());
		text(4, capital_name(city.owner()));
	}
	const bool succeeded = draw(percent) < e.chance();
	bool exposed = true;
	if (succeeded) {
		if (e.owner() == screen_player()) {
			set_key(::source_literals::str_espionage_sabotage_success.ptr());
			const int32_t id = city.order().id();
			if (city.order().type() == int32_t{order_improvement})
				text(1, civ3::the_scenario().buildings()[u32(id)].name().ptr());
			else if (city.order().type() == int32_t{order_unit})
				text(1, civ3::the_scenario().unit_types()[u32(id)].name().ptr());
		}
		key_exposed(e, sabotage_exposed, exposed);
		const int32_t half = city.shields() / 2;
		const int32_t cost = civ3::cities::order_cost(city);
		city.shields() = half < cost ? half : civ3::cities::order_cost(city);
	} else if (e.owner() == screen_player()) {
		set_key(::source_literals::str_espionage_sabotage_failure.ptr());
	}
	if (exposed) {
		if (e.owner() == screen_player()) {
			text(2, of_player<players::leader_title>(city.owner()));
			text(3, of_player<players::leader_name>(city.owner()));
		} else if (int32_t{city.owner()} == screen_player()) {
			spy_texts(e.owner());
			text(3, city.name().ptr());
			summary(succeeded ? ::source_literals::str_espionage_caught_sabotaging_success.ptr() : ::source_literals::str_espionage_caught_sabotaging.ptr());
		}
		caught(e, city);
	} else if (int32_t{city.owner()} == screen_player()) {
		text(0, city.name().ptr());
		summary(::source_literals::str_espionage_missed_sabotaging.ptr());
	}
	if (e.owner() == screen_player()) tell(popup, civ3::temp_str().ptr());
}

// Where the city's owner has a spy in the spy's player, a success loses it
// and is exposed at a second draw under 10; a failure, or no spy, is always
// exposed. Nothing without the spy's own capital.
void expose_spy(Espionage e) {
	const Popup popup = Popup(ui::get_popup_form());
	const City city = city_at(e.city());
	const City own = city_at(civ3::player(e.owner()).capital());
	if (!city || !own) return;
	if (e.owner() == screen_player()) {
		text(0, own.name().ptr());
		text(1, of_player<players::leader_title>(city.owner()));
		text(2, of_player<players::leader_name>(city.owner()));
	}
	const bool failed = draw(percent) >= e.chance();
	Field<uint8_t> spy = civ3::player(city.owner()).spy()[u32(e.owner())];
	const bool succeeded = spy && !failed;
	bool exposed = true;
	if (succeeded) {
		if (e.owner() == screen_player()) set_key(::source_literals::str_espionage_expose_spy_success.ptr());
		key_exposed(e, exposure_exposed, exposed);
		spy = 0;
	} else if (e.owner() == screen_player()) {
		set_key(::source_literals::str_espionage_expose_spy_failure.ptr());
	}
	if (exposed) {
		if (int32_t{city.owner()} == screen_player()) {
			spy_texts(e.owner());
			text(3, own.name().ptr());
			summary(succeeded ? ::source_literals::str_espionage_caught_exposing_spy_success.ptr()
			                            : ::source_literals::str_espionage_caught_exposing_spy.ptr());
		}
		caught(e, city);
	} else if (int32_t{city.owner()} == screen_player()) {
		text(0, own.name().ptr());
		summary(::source_literals::str_espionage_missed_exposing_spy.ptr());
	}
	if (e.owner() == screen_player()) tell(popup, civ3::temp_str().ptr());
}

} // namespace civ3::espionage


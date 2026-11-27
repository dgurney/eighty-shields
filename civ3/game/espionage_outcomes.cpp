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
using rc::Cpu;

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

int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
Player player_at(const Cpu& c, int32_t q) { return player(c, u32(q)); }
bool human(const Cpu& c, int32_t q) {
	return (civ3::the_game(c).human_players() & bit(civ3::player(c, q).id())) != 0;
}
City city_at(const Cpu& c, int32_t id) { return {c, the_city_list(c).object(id).as<City>()}; }
// The name of player q's capital, as the original reads it of no city too.
gaddr<char> capital_name(const Cpu& c, int32_t q) {
	return city_at(c, civ3::player(c, q).capital()).name().ptr();
}
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
int32_t draw(Cpu& c, uint32_t depth, uint32_t limit) {
	return civ3::direct_at<civ3::random::draw>(c, depth, civ3::the_game(c).random(), limit) & 0xFFFF;
}

// The game's temporary string, set, and appended to, as the original
// inlines strcpy's and strcat's.
void append(Cpu& c, gaddr<const char> s) { civ3::bytes_of(temp_str(c)).strcat(Bytes(c, s)); }
void set_key(Cpu& c, gaddr<const char> s) {
	civ3::temp_str(c).bytes()[0] = 0;
	append(c, s);
}

void text(Cpu& c, uint32_t depth, uint32_t index, gaddr<const char> s) {
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, index, s, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
}
// What a message says of player q: its leader's title by its government
// and gender, the leader's name, title and pronoun, its noun and adjective.
// The original pushes two -1 before each that text_param_string then takes
// as its last two.
gaddr<char> government_title(Cpu& c, uint32_t depth, int32_t q) {
	const int32_t government = civ3::player(c, q).government();
	const int32_t gender = direct_at<players::leader_gender>(c, depth + 8, player_at(c, q));
	return civ3::direct_at<civ3::biq::government::leader_title>(c, depth, leader_titles(c).ptr(), government, gender);
}
template <auto Name>
civ3::gaddr<char> of_player(Cpu& c, uint32_t depth, int32_t q) {
	return direct_at<Name>(c, depth + 8, player_at(c, q));
}
void tell(Cpu& c, uint32_t depth, Popup popup, gaddr<const char> key) {
	popup.set_script_text_at(c, depth, civ3::script_path(c).ptr(), key, static_cast<int32_t>(none), 0, 0, 0);
	civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0);
}
void summary(Cpu& c, uint32_t depth, gaddr<const char> key) {
	civ3::direct_at<civ3::ui::main_gui_show_notice>(c, depth, the_main_gui(c), key,
		nullptr);
}
// The spy's leader as the victim learns of it: the title, name and noun.
void spy_texts(Cpu& c, uint32_t depth, int32_t spy) {
	text(c, depth, 0, government_title(c, depth, spy));
	text(c, depth, 1, of_player<players::leader_name>(c, depth, spy));
	text(c, depth, 2, of_player<players::civ_noun>(c, depth, spy));
}

// The incident of e's spy caught by the city's owner.
void caught(Cpu& c, uint32_t depth, const Espionage& e, const City& city) {
	civ3::direct_at<civ3::players::spy_caught>(c, depth, player_at(c, city.owner()), e.owner(), e.kind() == kind_spy);
}

// The thefts of a tech and of the world map caught: the incident, then the
// spy's person told on the screen of the capital, the city, the victim's
// leader's title and name, or the victim's person told in the log.
void theft_caught(Cpu& c, uint32_t depth, const Espionage& e, const City& city, Popup popup, gaddr<const char> told,
                  gaddr<const char> logged) {
	caught(c, depth, e, city);
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, capital_name(c, city.owner()));
		text(c, depth, 1, city.name().ptr());
		text(c, depth, 2, of_player<players::leader_title>(c, depth, city.owner()));
		text(c, depth, 3, of_player<players::leader_name>(c, depth, city.owner()));
		tell(c, depth, popup, told);
	} else if (int32_t{city.owner()} == screen_player(c)) {
		spy_texts(c, depth, e.owner());
		summary(c, depth, logged);
	}
}

// The tiles around (x, y) that neighbor_offset's first `count` give,
// revealed to p where on the map: the offsets dx and dy at the original's
// places, the wrap by the map's (map_wrap_x and _y, or as the embassy
// inlines them).
template <class Wrap>
void reveal_around(Cpu& c, uint32_t depth, const Player& p, int32_t x, int32_t y, gaddr<int32_t> dx, gaddr<int32_t> dy,
                   Wrap wrap) {
	for (int32_t n = 0; n < revealed; ++n) {
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, dx, dy);
		const auto [nx, ny] = wrap(plus(x, deref(c, dx)), plus(y, deref(c, dy)));
		const Map map = civ3::the_map(c);
		if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
		civ3::direct_at<civ3::players::reveal_tile>(c, depth, p, nx, ny);
	}
}

// The thefts' and the sabotage's key, the expose's suffix, and the
// exposure's draw: the second key a success may end with.
void key_exposed(Cpu& c, uint32_t depth, const Espionage& e, int32_t below, bool& exposed) {
	exposed = draw(c, depth, percent) < below;
	if (exposed && e.owner() == screen_player(c)) append(c, ::source_literals::str_espionage_exposed.ptr());
}

} // namespace

namespace civ3::players {

// Its embassy with q: the tiles around q's capital revealed to it. False
// without q's capital. The offsets of neighbor_offset are its argument's
// slot (q, read by then) and a local, and the original inlines the wrap.
bool establish_embassy(rc::Cpu& c, Player p, int32_t q) {
	civ3::storage_t<int32_t> result_storage{};
	int32_t q_slot_storage = q;
	constexpr uint32_t depth = 0x14;
	p.embassy()[u32(q)] = 1;
	const City capital = city_at(c, civ3::player(c, q).capital());
	if (!capital) return false;
	const Map map = the_map(c);
	reveal_around(c, depth, p, capital.x(), capital.y(), civ3::local_view<int32_t>(q_slot_storage).ptr(), civ3::local_view<int32_t>(result_storage).ptr(),
	              [&](int32_t x, int32_t y) {
		              const uint32_t wraps = map.wrap_flags();
		              if (wraps & Map::wraps_x) x = x < 0 ? plus(x, map.width()) : x >= map.width() ? x - map.width() : x;
		              if (wraps & Map::wraps_y) y = y < 0 ? plus(y, map.height()) : y >= map.height() ? y - map.height() : y;
		              return std::pair{x, y};
	              });
	return true;
}

// The victim's count of spies caught; a spy (`by_spy`, of kind 2) is lost
// in it; an AI victim declares war where its slot roll_to_declare_war says.
void spy_caught(rc::Cpu& c, Player victim, int32_t spy, bool by_spy) {
	constexpr uint32_t depth = 8;
	victim.relations()[u32(spy)][relation_spies_caught] += 1;
	if (by_spy) civ3::player(c, spy).spy()[u32(victim.id())] = 0;
	if (the_game(c).human_players() & bit(victim.id())) return;
	if (static_cast<uint8_t>(victim.roll_to_declare_war_at(c, depth, spy)))
		direct_at<declare_war>(c, depth, victim, spy, 0);
}

} // namespace civ3::players

namespace civ3::espionage {

// Embassies both ways. The spy's person sees the city on a popup of its own
// with the embassy's picture, then the city; the other's is told in the
// log. A failure is silent.
void establish_embassy(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x26cc;
	const City city = city_at(c, e.city());
	if (!city || draw(c, depth, percent) >= e.chance()) return;
	direct_at<players::establish_embassy>(c, depth, player_at(c, e.owner()), int32_t{city.owner()});
	direct_at<players::establish_embassy>(c, depth, player_at(c, city.owner()), e.owner());
	if (e.owner() == screen_player(c)) {
		civ3::storage_t<GamePopup> game_popup_storage{};
		const GamePopup game_popup = civ3::local_view<GamePopup>(game_popup_storage);
		const Popup popup = game_popup.popup();
		civ3::ui::construct_game_popup(c, depth, game_popup);
		text(c, depth, 0, government_title(c, depth, e.owner()));
		text(c, depth, 1, of_player<players::civ_adjective>(c, depth, city.owner()));
		const Array<Field<int32_t>, 3> most = ui::aerial::city_level_max_sizes(c);
		const int32_t size = city.population().size();
		const uint32_t level = size > most[1] ? 2 : size > most[0] ? 1 : 0;
		text(c, depth, 2, the_scenario(c).rules().city_level_names()[level].ptr());
		text(c, depth, 3, city.name().ptr());
		popup.set_script_text_at(c, depth, script_path(c).ptr(),
			::source_literals::str_espionage_embassy_success.ptr(), -1, 0, 0, 0);
		const Sprite picture = embassy_picture(c);
		popup.unknown_13d8() = popup.picture_grid().pictures().count() == 0 ? picture.ptr() : nullptr;
		direct_at<ui::popup_picture_set>(c, depth, popup.picture_grid(), picture.ptr(), nullptr, embassy_picture_kind);
		civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0);
		civ3::direct_at<civ3::cities::zoom_to>(c, depth, city, 0);
		civ3::ui::destroy_game_popup(c, depth, game_popup);
		return;
	}
	if (int32_t{city.owner()} != screen_player(c)) return;
	text(c, depth, 0, government_title(c, depth, city.owner()));
	text(c, depth, 1, of_player<players::leader_name>(c, depth, e.owner()));
	text(c, depth, 2, of_player<players::civ_noun>(c, depth, e.owner()));
	summary(c, depth, ::source_literals::str_espionage_foreign_embassy.ptr());
}

// The 21 tiles around the city revealed to the spy; its person sees the
// city. A failure is silent.
void investigate_city(rc::Cpu& c, Espionage e) {
	civ3::storage_t<int32_t> result_storage{};
	civ3::storage_t<int32_t> result_value{};
	constexpr uint32_t depth = 0x18, loop_depth = 0x1c;
	const Popup popup = Popup(c, direct_at<ui::get_popup_form>(c, depth));
	const City city = city_at(c, e.city());
	if (!city || draw(c, depth, percent) >= e.chance()) return;
	const Map map = the_map(c);
	reveal_around(c, loop_depth, player_at(c, e.owner()), city.x(), city.y(), civ3::local_view<int32_t>(result_storage).ptr(),
	              civ3::local_view<int32_t>(result_value).ptr(), [&](int32_t x, int32_t y) {
		              const int32_t nx = direct_at<map::wrap_x>(c, loop_depth, map, x);
		              return std::pair{nx, direct_at<map::wrap_y>(c, loop_depth, map, y)};
	              });
	if (e.owner() != screen_player(c)) return;
	text(c, depth, 0, capital_name(c, city.owner()));
	text(c, depth, 1, city.name().ptr());
	tell(c, depth, popup, ::source_literals::str_espionage_investigation_success.ptr());
	civ3::direct_at<civ3::cities::zoom_to>(c, depth, city, 0);
}

// At a second draw under 80 a tech the city's owner knows and the spy does
// not (one whose era is not -1): an AI takes the one it values most
// (player_best_tech_from), a person on the screen picks it on the science
// advisor, which offers the techs of the victim's era as the spy's.
// Without one, the spy's person is told it was unable.
void steal_tech(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x1c;
	const Popup popup = Popup(c, direct_at<ui::get_popup_form>(c, depth));
	const City city = city_at(c, e.city());
	if (!city) return;
	if (draw(c, depth, percent) >= e.chance()) {
		theft_caught(c, depth, e, city, popup, ::source_literals::str_espionage_steal_tech_caught.ptr(),
		             ::source_literals::str_espionage_caught_stealing_tech.ptr());
		return;
	}
	const int32_t victim = city.owner();
	if (draw(c, depth, percent) >= theft_succeeds) {
		if (e.owner() != screen_player(c)) return;
		text(c, depth, 0, capital_name(c, victim));
		text(c, depth, 1, city.name().ptr());
		tell(c, depth, popup, ::source_literals::str_espionage_steal_tech_failure.ptr());
		return;
	}
	bool found = false;
	const int32_t techs = civ3::the_scenario(c).tech_count();
	for (int32_t t = 0; t < techs && !found; ++t) {
		if (!direct_at<players::has_tech>(c, depth, player_at(c, victim), t)) continue;
		if (direct_at<players::has_tech>(c, depth, player_at(c, e.owner()), t)) continue;
		if (civ3::the_scenario(c).techs()[u32(t)].era() != -1) found = true;
	}
	if (!found) {
		if (e.owner() != screen_player(c)) return;
		text(c, depth, 0, capital_name(c, victim));
		text(c, depth, 1, of_player<players::civ_noun>(c, depth, victim));
		text(c, depth, 2, government_title(c, depth, e.owner()));
		tell(c, depth, popup, ::source_literals::str_espionage_steal_tech_unable.ptr());
		return;
	}
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, capital_name(c, victim));
		text(c, depth, 1, of_player<players::civ_noun>(c, depth, victim));
		tell(c, depth, popup, ::source_literals::str_espionage_steal_tech_success.ptr());
	}
	if (!human(c, e.owner())) {
		const int32_t tech = static_cast<int32_t>(
			static_cast<uint32_t>(civ3::direct_at<civ3::players::best_tech_from>(c, depth, player_at(c, e.owner()),
				victim)));
		if (tech == -1) return;
		if (multiplayer(c, depth))
			direct_at<net::unlock_technology>(c, depth, the_mp_object(c), e.owner(), tech, 0, 1, 1);
		else
			civ3::direct_at<civ3::players::unlock_technology>(c, depth,
				player_at(c, e.owner()), tech, 0, 1, 1);
		return;
	}
	if (e.owner() != screen_player(c)) return;
	Field<int32_t> era = civ3::player(c, victim).era();
	const int32_t kept = era;
	era = civ3::player(c, e.owner()).era();
	technology_thief(c) = e.owner();
	technology_victim(c) = victim;
	technology_target_city(c) = city;
	civ3::direct_at<civ3::ui::advisors_open>(c, depth, civ3::the_advisors(c),
		static_cast<int32_t>(science_advisor));
	civ3::player(c, city.owner()).era() = kept;
}

// At a second draw under 80 the city's owner's map revealed to the spy.
void steal_world_map(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x10;
	const Popup popup = Popup(c, direct_at<ui::get_popup_form>(c, depth));
	const City city = city_at(c, e.city());
	if (!city) return;
	if (draw(c, depth, percent) >= e.chance()) {
		theft_caught(c, depth, e, city, popup, ::source_literals::str_espionage_steal_map_caught.ptr(),
		             ::source_literals::str_espionage_caught_stealing_map.ptr());
		return;
	}
	if (draw(c, depth, percent) >= theft_succeeds) {
		if (e.owner() != screen_player(c)) return;
		text(c, depth, 0, capital_name(c, city.owner()));
		text(c, depth, 1, city.name().ptr());
		tell(c, depth, popup, ::source_literals::str_espionage_steal_map_failure.ptr());
		return;
	}
	direct_at<players::reveal_map>(c, depth, player_at(c, city.owner()), e.owner(), false);
	if (e.owner() != screen_player(c)) return;
	text(c, depth, 0, capital_name(c, city.owner()));
	text(c, depth, 1, of_player<players::civ_noun>(c, depth, city.owner()));
	tell(c, depth, popup, ::source_literals::str_espionage_steal_map_success.ptr());
}

// A spy planted (the owner's capital revealed to it), unless one was caught
// there before (unknown_d90, which the player's turn clears at one draw in
// 3): then, as on a failure, the incident and unknown_d90 set.
void plant_spy(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x10;
	const Popup popup = Popup(c, direct_at<ui::get_popup_form>(c, depth));
	const City city = city_at(c, e.city());
	if (!city) return;
	Field<uint8_t> was_caught = civ3::player(c, e.owner()).unknown_d90()[city.owner()];
	if (!was_caught && draw(c, depth, percent) < e.chance()) {
		civ3::player(c, e.owner()).spy()[city.owner()] = 1;
		if (const City capital = city_at(c, civ3::player(c, city.owner()).capital()))
			direct_at<players::reveal_tile>(c, depth, player_at(c, e.owner()), int32_t{capital.x()}, int32_t{capital.y()});
		if (e.owner() != screen_player(c)) return;
		text(c, depth, 0, city.name().ptr());
		tell(c, depth, popup, ::source_literals::str_espionage_plant_spy_success.ptr());
		return;
	}
	caught(c, depth, e, city);
	was_caught = 1;
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, city.name().ptr());
		text(c, depth, 1, of_player<players::leader_title>(c, depth, city.owner()));
		text(c, depth, 2, of_player<players::leader_name>(c, depth, city.owner()));
		tell(c, depth, popup, ::source_literals::str_espionage_plant_spy_failure.ptr());
	} else if (int32_t{city.owner()} == screen_player(c)) {
		spy_texts(c, depth, e.owner());
		summary(c, depth, ::source_literals::str_espionage_caught_spy.ptr());
	}
}

// A success shows the spy the city's owner's units (contact bit 0x40, which
// a network game sends where a person is either), and is exposed at a
// second draw under 10; a failure is always exposed. Exposed, the
// incident; the victim's person told in the log either way. The spy's
// person is told on the screen, the key built in temp_str.
void steal_plans(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x30, inner = 0x34;
	const Popup popup = Popup(c, direct_at<ui::get_popup_form>(c, depth));
	const City city = city_at(c, e.city());
	if (!city) return;
	const bool screen = e.owner() == screen_player(c);
	if (screen) {
		text(c, depth, 0, city.name().ptr());
		text(c, depth, 1, of_player<players::leader_title>(c, depth, city.owner()));
		text(c, depth, 2, of_player<players::leader_name>(c, depth, city.owner()));
	}
	const bool succeeded = draw(c, inner, percent) < e.chance();
	bool exposed = true;
	if (succeeded) {
		if (e.owner() == screen_player(c)) {
			civ3::temp_str(c).bytes()[0] = 0;
			// The pronoun's buffer is the original's local, 0x18 below the entry esp.
			civ3::storage_t<char[0x18]> pronoun_storage{};
			const Text<0x18> pronoun = civ3::local_view<char[0x18]>(pronoun_storage);
			// The original passes eax, which leader_pronoun leaves as the buffer
			// (text_change_case's result, the text it is given).
			text(c, inner, 3, (civ3::direct_at<civ3::players::leader_pronoun>(c, inner,
				player_at(c, city.owner()), pronoun.ptr(), 0x18), pronoun.ptr()));
			append(c, ::source_literals::str_espionage_steal_plans_success.ptr());
		}
		key_exposed(c, inner, e, plans_exposed, exposed);
		const int32_t victim = city.owner();
		if (multiplayer(c, inner) && (human(c, e.owner()) || human(c, victim)))
			direct_at<net::send_diplomacy>(c, inner, the_mp_object(c), e.owner(), victim, mp_contact_plans, 0);
		else
			player_at(c, e.owner()).contact()[u32(victim)] |= contact_plans;
	} else if (e.owner() == screen_player(c)) {
		set_key(c, ::source_literals::str_espionage_steal_plans_failure.ptr());
	}
	if (exposed) {
		if (int32_t{city.owner()} == screen_player(c)) {
			spy_texts(c, inner, e.owner());
			summary(c, inner, succeeded ? ::source_literals::str_espionage_caught_stealing_plans_success.ptr()
			                            : ::source_literals::str_espionage_caught_stealing_plans.ptr());
		}
		caught(c, inner, e, city);
	} else if (int32_t{city.owner()} == screen_player(c)) {
		summary(c, inner, ::source_literals::str_espionage_missed_stealing_plans.ptr());
	}
	if (e.owner() == screen_player(c)) tell(c, depth, popup, civ3::temp_str(c).ptr());
}

// Each of the city's citizens draws against the chance, less 5 for each of
// its units, 40 in the capital, 20 for an improvement of flag 0x80, 10 for
// status 2, plus 10 for status 1 and the bribery modifier of the spy's
// government against the owner's, plus 20 for one of the spy's race, at
// most 95. With three in four won the spy captures the city; then, or
// lost, the city's unhappiness from propaganda is at least the citizens
// won.
void spread_propaganda(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x18, inner = 0x1c;
	const Popup popup = Popup(c, direct_at<ui::get_popup_form>(c, depth));
	const City city = city_at(c, e.city());
	if (!city) return;
	int32_t base = times(-per_unit, direct_at<map::count_units_at>(c, inner, int32_t{city.x()}, int32_t{city.y()},
	                                                                u32(unit_filter), -1, 0, -1));
	if (city.id() == civ3::player(c, city.owner()).capital()) base -= capital_penalty;
	if (static_cast<uint32_t>(civ3::direct_at<civ3::cities::count_improvements_with_flag>(c, inner, city,
		u32(propaganda_flag)))) base -= improvement_penalty;
	if ((city.status() & 2) == 2) base -= status_effect;
	if ((city.status() & 1) == 1) base += status_effect;
	const auto governments = civ3::the_scenario(c).governments();
	const civ3::Ptr<civ3::biq::GovernmentRelation> relations = governments[u32(civ3::player(c, e.owner()).government())].relations();
	base = plus(base, relations[u32(civ3::player(c, city.owner()).government())]
	                      .bribery_modifier());
	int32_t won = 0;
	const IdList citizens = city.citizens();
	for (int32_t i = 0; i <= citizens.last(); ++i) {
		const Citizen z = find_citizen(citizens, i);
		if (!z) continue;
		int32_t chance = plus(int32_t{e.chance()}, base);
		if (z.race() == civ3::player(c, e.owner()).race()) chance = plus(chance, own_race);
		chance = chance < 0 ? 0 : chance > propaganda_most ? propaganda_most : chance;
		if (draw(c, inner, percent) < chance) ++won;
	}
	const int32_t size = city.population().size();
	if (size == 0 || (times(won, 100) == INT32_MIN && size == -1)) divide_error(c, "espionage_spread_propaganda");
	const bool captured = times(won, 100) / size >= propaganda_share;
	const auto unhappy = [&] {
		city.propaganda_unhappy() = city.propaganda_unhappy() > won ? int32_t{city.propaganda_unhappy()} : won;
		direct_at<cities::recompute_happiness>(c, depth, city);
	};
	if (captured) {
		direct_at<players::capture_city>(c, depth, player_at(c, e.owner()), city, Unit{c, 0}, true, true);
		if (int32_t{city.owner()} != e.owner()) unhappy();
	} else {
		unhappy();
	}
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, city.name().ptr());
		text(c, depth, 1, capital_name(c, city.owner()));
		tell(c, depth, popup, captured ? ::source_literals::str_espionage_propaganda_success.ptr() : ::source_literals::str_espionage_propaganda_failure.ptr());
	} else if (int32_t{city.owner()} == screen_player(c)) {
		text(c, depth, 0, city.name().ptr());
		summary(c, depth, captured ? ::source_literals::str_espionage_missed_propaganda_lost_city.ptr() : ::source_literals::str_espionage_missed_propaganda.ptr());
	}
}

// A success halves the city's shields, but no further than the cost of its
// order (city_order_cost, asked again where that is less), and is exposed
// at a second draw under 20; a failure is always exposed. The spy's person
// learns what the city built.
void sabotage_production(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x14, inner = 0x18;
	const Popup popup = Popup(c, direct_at<ui::get_popup_form>(c, depth));
	const City city = city_at(c, e.city());
	if (!city) return;
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, city.name().ptr());
		text(c, depth, 4, capital_name(c, city.owner()));
	}
	const bool succeeded = draw(c, inner, percent) < e.chance();
	bool exposed = true;
	if (succeeded) {
		if (e.owner() == screen_player(c)) {
			set_key(c, ::source_literals::str_espionage_sabotage_success.ptr());
			const int32_t id = city.order().id();
			if (city.order().type() == int32_t{order_improvement})
				text(c, inner, 1, civ3::the_scenario(c).buildings()[u32(id)].name().ptr());
			else if (city.order().type() == int32_t{order_unit})
				text(c, inner, 1, civ3::the_scenario(c).unit_types()[u32(id)].name().ptr());
		}
		key_exposed(c, inner, e, sabotage_exposed, exposed);
		const int32_t half = city.shields() / 2;
		const int32_t cost = civ3::direct_at<civ3::cities::order_cost>(c, inner,
			city);
		city.shields() = half < cost ? half : civ3::direct_at<civ3::cities::order_cost>(c,
			inner, city);
	} else if (e.owner() == screen_player(c)) {
		set_key(c, ::source_literals::str_espionage_sabotage_failure.ptr());
	}
	if (exposed) {
		if (e.owner() == screen_player(c)) {
			text(c, inner, 2, of_player<players::leader_title>(c, inner, city.owner()));
			text(c, inner, 3, of_player<players::leader_name>(c, inner, city.owner()));
		} else if (int32_t{city.owner()} == screen_player(c)) {
			spy_texts(c, inner, e.owner());
			text(c, inner, 3, city.name().ptr());
			summary(c, inner, succeeded ? ::source_literals::str_espionage_caught_sabotaging_success.ptr() : ::source_literals::str_espionage_caught_sabotaging.ptr());
		}
		caught(c, inner, e, city);
	} else if (int32_t{city.owner()} == screen_player(c)) {
		text(c, inner, 0, city.name().ptr());
		summary(c, inner, ::source_literals::str_espionage_missed_sabotaging.ptr());
	}
	if (e.owner() == screen_player(c)) tell(c, depth, popup, civ3::temp_str(c).ptr());
}

// Where the city's owner has a spy in the spy's player, a success loses it
// and is exposed at a second draw under 10; a failure, or no spy, is always
// exposed. Nothing without the spy's own capital.
void expose_spy(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x20;
	const Popup popup = Popup(c, direct_at<ui::get_popup_form>(c, depth));
	const City city = city_at(c, e.city());
	const City own = city_at(c, civ3::player(c, e.owner()).capital());
	if (!city || !own) return;
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, own.name().ptr());
		text(c, depth, 1, of_player<players::leader_title>(c, depth, city.owner()));
		text(c, depth, 2, of_player<players::leader_name>(c, depth, city.owner()));
	}
	const bool failed = draw(c, depth, percent) >= e.chance();
	Field<uint8_t> spy = civ3::player(c, city.owner()).spy()[u32(e.owner())];
	const bool succeeded = spy && !failed;
	bool exposed = true;
	if (succeeded) {
		if (e.owner() == screen_player(c)) set_key(c, ::source_literals::str_espionage_expose_spy_success.ptr());
		key_exposed(c, depth, e, exposure_exposed, exposed);
		spy = 0;
	} else if (e.owner() == screen_player(c)) {
		set_key(c, ::source_literals::str_espionage_expose_spy_failure.ptr());
	}
	if (exposed) {
		if (int32_t{city.owner()} == screen_player(c)) {
			spy_texts(c, depth, e.owner());
			text(c, depth, 3, own.name().ptr());
			summary(c, depth, succeeded ? ::source_literals::str_espionage_caught_exposing_spy_success.ptr()
			                            : ::source_literals::str_espionage_caught_exposing_spy.ptr());
		}
		caught(c, depth, e, city);
	} else if (int32_t{city.owner()} == screen_player(c)) {
		text(c, depth, 0, own.name().ptr());
		summary(c, depth, ::source_literals::str_espionage_missed_exposing_spy.ptr());
	}
	if (e.owner() == screen_player(c)) tell(c, depth, popup, civ3::temp_str(c).ptr());
}

} // namespace civ3::espionage

CIV3_ADAPTER(player_establish_embassy, civ3::players::establish_embassy);
CIV3_ADAPTER(player_spy_caught, civ3::players::spy_caught);
CIV3_ADAPTER(espionage_establish_embassy, civ3::espionage::establish_embassy);
CIV3_ADAPTER(espionage_investigate_city, civ3::espionage::investigate_city);
CIV3_ADAPTER(espionage_steal_tech, civ3::espionage::steal_tech);
CIV3_ADAPTER(espionage_steal_world_map, civ3::espionage::steal_world_map);
CIV3_ADAPTER(espionage_plant_spy, civ3::espionage::plant_spy);
CIV3_ADAPTER(espionage_steal_plans, civ3::espionage::steal_plans);
CIV3_ADAPTER(espionage_spread_propaganda, civ3::espionage::spread_propaganda);
CIV3_ADAPTER(espionage_sabotage_production, civ3::espionage::sabotage_production);
CIV3_ADAPTER(espionage_expose_spy, civ3::espionage::expose_spy);

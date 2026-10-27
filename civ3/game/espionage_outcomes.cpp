// The missions' outcomes (civ3/include/civ3/game/espionage.h,
// docs/re/espionage.md, "The outcomes"): each draws against the mission's
// chance, then for most a second draw for the result or for the spy being
// exposed, and tells the two players; an embassy opened, and the incident
// of a spy caught. The code is the same in both releases but for the
// compilers' arrangement of registers and frames and GOG's string copies.
//
// The original reads another player's fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. The locals whose addresses the
// original passes on (neighbor_offset's offsets, the pronoun's buffer, the
// embassy's popup) stay where its frame has them, and the calls go below
// them, at the depths of the original's.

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
#include "civ3/override.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_RECOMPILED(get_popup_form);
CIV3_RECOMPILED(popup_show);
CIV3_RECOMPILED(popup_construct);
CIV3_RECOMPILED(popup_part_construct);
CIV3_RECOMPILED(popup_part_destruct);
CIV3_RECOMPILED(popup_destruct);
CIV3_RECOMPILED(popup_picture_set);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(message_log_add_summary);
CIV3_RECOMPILED(player_civ_adjective);
CIV3_RECOMPILED(player_civ_noun);
CIV3_RECOMPILED(player_leader_name);
CIV3_RECOMPILED(player_leader_title);
CIV3_RECOMPILED(player_leader_pronoun);
CIV3_RECOMPILED(player_leader_gender);
CIV3_RECOMPILED(government_leader_title);
CIV3_RECOMPILED(city_zoom_to);
CIV3_RECOMPILED(city_order_cost);
CIV3_RECOMPILED(city_count_improvements_with_flag);
CIV3_RECOMPILED(player_best_tech_from);
CIV3_RECOMPILED(player_unlock_technology);
CIV3_RECOMPILED(mp_unlock_technology);
CIV3_RECOMPILED(mp_send_diplomacy);
CIV3_RECOMPILED(advisors_open);

namespace {

using civ3::City;
using civ3::Espionage;
using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::gaddr;
using rc::Cpu;
namespace globals = civ3::globals;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
// The popup form's method that sets its text.
constexpr uint32_t popup_text_slot = 0x170;
// The embassy's popup on the stack below the entry esp, its part, the
// part's vtable and flag, and its picture, the picture's use (0x1590, set
// where the popup shows none) and its image.
constexpr uint32_t popup_at = 0x26c0;
constexpr uint32_t popup_part = 0x2138, popup_part_vtable = 0x274, popup_part_flag = 0x2134;
constexpr uint32_t popup_picture_flag = 0x1590, popup_picture = 0x13d8, popup_image = 0x1508;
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

int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, globals::screen_player); }
Player player_at(const Cpu& c, int32_t q) { return {c.mem, globals::players + u32(q) * player_size}; }
template <class T> Field<T> of(const Cpu& c, uint32_t global, int32_t q, uint32_t offset = 0) {
	return {c.mem, global + u32(q) * player_size + offset};
}
bool human(const Cpu& c, int32_t q) {
	return (civ3::the_game(c).human_players() & bit(of<int32_t>(c, globals::players_id, q))) != 0;
}
City city_at(const Cpu& c, int32_t id) { return {c.mem, civ3::the_city_list(c).object(id)}; }
// The name of player q's capital, as the original reads it of no city too.
uint32_t capital_name(const Cpu& c, int32_t q) {
	return city_at(c, of<int32_t>(c, globals::players_capital, q)).name().addr;
}
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
int32_t draw(Cpu& c, uint32_t depth, uint32_t limit) {
	return civ3::direct_at<civ3::random::draw>(c, depth, civ3::the_game(c).random(), limit) & 0xFFFF;
}

// The game's temporary string, set, and appended to, as the original
// inlines strcpy's and strcat's.
void append(Cpu& c, uint32_t s) {
	uint32_t end = globals::temp_str;
	while (rc::rd8(c.mem, end)) ++end;
	uint8_t b;
	do {
		b = rc::rd8(c.mem, s++);
		rc::wr8(c.mem, end++, b);
	} while (b);
}
void set_key(Cpu& c, uint32_t s) {
	rc::wr8(c.mem, globals::temp_str, 0);
	append(c, s);
}

void text(Cpu& c, uint32_t depth, uint32_t index, uint32_t s) {
	civ3::call_at(c, depth, civ3_text_param_string, {index, s, none, none});
}
// What a message says of player q: its leader's title by its government
// and gender, the leader's name, title and pronoun, its noun and adjective.
// The original pushes two -1 before each that text_param_string then takes
// as its last two.
uint32_t government_title(Cpu& c, uint32_t depth, int32_t q) {
	const int32_t government = of<int32_t>(c, globals::players_government, q);
	const uint32_t gender = civ3::method_at(c, depth, civ3_player_leader_gender, player_at(c, q).addr, {none, none});
	return civ3::method_at(c, depth, civ3_government_leader_title, globals::leader_titles, {u32(government), gender});
}
uint32_t of_player(Cpu& c, uint32_t depth, rc::HostFn fn, int32_t q) {
	return civ3::method_at(c, depth, fn, player_at(c, q).addr, {none, none});
}
void tell(Cpu& c, uint32_t depth, uint32_t popup, uint32_t key) {
	civ3::virtual_at(c, depth, popup, popup_text_slot, {globals::script_path, key, none, 0, 0, 0});
	civ3::method_at(c, depth, civ3_popup_show, popup, {0, 0});
}
void summary(Cpu& c, uint32_t depth, uint32_t key) {
	civ3::method_at(c, depth, civ3_message_log_add_summary, globals::message_log, {key, 0});
}
// The spy's leader as the victim learns of it: the title, name and noun.
void spy_texts(Cpu& c, uint32_t depth, int32_t spy) {
	text(c, depth, 0, government_title(c, depth, spy));
	text(c, depth, 1, of_player(c, depth, civ3_player_leader_name, spy));
	text(c, depth, 2, of_player(c, depth, civ3_player_civ_noun, spy));
}

// The incident of e's spy caught by the city's owner.
void caught(Cpu& c, uint32_t depth, const Espionage& e, const City& city) {
	civ3::direct_at<civ3::players::spy_caught>(c, depth, player_at(c, city.owner()), e.owner(), e.kind() == kind_spy);
}

// The thefts of a tech and of the world map caught: the incident, then the
// spy's person told on the screen of the capital, the city, the victim's
// leader's title and name, or the victim's person told in the log.
void theft_caught(Cpu& c, uint32_t depth, const Espionage& e, const City& city, uint32_t popup, uint32_t told,
                  uint32_t logged) {
	caught(c, depth, e, city);
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, capital_name(c, city.owner()));
		text(c, depth, 1, city.name().addr);
		text(c, depth, 2, of_player(c, depth, civ3_player_leader_title, city.owner()));
		text(c, depth, 3, of_player(c, depth, civ3_player_leader_name, city.owner()));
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
		const auto [nx, ny] = wrap(plus(x, Field<int32_t>(c.mem, dx.addr)), plus(y, Field<int32_t>(c.mem, dy.addr)));
		const Map map = civ3::the_map(c);
		if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
		civ3::direct_at<civ3::players::reveal_tile>(c, depth, p, nx, ny);
	}
}

// The thefts' and the sabotage's key, the expose's suffix, and the
// exposure's draw: the second key a success may end with.
void key_exposed(Cpu& c, uint32_t depth, const Espionage& e, int32_t below, bool& exposed) {
	exposed = draw(c, depth, percent) < below;
	if (exposed && e.owner() == screen_player(c)) append(c, globals::str_espionage_exposed);
}

} // namespace

namespace civ3::players {

// Its embassy with q: the tiles around q's capital revealed to it. False
// without q's capital. The offsets of neighbor_offset are its argument's
// slot (q, read by then) and a local, and the original inlines the wrap.
bool establish_embassy(rc::Cpu& c, Player p, int32_t q) {
	constexpr uint32_t depth = 0x14;
	p.embassy()[u32(q)] = 1;
	const City capital = city_at(c, of<int32_t>(c, globals::players_capital, q));
	if (!capital) return false;
	const Map map = the_map(c);
	reveal_around(c, depth, p, capital.x(), capital.y(), gaddr<int32_t>{c.esp + 4}, gaddr<int32_t>{c.esp - 4},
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
	if (by_spy) of<uint8_t>(c, globals::players_spy, spy, u32(victim.id())) = 0;
	if (the_game(c).human_players() & bit(victim.id())) return;
	if (static_cast<uint8_t>(virtual_at(c, depth, victim.addr, Player::roll_to_declare_war, {u32(spy)})))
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
		const uint32_t popup = c.esp - popup_at;
		method_at(c, depth, civ3_popup_construct, popup);
		method_at(c, depth, civ3_popup_part_construct, popup + popup_part);
		Field<uint32_t>(c.mem, popup) = globals::popup_vtable;
		Field<uint32_t>(c.mem, popup + popup_part_vtable) = globals::popup_part_vtable;
		Field<uint8_t>(c.mem, popup + popup_part_flag) = 0;
		text(c, depth, 0, government_title(c, depth, e.owner()));
		text(c, depth, 1, of_player(c, depth, civ3_player_civ_adjective, city.owner()));
		const auto most = [&](uint32_t k) {
			return int32_t{Field<int32_t>(c.mem, globals::scenario_city_level_max_size + 4 * k)};
		};
		const int32_t size = city.population().size();
		const uint32_t level = size > most(1) ? 2 : size > most(0) ? 1 : 0;
		text(c, depth, 2, globals::scenario_city_level_names + level * 0x20);
		text(c, depth, 3, city.name().addr);
		virtual_at(c, depth, popup, popup_text_slot,
		           {globals::script_path, globals::str_espionage_embassy_success, none, 0, 0, 0});
		Field<uint32_t>(c.mem, popup + popup_picture) =
			Field<uint32_t>(c.mem, popup + popup_picture_flag) == 0 ? globals::embassy_picture : 0;
		method_at(c, depth, civ3_popup_picture_set, popup + popup_image, {globals::embassy_picture, 0, embassy_picture_kind});
		method_at(c, depth, civ3_popup_show, popup, {0, 0});
		method_at(c, depth, civ3_city_zoom_to, city.addr, {0});
		method_at(c, depth, civ3_popup_part_destruct, popup + popup_part);
		method_at(c, depth, civ3_popup_destruct, popup);
		return;
	}
	if (int32_t{city.owner()} != screen_player(c)) return;
	text(c, depth, 0, government_title(c, depth, city.owner()));
	text(c, depth, 1, of_player(c, depth, civ3_player_leader_name, e.owner()));
	text(c, depth, 2, of_player(c, depth, civ3_player_civ_noun, e.owner()));
	summary(c, depth, globals::str_espionage_foreign_embassy);
}

// The 21 tiles around the city revealed to the spy; its person sees the
// city. A failure is silent.
void investigate_city(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x18, loop_depth = 0x1c;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const City city = city_at(c, e.city());
	if (!city || draw(c, depth, percent) >= e.chance()) return;
	const Map map = the_map(c);
	reveal_around(c, loop_depth, player_at(c, e.owner()), city.x(), city.y(), gaddr<int32_t>{c.esp - 0xc},
	              gaddr<int32_t>{c.esp - 8}, [&](int32_t x, int32_t y) {
		              const int32_t nx = direct_at<map::wrap_x>(c, loop_depth, map, x);
		              return std::pair{nx, direct_at<map::wrap_y>(c, loop_depth, map, y)};
	              });
	if (e.owner() != screen_player(c)) return;
	text(c, depth, 0, capital_name(c, city.owner()));
	text(c, depth, 1, city.name().addr);
	tell(c, depth, popup, globals::str_espionage_investigation_success);
	method_at(c, depth, civ3_city_zoom_to, city.addr, {0});
}

// At a second draw under 80 a tech the city's owner knows and the spy does
// not (one whose era is not -1): an AI takes the one it values most
// (player_best_tech_from), a person on the screen picks it on the science
// advisor, which offers the techs of the victim's era as the spy's.
// Without one, the spy's person is told it was unable.
void steal_tech(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = off(0x1c, 0x20);
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const City city = city_at(c, e.city());
	if (!city) return;
	if (draw(c, depth, percent) >= e.chance()) {
		theft_caught(c, depth, e, city, popup, globals::str_espionage_steal_tech_caught,
		             globals::str_espionage_caught_stealing_tech);
		return;
	}
	const int32_t victim = city.owner();
	if (draw(c, depth, percent) >= theft_succeeds) {
		if (e.owner() != screen_player(c)) return;
		text(c, depth, 0, capital_name(c, victim));
		text(c, depth, 1, city.name().addr);
		tell(c, depth, popup, globals::str_espionage_steal_tech_failure);
		return;
	}
	bool found = false;
	const int32_t techs = Field<int32_t>(c.mem, globals::scenario_tech_count);
	for (int32_t t = 0; t < techs && !found; ++t) {
		if (!direct_at<players::has_tech>(c, depth, player_at(c, victim), t)) continue;
		if (direct_at<players::has_tech>(c, depth, player_at(c, e.owner()), t)) continue;
		if (Ptr<biq::Tech>(c.mem, globals::scenario_techs)[u32(t)].era() != -1) found = true;
	}
	if (!found) {
		if (e.owner() != screen_player(c)) return;
		text(c, depth, 0, capital_name(c, victim));
		text(c, depth, 1, of_player(c, depth, civ3_player_civ_noun, victim));
		text(c, depth, 2, government_title(c, depth, e.owner()));
		tell(c, depth, popup, globals::str_espionage_steal_tech_unable);
		return;
	}
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, capital_name(c, victim));
		text(c, depth, 1, of_player(c, depth, civ3_player_civ_noun, victim));
		tell(c, depth, popup, globals::str_espionage_steal_tech_success);
	}
	if (!human(c, e.owner())) {
		const int32_t tech = static_cast<int32_t>(
			method_at(c, depth, civ3_player_best_tech_from, player_at(c, e.owner()).addr, {u32(victim)}));
		if (tech == -1) return;
		if (multiplayer(c, depth))
			method_at(c, depth, civ3_mp_unlock_technology, globals::mp_object, {u32(e.owner()), u32(tech), 0, 1, 1});
		else
			method_at(c, depth, civ3_player_unlock_technology, player_at(c, e.owner()).addr, {u32(tech), 0, 1, 1});
		return;
	}
	if (e.owner() != screen_player(c)) return;
	Field<int32_t> era = of<int32_t>(c, globals::players_era, victim);
	const int32_t kept = era;
	era = of<int32_t>(c, globals::players_era, e.owner());
	Field<int32_t>(c.mem, globals::advisor_spy) = e.owner();
	Field<int32_t>(c.mem, globals::advisor_victim) = victim;
	Field<uint32_t>(c.mem, globals::advisor_city) = city.addr;
	method_at(c, depth, civ3_advisors_open, globals::advisors, {science_advisor});
	of<int32_t>(c, globals::players_era, city.owner()) = kept;
}

// At a second draw under 80 the city's owner's map revealed to the spy.
void steal_world_map(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x10;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const City city = city_at(c, e.city());
	if (!city) return;
	if (draw(c, depth, percent) >= e.chance()) {
		theft_caught(c, depth, e, city, popup, globals::str_espionage_steal_map_caught,
		             globals::str_espionage_caught_stealing_map);
		return;
	}
	if (draw(c, depth, percent) >= theft_succeeds) {
		if (e.owner() != screen_player(c)) return;
		text(c, depth, 0, capital_name(c, city.owner()));
		text(c, depth, 1, city.name().addr);
		tell(c, depth, popup, globals::str_espionage_steal_map_failure);
		return;
	}
	direct_at<players::reveal_map>(c, depth, player_at(c, city.owner()), e.owner(), false);
	if (e.owner() != screen_player(c)) return;
	text(c, depth, 0, capital_name(c, city.owner()));
	text(c, depth, 1, of_player(c, depth, civ3_player_civ_noun, city.owner()));
	tell(c, depth, popup, globals::str_espionage_steal_map_success);
}

// A spy planted (the owner's capital revealed to it), unless one was caught
// there before (unknown_d90, which the player's turn clears at one draw in
// 3): then, as on a failure, the incident and unknown_d90 set.
void plant_spy(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x10;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const City city = city_at(c, e.city());
	if (!city) return;
	Field<uint8_t> was_caught = of<uint8_t>(c, globals::players_unknown_d90, e.owner(), city.owner());
	if (!was_caught && draw(c, depth, percent) < e.chance()) {
		of<uint8_t>(c, globals::players_spy, e.owner(), city.owner()) = 1;
		if (const City capital = city_at(c, of<int32_t>(c, globals::players_capital, city.owner())))
			direct_at<players::reveal_tile>(c, depth, player_at(c, e.owner()), int32_t{capital.x()}, int32_t{capital.y()});
		if (e.owner() != screen_player(c)) return;
		text(c, depth, 0, city.name().addr);
		tell(c, depth, popup, globals::str_espionage_plant_spy_success);
		return;
	}
	caught(c, depth, e, city);
	was_caught = 1;
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, city.name().addr);
		text(c, depth, 1, of_player(c, depth, civ3_player_leader_title, city.owner()));
		text(c, depth, 2, of_player(c, depth, civ3_player_leader_name, city.owner()));
		tell(c, depth, popup, globals::str_espionage_plant_spy_failure);
	} else if (int32_t{city.owner()} == screen_player(c)) {
		spy_texts(c, depth, e.owner());
		summary(c, depth, globals::str_espionage_caught_spy);
	}
}

// A success shows the spy the city's owner's units (contact bit 0x40, which
// a network game sends where a person is either), and is exposed at a
// second draw under 10; a failure is always exposed. Exposed, the
// incident; the victim's person told in the log either way. The spy's
// person is told on the screen, the key built in temp_str.
void steal_plans(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x30, inner = 0x34;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const City city = city_at(c, e.city());
	if (!city) return;
	const bool screen = e.owner() == screen_player(c);
	if (screen) {
		text(c, depth, 0, city.name().addr);
		text(c, depth, 1, of_player(c, depth, civ3_player_leader_title, city.owner()));
		text(c, depth, 2, of_player(c, depth, civ3_player_leader_name, city.owner()));
	}
	const bool succeeded = draw(c, inner, percent) < e.chance();
	bool exposed = true;
	if (succeeded) {
		if (e.owner() == screen_player(c)) {
			rc::wr8(c.mem, globals::temp_str, 0);
			// The pronoun's buffer is the original's local, 0x18 below the entry esp.
			const uint32_t pronoun = c.esp - 0x18;
			text(c, inner, 3, method_at(c, inner, civ3_player_leader_pronoun, player_at(c, city.owner()).addr, {pronoun, 0x18}));
			append(c, globals::str_espionage_steal_plans_success);
		}
		key_exposed(c, inner, e, plans_exposed, exposed);
		const int32_t victim = city.owner();
		if (multiplayer(c, inner) && (human(c, e.owner()) || human(c, victim)))
			method_at(c, inner, civ3_mp_send_diplomacy, globals::mp_object, {u32(e.owner()), u32(victim), mp_contact_plans, 0});
		else
			player_at(c, e.owner()).contact()[u32(victim)] |= contact_plans;
	} else if (e.owner() == screen_player(c)) {
		set_key(c, globals::str_espionage_steal_plans_failure);
	}
	if (exposed) {
		if (int32_t{city.owner()} == screen_player(c)) {
			spy_texts(c, inner, e.owner());
			summary(c, inner, succeeded ? globals::str_espionage_caught_stealing_plans_success
			                            : globals::str_espionage_caught_stealing_plans);
		}
		caught(c, inner, e, city);
	} else if (int32_t{city.owner()} == screen_player(c)) {
		summary(c, inner, globals::str_espionage_missed_stealing_plans);
	}
	if (e.owner() == screen_player(c)) tell(c, depth, popup, globals::temp_str);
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
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const City city = city_at(c, e.city());
	if (!city) return;
	int32_t base = times(-per_unit, direct_at<map::count_units_at>(c, inner, int32_t{city.x()}, int32_t{city.y()},
	                                                                u32(unit_filter), -1, 0, -1));
	if (city.id() == of<int32_t>(c, globals::players_capital, city.owner())) base -= capital_penalty;
	if (method_at(c, inner, civ3_city_count_improvements_with_flag, city.addr, {u32(propaganda_flag)})) base -= improvement_penalty;
	if ((city.status() & 2) == 2) base -= status_effect;
	if ((city.status() & 1) == 1) base += status_effect;
	const auto governments = Ptr<biq::Government>(c.mem, globals::scenario_governments);
	const auto relations = governments[u32(of<int32_t>(c, globals::players_government, e.owner()))].relations();
	base = plus(base, Ptr<biq::GovernmentRelation>(c.mem, relations.addr)[u32(of<int32_t>(c, globals::players_government, city.owner()))]
	                      .bribery_modifier());
	int32_t won = 0;
	const IdList citizens = city.citizens();
	for (int32_t i = 0; i <= citizens.last(); ++i) {
		const uint32_t z = citizens.object(i);
		if (!z) continue;
		int32_t chance = plus(int32_t{e.chance()}, base);
		if (Citizen{c.mem, z}.race() == of<int32_t>(c, globals::players_race, e.owner())) chance = plus(chance, own_race);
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
		direct_at<players::capture_city>(c, depth, player_at(c, e.owner()), city, Unit{c.mem, 0}, true, true);
		if (int32_t{city.owner()} != e.owner()) unhappy();
	} else {
		unhappy();
	}
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, city.name().addr);
		text(c, depth, 1, capital_name(c, city.owner()));
		tell(c, depth, popup, captured ? globals::str_espionage_propaganda_success : globals::str_espionage_propaganda_failure);
	} else if (int32_t{city.owner()} == screen_player(c)) {
		text(c, depth, 0, city.name().addr);
		summary(c, depth, captured ? globals::str_espionage_missed_propaganda_lost_city : globals::str_espionage_missed_propaganda);
	}
}

// A success halves the city's shields, but no further than the cost of its
// order (city_order_cost, asked again where that is less), and is exposed
// at a second draw under 20; a failure is always exposed. The spy's person
// learns what the city built.
void sabotage_production(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = off(0x1c, 0x14), inner = off(0x20, 0x18);
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const City city = city_at(c, e.city());
	if (!city) return;
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, city.name().addr);
		text(c, depth, 4, capital_name(c, city.owner()));
	}
	const bool succeeded = draw(c, inner, percent) < e.chance();
	bool exposed = true;
	if (succeeded) {
		if (e.owner() == screen_player(c)) {
			set_key(c, globals::str_espionage_sabotage_success);
			const int32_t id = city.order().id();
			if (city.order().type() == int32_t{order_improvement})
				text(c, inner, 1, Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(id)].name().addr);
			else if (city.order().type() == int32_t{order_unit})
				text(c, inner, 1, Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(id)].name().addr);
		}
		key_exposed(c, inner, e, sabotage_exposed, exposed);
		const int32_t half = city.shields() / 2;
		const int32_t cost = static_cast<int32_t>(method_at(c, inner, civ3_city_order_cost, city.addr));
		city.shields() = half < cost ? half : static_cast<int32_t>(method_at(c, inner, civ3_city_order_cost, city.addr));
	} else if (e.owner() == screen_player(c)) {
		set_key(c, globals::str_espionage_sabotage_failure);
	}
	if (exposed) {
		if (e.owner() == screen_player(c)) {
			text(c, inner, 2, of_player(c, inner, civ3_player_leader_title, city.owner()));
			text(c, inner, 3, of_player(c, inner, civ3_player_leader_name, city.owner()));
		} else if (int32_t{city.owner()} == screen_player(c)) {
			spy_texts(c, inner, e.owner());
			text(c, inner, 3, city.name().addr);
			summary(c, inner, succeeded ? globals::str_espionage_caught_sabotaging_success : globals::str_espionage_caught_sabotaging);
		}
		caught(c, inner, e, city);
	} else if (int32_t{city.owner()} == screen_player(c)) {
		text(c, inner, 0, city.name().addr);
		summary(c, inner, globals::str_espionage_missed_sabotaging);
	}
	if (e.owner() == screen_player(c)) tell(c, depth, popup, globals::temp_str);
}

// Where the city's owner has a spy in the spy's player, a success loses it
// and is exposed at a second draw under 10; a failure, or no spy, is always
// exposed. Nothing without the spy's own capital.
void expose_spy(rc::Cpu& c, Espionage e) {
	constexpr uint32_t depth = 0x20;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const City city = city_at(c, e.city());
	const City own = city_at(c, of<int32_t>(c, globals::players_capital, e.owner()));
	if (!city || !own) return;
	if (e.owner() == screen_player(c)) {
		text(c, depth, 0, own.name().addr);
		text(c, depth, 1, of_player(c, depth, civ3_player_leader_title, city.owner()));
		text(c, depth, 2, of_player(c, depth, civ3_player_leader_name, city.owner()));
	}
	const bool failed = draw(c, depth, percent) >= e.chance();
	Field<uint8_t> spy = of<uint8_t>(c, globals::players_spy, city.owner(), u32(e.owner()));
	const bool succeeded = spy && !failed;
	bool exposed = true;
	if (succeeded) {
		if (e.owner() == screen_player(c)) set_key(c, globals::str_espionage_expose_spy_success);
		key_exposed(c, depth, e, exposure_exposed, exposed);
		spy = 0;
	} else if (e.owner() == screen_player(c)) {
		set_key(c, globals::str_espionage_expose_spy_failure);
	}
	if (exposed) {
		if (int32_t{city.owner()} == screen_player(c)) {
			spy_texts(c, depth, e.owner());
			text(c, depth, 3, own.name().addr);
			summary(c, depth, succeeded ? globals::str_espionage_caught_exposing_spy_success
			                            : globals::str_espionage_caught_exposing_spy);
		}
		caught(c, depth, e, city);
	} else if (int32_t{city.owner()} == screen_player(c)) {
		text(c, depth, 0, own.name().addr);
		summary(c, depth, globals::str_espionage_missed_exposing_spy);
	}
	if (e.owner() == screen_player(c)) tell(c, depth, popup, globals::temp_str);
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

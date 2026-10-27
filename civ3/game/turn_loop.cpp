// The loop that orders a turn (docs/re/players.md, "The turn loop"): the
// turn between the players' (perform_interturn), with each AI's start of
// turn and units' turns, the production phases and the world's turn; a
// player's units' start of turn; the two most cultured cities marked; the
// history book's years; and a turn's date. The code is the same in both
// releases but for the compilers' arrangement of blocks and registers, and
// perform_interturn's frame, which GOG's keeps without ebp, ending in a
// tail jump.
//
// The original reads other players' fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_RECOMPILED(date_construct);
CIV3_RECOMPILED(message_log_refresh);
CIV3_RECOMPILED(player_reset_unit_animations);
CIV3_RECOMPILED(player_fortify_unit_animations);
CIV3_RECOMPILED(player_begin_turn);
CIV3_RECOMPILED(player_begin_turn_3c);
CIV3_RECOMPILED(main_screen_is_human);
CIV3_RECOMPILED(main_screen_refresh_units);
CIV3_RECOMPILED(player_run_unit_orders);
CIV3_RECOMPILED(pump_messages);
CIV3_RECOMPILED(game_ai_diplomacy);
CIV3_RECOMPILED(history_book_show);
CIV3_RECOMPILED(trade_net_recompute_city_connections);
CIV3_RECOMPILED(player_has_wonder);
CIV3_RECOMPILED(game_update_score_averages);
CIV3_RECOMPILED(history_record_turn);
CIV3_RECOMPILED(unit_art_refresh);
CIV3_RECOMPILED(interface_update);
CIV3_RECOMPILED(get_popup_form);
CIV3_RECOMPILED(popup_show);
CIV3_RECOMPILED(popup_form_set_text);
CIV3_RECOMPILED(popup_add_text);
CIV3_RECOMPILED(text_field_init);
CIV3_RECOMPILED(text_buffer_check_ptr);
CIV3_RECOMPILED(text_param_string);
CIV3_RECOMPILED(text_param_int);
CIV3_RECOMPILED(window_set_state);
CIV3_RECOMPILED(window_open);
CIV3_RECOMPILED(message_log_reset);
CIV3_RECOMPILED(tile_effects_clear);
CIV3_RECOMPILED(player_civ_formal_name);
CIV3_RECOMPILED(main_screen_center_on);
CIV3_RECOMPILED(map_view_update);
CIV3_RECOMPILED(player_ai_greet);
CIV3_RECOMPILED(player_ai_propose);
CIV3_RECOMPILED(diplomacy_form_do_diplomacy);
CIV3_RECOMPILED(game_check_victory);
CIV3_RECOMPILED(game_united_nations_vote);
CIV3_RECOMPILED(main_screen_end_human_turn);
CIV3_RECOMPILED(popup_construct);
CIV3_RECOMPILED(popup_part_construct);
CIV3_RECOMPILED(popup_part_destruct);
CIV3_RECOMPILED(popup_base_destruct);
CIV3_RECOMPILED(table_destruct);
CIV3_RECOMPILED(popup_1468_destruct);
CIV3_RECOMPILED(arena_list_destruct);
CIV3_RECOMPILED(popup_list_destruct);
CIV3_RECOMPILED(popup_13a8_destruct);
CIV3_RECOMPILED(button_destruct);
CIV3_RECOMPILED(popup_5a4_destruct);
CIV3_RECOMPILED(main_screen_new_game);
CIV3_RECOMPILED(flush_paint_messages);
CIV3_RECOMPILED(game_prepare_start);
CIV3_RECOMPILED(game_prepare_screens);
CIV3_RECOMPILED(game_start);
CIV3_RECOMPILED(main_screen_start_turns);
CIV3_RECOMPILED(sound_start);
CIV3_RECOMPILED(history_book_start);
CIV3_RECOMPILED(message_log_start);
CIV3_RECOMPILED(map_start_turns);
CIV3_RECOMPILED(map_reveal);
CIV3_RECOMPILED(main_screen_debug_start);
CIV3_RECOMPILED(message_log_progress);
CIV3_RECOMPILED(cursor_busy);
CIV3_RECOMPILED(cursor_refresh);
CIV3_RECOMPILED(input_pause);
CIV3_RECOMPILED(input_resume);
CIV3_RECOMPILED(game_start_single);
CIV3_RECOMPILED(timer_set);
CIV3_RECOMPILED(advisor_close);
CIV3_RECOMPILED(mp_run_game);
CIV3_RECOMPILED(mp_host_end);
CIV3_RECOMPILED(pump_messages_idle);
CIV3_RECOMPILED(window_close);
CIV3_RECOMPILED(sound_stop);
CIV3_RECOMPILED(game_end_screens);
CIV3_RECOMPILED(game_cleanup);

namespace {

using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Player;
using civ3::Unit;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t none = 0xFFFFFFFFu;
// The wait cursor (IDC_WAIT).
constexpr uint32_t idc_wait = 0x7f02;
// A city's status bit of the two most cultured [guess: their culture's
// display], and the culture a turn above which a city counts.
constexpr uint32_t culture_leader = 8;
constexpr int32_t least_culture_income = 2;
// The eras from which the history book comes every 500 years, not 1000.
constexpr int32_t later_era = 2, early_years = 1000, later_years = 500;
// A unit's field that keeps it from its start of turn in a network game
// [guess: the network holds it].
constexpr uint32_t unit_held = 0x22c;
// The history book's year of its last showing.
constexpr uint32_t book_year = 0x2758;
// The people's turns: the popup's flags of the passwords, its text slot,
// the text field's offset in it and its length, the game's player of a
// hotseat game and its master password (Game+0x158, 0x15d), the main
// screen's and the log's windows' state of a turn [guess], the jgl slot
// the original asks before each (IsRGB565), and the trade's lists between
// two players (Player::lists_1cd0's head).
constexpr uint32_t popup_flags_password = 0x44, popup_text_slot = 0x170, popup_field = 0x15e4, password_size = 0xe4;
constexpr uint32_t game_hotseat_player = 0x158, game_master_password = 0x15d;
constexpr uint32_t window_hidden = 0x80000000u, jgl_is_rgb565 = 0xb4, message_log_open_slot = 0x124;
constexpr uint32_t list_head = 8;
// The game loop's mode of a loaded game with none to load [guess].
constexpr int32_t loaded_none = 0x521;
// The main screen's timer's callback [guess: its idle tick], a recompiled
// function the original passes by its address.
constexpr uint32_t main_screen_timer_tick = civ3::off(0x004f7720, 0x004ee790);
// The popup on the stack's parts (unit_move.cpp's).
constexpr uint32_t popup_part = 0x2138, popup_part_vtable = 0x274, popup_part_flag = 0x2134;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
bool quitting(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::quit_game) != 0; }
int32_t year_of(int32_t y) { return y != 0 ? y : 1; }
// The C runtime's strcmp's equality and strcpy, which the original inlines.
bool same(const Cpu& c, uint32_t a, uint32_t b) {
	for (;; ++a, ++b) {
		const uint8_t x = rc::rd8(c.mem, a), y = rc::rd8(c.mem, b);
		if (x != y) return false;
		if (!x) return true;
	}
}
void copy_string(Cpu& c, uint32_t to, uint32_t from) {
	uint8_t b;
	do {
		b = rc::rd8(c.mem, from++);
		rc::wr8(c.mem, to++, b);
	} while (b);
}
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }

// The power ranking's points: of a city's strategic and luxury resources,
// of a unit of ability 0x10 [guess: a leader], and of an improvement
// player_has_wonder gives it but a great wonder [sic]; the game's players
// by rank (Game+0xbc).
constexpr int32_t strategic_points = 20, luxury_points = 10, leader_points = 100, building_points = 200;
constexpr int32_t leader_ability = 0x10;
constexpr uint32_t game_by_rank = 0xbc;

} // namespace

namespace civ3::players {

// In a network game, a unit the network holds [guess] has none.
void begin_unit_turns(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0xc;
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u{c.mem, units.object(i)};
		if (!u || u.owner() != p.id()) continue;
		if (multiplayer(c, depth) && Field<int32_t>(c.mem, u.addr + unit_held) != 0) continue;
		direct_at<units::start_turn>(c, depth, u);
	}
}

} // namespace civ3::players

namespace civ3::world {

// The cities' status bit 8 cleared, then set in the city of most culture
// toward its owner (City::culture by its owner) among those of a culture a
// turn above 2, and in the next of another owner, as the original keeps
// the second: replaced only by a city of another owner than the first's.
void mark_culture_leaders(rc::Cpu& c) {
	const IdList cities = the_city_list(c);
	for (int32_t i = 0; i <= cities.last(); ++i)
		if (const City city = find_city(cities, i)) city.status() = city.status() & ~culture_leader;
	City first{c.mem, 0}, second{c.mem, 0};
	const auto culture = [&](const City& city) { return int32_t{city.culture()[u32(int32_t{city.owner()})]}; };
	for (int32_t i = 0; i <= cities.last(); ++i) {
		const City city = find_city(cities, i);
		if (!city || city.culture_income() <= least_culture_income) continue;
		if (!first) {
			first = city;
			continue;
		}
		const int32_t v = culture(city);
		if (v > culture(first)) {
			if (city.owner() != first.owner()) second = first;
			first = city;
		} else if (city.owner() != first.owner() && (!second || v > culture(second))) {
			second = city;
		}
	}
	if (first) first.status() = first.status() | culture_leader;
	if (second) second.status() = second.status() | culture_leader;
}

// The turn between the players', with the wait cursor: from player 31 down,
// each AI in the game (and in a network or play-by-email game each person)
// has its start of turn (with its units' animations reset first outside a
// hotseat game, and fortified [guess] after), and but a person outside a
// hotseat game its units' turns, the main screen's units refreshed around
// each run of their orders; then each player's production phase (a
// hotseat game's people's elsewhere) and the AIs' diplomacy; then the
// world's turn, the history book now and then, the trade network, the
// power ranking, the scores, the next turn, and the screen refreshed. The
// quit flag stops it between players.
void interturn(rc::Cpu& c) {
	constexpr uint32_t depth = off(0x10, 0xc);
	const Game game = the_game(c);
	method_at(c, depth, civ3_message_log_refresh, globals::message_log);
	const uint32_t cursor = import_at(c, depth, imports::GetCursor);
	import_at(c, depth, imports::SetCursor, {import_at(c, depth, imports::LoadCursorA, {0, idc_wait})});
	const auto done = [&] {
		import_at(c, depth, imports::SetCursor, {cursor});
		call_at(c, off(depth, 0), civ3_pump_messages);
	};
	const auto human = [&](int32_t id) { return (game.human_players() & bit(id)) != 0; };
	const auto offline_mp = [&] { return game.is_offline_mp() != 0; };
	if (!quitting(c)) {
		for (int32_t q = int32_t{Player::count} - 1; q >= 0; --q) {
			const Player p{c.mem, globals::players + u32(q) * player_size};
			if (!human(p.id()) || game.is_pbem() || multiplayer(c, depth)) {
				if (game.player_bits() & bit(p.id())) {
					if (offline_mp() || !human(p.id())) call_at(c, depth, civ3_player_reset_unit_animations, {u32(q)});
					method_at(c, depth, civ3_player_begin_turn, p.addr);
					method_at(c, depth, civ3_player_begin_turn_3c, p.addr);
					if (offline_mp() || !human(p.id())) {
						direct_at<players::begin_unit_turns>(c, depth, p);
						for (uint32_t pass = 0; pass < 2; ++pass) {
							if (static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_is_human, globals::main_screen, {u32(q)})))
								method_at(c, depth, civ3_main_screen_refresh_units, globals::main_screen, {u32(q)});
							method_at(c, depth, civ3_player_run_unit_orders, p.addr, {pass});
						}
						call_at(c, depth, civ3_player_fortify_unit_animations, {u32(q)});
						call_at(c, depth, civ3_pump_messages);
					}
				}
			}
			if (quitting(c)) break;
		}
	}
	if (!quitting(c)) {
		// From the first player's id, as the original indexes them, which
		// the tester keeps apart from `players`.
		for (int32_t q = 0; q < int32_t{Player::count}; ++q) {
			const uint32_t id_at = globals::players_id + u32(q) * player_size;
			const int32_t id = Field<int32_t>(c.mem, id_at);
			if ((game.player_bits() & bit(id)) && !(offline_mp() && human(id))) {
				direct_at<players::do_production_phase>(c, depth, Player{c.mem, id_at - uint32_t{offsetof(Player::Layout, id)}});
				call_at(c, depth, civ3_pump_messages);
			}
			if (quitting(c)) break;
		}
		if (!quitting(c)) method_at(c, depth, civ3_game_ai_diplomacy, globals::game);
	}
	call_at(c, depth, civ3_pump_messages);
	if (quitting(c)) return done();
	direct_at<plague>(c, depth);
	direct_at<climate>(c, depth);
	direct_at<resource_upkeep>(c, depth);
	direct_at<mark_culture_leaders>(c, depth);
	if (!multiplayer(c, depth)) {
		const auto era = [&] { return int32_t{Field<int32_t>(c.mem, globals::players_era + u32(screen_player(c)) * player_size)}; };
		const gaddr<void> book(globals::history_book);
		if (era() < later_era && direct_at<history::years_since>(c, depth, book) >= early_years)
			method_at(c, depth, civ3_history_book_show, book.addr);
		if (era() >= later_era && direct_at<history::years_since>(c, depth, book) >= later_years)
			method_at(c, depth, civ3_history_book_show, book.addr);
	}
	import_at(c, depth, imports::OutputDebugStringA, {globals::str_city_net_update});
	method_at(c, depth, civ3_trade_net_recompute_city_connections, globals::trade_net, {1});
	direct_at<power_ranking>(c, depth, game);
	method_at(c, depth, civ3_game_update_score_averages, globals::game);
	game.turn() = game.turn() + 1;
	method_at(c, depth, civ3_history_record_turn, globals::history);
	method_at(c, depth, civ3_message_log_refresh, globals::message_log);
	Field<uint8_t>(c.mem, globals::map_redraw) = 1;
	method_at(c, depth, civ3_unit_art_refresh, globals::map_directions);
	call_at(c, depth, civ3_interface_update);
	done();
}

// The power ranking [guess: its use]: the best attack, defence and bombard
// of the unit types that some player in the game has, by land, sea and
// air (at least 1); then each player in the game's points, from its
// treasury by its cities, its cities, its culture's 0x24 [guess: what it
// is], its techs × its cities, its cities' resources, each of its unit
// types' strengths against the best of their kind × its units of it, its
// leaders [guess] and its improvements; its rank (unknown_24, 31 for the
// most) and points (unknown_28) by them, the first among equals ahead, and
// the game's table of players by rank.
// The original reads the game's fields at their addresses, not through
// `this`.
void power_ranking(rc::Cpu& c, Game) {
	constexpr uint32_t depth = 0xc4;
	const Game game = the_game(c);
	const int32_t types = Field<int32_t>(c.mem, globals::scenario_unit_type_count);
	const Ptr<biq::UnitType> type_at{c.mem, globals::scenario_unit_types};
	int32_t best_attack[3] = {1, 1, 1}, best_defence[3] = {1, 1, 1}, best_bombard[3] = {1, 1, 1};
	const auto player = [&](int32_t q) { return Player{c.mem, globals::players + u32(q) * player_size}; };
	for (int32_t t = 0; t < types; ++t) {
		bool held = false;
		for (int32_t q = 1; q < int32_t{Player::count} && !held; ++q) {
			const Player p = player(q);
			held = (game.player_bits() & bit(p.id())) && Field<int16_t>(c.mem, p.unit_type_counts().get() + 2 * u32(t)) > 0;
		}
		if (!held) continue;
		const biq::UnitType type = type_at[u32(t)];
		const int32_t k = type.unit_class();
		if (k < 0 || k > 2) continue;
		if (type.attack() > best_attack[k]) best_attack[k] = type.attack();
		if (type.defence() > best_defence[k]) best_defence[k] = type.defence();
		if (type.bombard_strength() > best_bombard[k]) best_bombard[k] = type.bombard_strength();
	}
	int32_t points[Player::count] = {};
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		const Player p = player(q);
		p.unknown_24() = 0;
		p.unknown_28() = 0;
		if (!(game.player_bits() & bit(p.id()))) continue;
		const int32_t cities = p.city_count();
		int32_t v = plus(quotient(c, plus(p.gold_key(), p.gold_rest()), plus(cities, 1), "game_power_ranking"),
		                 plus(times(cities, 200), 1));
		const int32_t culture = p.culture().unknown_24();
		v = plus(v, plus(culture < 0 ? 0 : culture, times(times(p.unknown_1a0(), cities), 10)));
		const IdList list = the_city_list(c);
		for (int32_t i = 0; i <= list.last(); ++i) {
			const City city = find_city(list, i);
			if (!city || int32_t{city.owner()} != q) continue;
			for (int32_t g = 0; g < Field<int32_t>(c.mem, globals::scenario_good_count); ++g) {
				if (!direct_at<cities::has_resource>(c, depth, city, g)) continue;
				const int32_t kind = Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(g)].type();
				if (kind == biq::Resource::strategic) v = plus(v, strategic_points);
				else if (kind == biq::Resource::luxury) v = plus(v, luxury_points);
			}
		}
		for (int32_t t = 0; t < types; ++t) {
			const biq::UnitType type = type_at[u32(t)];
			const int32_t k = type.unit_class();
			if (k < 0 || k > 2) continue;
			const int32_t worth = plus(plus(quotient(c, times(type.bombard_strength(), 20), best_bombard[k], "game_power_ranking"),
			                                quotient(c, times(type.attack(), 40), best_attack[k], "game_power_ranking")),
			                           quotient(c, times(type.defence(), 40), best_defence[k], "game_power_ranking"));
			v = plus(v, times(worth, Field<int16_t>(c.mem, p.unit_type_counts().get() + 2 * u32(t))));
		}
		const IdList units = the_unit_list(c);
		for (int32_t i = 0; i <= units.last(); ++i) {
			const Unit u{c.mem, units.object(i)};
			if (u && u.owner() == q && direct_at<units::has_ability>(c, depth, u, leader_ability)) v = plus(v, leader_points);
		}
		const int32_t buildings = Field<int32_t>(c.mem, globals::scenario_building_count);
		for (int32_t b = 0; b < buildings; ++b) {
			if (Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)].characteristics() & biq::Building::wonder) continue;
			if (static_cast<uint8_t>(method_at(c, depth, civ3_player_has_wonder, p.addr, {u32(b)}))) v = plus(v, building_points);
		}
		points[q] = v;
	}
	for (int32_t rank = int32_t{Player::count} - 1; rank > 0; --rank) {
		int32_t most = 0, at = 0;
		for (int32_t q = 1; q < int32_t{Player::count}; ++q)
			if (points[q] > most) {
				most = points[q];
				at = q;
			}
		points[at] = -1;
		player(at).unknown_24() = rank;
		player(at).unknown_28() = most;
	}
	for (uint32_t k = 0; k < Player::count; ++k) Field<int32_t>(c.mem, game.addr + game_by_rank + 4 * k) = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		const Player p = player(q);
		if (game.player_bits() & bit(p.id()))
			Field<int32_t>(c.mem, game.addr + game_by_rank + 4 * u32(int32_t{p.unknown_24()})) = q;
	}
}


// The people's turns: in a hotseat game from its player on (Game+0x158),
// else the screen player's alone (the only person). Each person in the
// game becomes the screen player; in a hotseat game but the barbarians'
// [sic] its password asked (MP_ENTER_PASSWORD on its first turn, else
// MP_RETRIEVE_PASSWORD until it or the master password is given, the
// master's letting it set its own; cancelled, the game ends to the menu),
// MOVEMENT_PHASE, the map at its capital or first unit, the windows anew,
// the AIs' greetings and proposals [guess] and the trade between it and
// each other player [guess: deals] (DiploForm_do_diplomacy), then its
// production phase and the United Nations' vote; its start of turn
// (unless human_turn says it had it) and autosave; its turn on the main
// screen [guess]; and in a play-by-email game the next person's offer
// (MP_PBEM_QUESTION), whose acceptance runs the turn between the players'
// where it wraps round and saves the game. The original keeps the player
// in a local 4 below the entry esp; the hotseat player is cleared at the
// end.
void people_turns(rc::Cpu& c) {
	constexpr uint32_t depth = 0x14;
	const Game game = the_game(c);
	Field<int32_t> slot{c.mem, c.esp - 4};
	Field<int32_t> hotseat_player{c.mem, game.addr + game_hotseat_player};
	Field<int32_t> screen{c.mem, globals::screen_player};
	Field<uint8_t> human_turn{c.mem, globals::human_turn};
	const auto player = [&](int32_t k) { return Player{c.mem, globals::players + u32(k) * player_size}; };
	const auto id_of = [&](int32_t k) { return int32_t{Field<int32_t>(c.mem, globals::players_id + u32(k) * player_size)}; };
	const auto in_game = [&](int32_t id) { return (game.player_bits() & bit(id)) != 0; };
	const auto human = [&](int32_t id) { return (game.human_players() & bit(id)) != 0; };
	const auto quit = [&] {
		Field<int32_t>(c.mem, globals::quit_game) = 1;
		Field<uint8_t>(c.mem, globals::back_to_menu) = 1;
	};
	const auto hide_windows = [&] {
		virtual_at(c, depth, Field<uint32_t>(c.mem, globals::jgl), jgl_is_rgb565);
		method_at(c, depth, civ3_window_set_state, globals::main_screen, {window_hidden});
		virtual_at(c, depth, Field<uint32_t>(c.mem, globals::jgl), jgl_is_rgb565);
		method_at(c, depth, civ3_window_set_state, globals::turn_window, {window_hidden});
	};
	const auto label = [&](uint32_t k) {
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                 {Field<uint32_t>(c.mem, Field<uint32_t>(c.mem, globals::text_labels) + k)});
	};
	const auto name_param = [&](uint32_t i, int32_t k) {
		call_at(c, depth, civ3_text_param_string, {i, method_at(c, depth, civ3_player_civ_formal_name, player(k).addr), none, none});
	};
	const auto show = [&](uint32_t popup) { return static_cast<int32_t>(method_at(c, depth, civ3_popup_show, popup, {0, 0})); };
	// MP_ENTER_PASSWORD with its text field: the password given, or none.
	const auto enter_password = [&](uint32_t popup) {
		name_param(1, screen);
		method_at(c, depth, civ3_popup_form_set_text, popup,
		          {globals::script_path, globals::str_mp_enter_password, none, 0, popup_flags_password, 0});
		method_at(c, depth, civ3_popup_add_text, popup, {label(0x38), 0});
		method_at(c, depth, civ3_text_field_init, popup + popup_field, {label(0x34), globals::str_none, password_size});
		const int32_t r = show(popup);
		copy_string(c, player(screen).password().addr, r == 0 ? globals::entered_text : globals::str_none);
	};
	// The hotseat's password and the start of the person's turn; false where
	// it ended the game.
	const auto hotseat = [&]() -> bool {
		const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
		hide_windows();
		method_at(c, depth, civ3_message_log_reset, globals::message_log, {0});
		method_at(c, depth, civ3_tile_effects_clear, globals::tile_effects);
		const uint32_t own = player(screen).password().addr;
		if (game.turn() == 0 && same(c, own, globals::str_none)) {
			enter_password(popup);
		} else if (!same(c, own, globals::str_none)) {
			for (;;) {
				name_param(1, screen);
				method_at(c, depth, civ3_popup_form_set_text, popup,
				          {globals::script_path, globals::str_mp_retrieve_password, password_size, globals::str_none,
				           popup_flags_password, 0});
				if (show(popup) != 0) {
					quit();
					return false;
				}
				if (same(c, globals::entered_text, player(screen).password().addr)) break;
				if (same(c, globals::entered_text, game.addr + game_master_password)) {
					enter_password(popup);
					break;
				}
				virtual_at(c, depth, popup, popup_text_slot, {globals::script_path, globals::str_mp_invalid_password, none, 0, 0, 0});
				show(popup);
			}
		}
		if (quitting(c)) return false;
		const int32_t q = slot;
		hotseat_player = q;
		const uint32_t phase = call_at(c, depth, civ3_get_popup_form);
		call_at(c, depth, civ3_text_param_string, {0, player(q).custom_leader_name().addr, none, none});
		call_at(c, depth, civ3_text_param_int, {0, u32(q)});
		virtual_at(c, depth, phase, popup_text_slot, {globals::script_path, globals::str_movement_phase, none, 0, 0, 0});
		show(phase);
		// The map at its capital, else at its first unit.
		const IdList cities = the_city_list(c);
		const int32_t capital = Field<int32_t>(c.mem, globals::players_capital + u32(q) * player_size);
		const auto center = [&](int32_t x, int32_t y) {
			method_at(c, depth, civ3_main_screen_center_on, globals::main_screen, {u32(x), u32(y), 0, 0, 0});
		};
		if (const City city = find_city(cities, capital)) {
			center(city.x(), city.y());
		} else {
			const IdList units = the_unit_list(c);
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit u{c.mem, units.object(i)};
				if (u && u.owner() == screen) {
					center(u.x(), u.y());
					break;
				}
			}
		}
		method_at(c, depth, civ3_map_view_update, globals::map_view);
		method_at(c, depth, civ3_message_log_refresh, globals::main_screen);
		for (const uint32_t w : {globals::turn_panel_1, globals::turn_panel_2, globals::turn_panel_3}) virtual_at(c, depth, w, 4, {0});
		Field<uint8_t> log_shown{c.mem, globals::message_log_shown};
		if (!log_shown) {
			log_shown = 1;
			virtual_at(c, depth, globals::message_log, message_log_open_slot);
		} else {
			method_at(c, depth, civ3_window_open, globals::message_log, {0});
		}
		// The AIs' greetings and proposals [guess], and the trade.
		for (int32_t r = 0; r < int32_t{Player::count}; ++r) {
			const auto ai = [&](int32_t id) { return in_game(id) && id != 0 && !human(id); };
			if (r != screen) {
				if (ai(id_of(r)) && player(screen).unknown_1510()[u32(r)])
					method_at(c, depth, civ3_player_ai_greet, player(screen).addr, {u32(r)});
				if (r != screen && ai(id_of(r)) && player(screen).unknown_130d()[u32(r)])
					method_at(c, depth, civ3_player_ai_propose, player(screen).addr, {u32(r)});
			}
			const int32_t id = id_of(r);
			if (id == 0 || !in_game(id) || r == screen) continue;
			const uint32_t theirs = player(r).lists_1cd0()[u32(int32_t{screen})].addr;
			const uint32_t ours = player(screen).lists_1cd0()[u32(r)].addr;
			if (Field<uint32_t>(c.mem, theirs + list_head) || Field<uint32_t>(c.mem, ours + list_head))
				method_at(c, depth, civ3_diplomacy_form_do_diplomacy, globals::diplomacy_form,
				          {none, 0, u32(r), 1, 0, 0, theirs, ours});
		}
		return true;
	};
	int32_t q;
	if (game.is_offline_mp()) {
		q = hotseat_player;
	} else {
		game.human_players() = bit(screen);
		q = 0;
	}
	slot = q;
	for (; slot < int32_t{Player::count}; slot = slot + 1) {
		if (quitting(c)) break;
		q = slot;
		const int32_t id = id_of(q);
		if (!in_game(id) || !human(id)) continue;
		screen = q;
		if (game.is_offline_mp() && id != 0 && !hotseat()) break;
		if (game.is_offline_mp()) {
			if (human(id_of(screen)) && (!human_turn || game.is_pbem())) {
				direct_at<players::do_production_phase>(c, depth, player(screen));
				call_at(c, depth, civ3_pump_messages);
			}
			if (game.is_offline_mp() && human(id_of(screen)) && in_game(id_of(screen))) {
				call_at(c, depth, civ3_game_check_victory, {0});
				call_at(c, depth, civ3_game_united_nations_vote, {u32(int32_t{screen})});
			}
		}
		if (!human_turn) {
			method_at(c, depth, civ3_player_begin_turn, player(screen).addr);
			method_at(c, depth, civ3_player_begin_turn_3c, player(screen).addr);
			direct_at<players::begin_unit_turns>(c, depth, player(screen));
			direct_at<save::autosave>(c, depth);
		}
		human_turn = 0;
		method_at(c, depth, civ3_main_screen_end_human_turn, globals::main_screen);
		if (!game.is_pbem() || id_of(screen) == 0) continue;
		// The next person's offer, round from the first where none follows.
		const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
		const uint32_t bits = game.player_bits();
		int32_t next = slot + 1;
		bool wrapped = false;
		for (int32_t n = 0; n < int32_t{Player::count}; ++n) {
			const int32_t nid = id_of(next);
			if ((bits & bit(nid)) && human(nid)) break;
			if (++next == int32_t{Player::count}) {
				next = 0;
				wrapped = true;
			}
		}
		hotseat_player = next;
		name_param(0, next);
		virtual_at(c, depth, popup, popup_text_slot, {globals::script_path, globals::str_mp_pbem_question, none, 0, 0, 0});
		const int32_t r = show(popup);
		if (r == 0) {
			if (wrapped) direct_at<interturn>(c, depth);
			direct_at<save::save_game_dialog>(c, depth);
			quit();
		} else if (r == 1) {
			Field<uint8_t>(c.mem, globals::map_redraw) = 1;
		}
	}
	hotseat_player = 0;
}


// The popup on the stack's destructor as the game loop inlines it (as the
// revolution's confirmation, player_government.cpp, but for the arena list
// at 0x1440, which restores the object arena it kept).
void destruct_popup(Cpu& c, uint32_t depth, uint32_t popup) {
	namespace g = globals;
	method_at(c, depth, civ3_popup_part_destruct, popup + popup_part);
	Field<uint32_t>(c.mem, popup) = g::popup_base_vtable;
	Field<uint32_t>(c.mem, popup + popup_part_vtable) = g::popup_part_base_vtable;
	method_at(c, depth, civ3_popup_base_destruct, popup);
	method_at(c, depth, civ3_table_destruct, popup + 0x1f1c);
	method_at(c, depth, civ3_popup_1468_destruct, popup + 0x1468);
	method_at(c, depth, civ3_arena_list_destruct, popup + 0x1440);
	Field<uint32_t>(c.mem, popup + 0x1440) = g::arena_object_vtable;
	Field<uint32_t>(c.mem, g::object_arena) = Field<uint32_t>(c.mem, popup + 0x1444);
	method_at(c, depth, civ3_popup_list_destruct, popup + 0x13e8);
	Field<uint32_t>(c.mem, popup + 0x13a8) = g::popup_13a8_vtable;
	method_at(c, depth, civ3_popup_13a8_destruct, popup + 0x13a8);
	method_at(c, depth, civ3_button_destruct, popup + 0xcb0);
	method_at(c, depth, civ3_button_destruct, popup + 0x5dc);
	method_at(c, depth, civ3_popup_5a4_destruct, popup + 0x5a4);
	method_at(c, depth, civ3_popup_part_destruct, popup);
}

// The game: a new game's (mode 0) main screen set up, a loaded one's start
// (0x521 for none); then the game started (game_start, with whether it was
// loaded), and while it ends back to the menu, again. Each start: the
// screens, the history, the map at the screen player's selected unit or
// start, and but after a person's interrupted turn (human_turn) the map's
// turn and reveal, the debug screen, the cursor, the units on water that
// the original moves into a transport, and in a hotseat game the master
// password (on a popup on the stack, 0x26c0 below the entry esp), else the
// single game's start [guess]; the timer, and the turns: the people's
// (while human_turn), the turn between the players', and the victory's
// check, until the quit flag or a game's end. In a network game the
// network runs it [guess].
void game_loop(rc::Cpu& c, int32_t mode) {
	constexpr uint32_t depth = off(0x26dc, 0x26d4);
	const uint32_t popup = c.esp - 0x26c0;
	const Game game = the_game(c);
	Field<uint8_t> human_turn{c.mem, globals::human_turn};
	Field<int32_t> quit{c.mem, globals::quit_game};
	Field<uint8_t> back{c.mem, globals::back_to_menu};
	Field<uint8_t> loaded{c.mem, c.esp - 0x26c4};
	if (mode == 0) method_at(c, depth, civ3_main_screen_new_game, globals::main_screen);
	else if (mode == loaded_none) mode = 0;
	const auto prepare = [&] {
		quit = 0;
		back = 0;
		call_at(c, depth, civ3_flush_paint_messages);
		call_at(c, depth, civ3_game_prepare_start);
		call_at(c, depth, civ3_game_prepare_screens);
	};
	const auto cursor = [&] {
		Field<uint8_t> busy{c.mem, globals::cursor_busy_flag};
		if (busy || method_at(c, depth, civ3_cursor_busy, globals::cursor_object) != 0) {
			import_at(c, depth, imports::SetCursor, {Field<uint32_t>(c.mem, globals::cursor_handle)});
			busy = 0;
		}
		method_at(c, depth, civ3_cursor_refresh, globals::cursor_object);
	};
	const auto start = [&] {
		Field<int32_t>(c.mem, globals::no_game_running) = 1;
		return call_at(c, depth, civ3_game_start, {u32(int32_t{loaded})}) != 0;
	};
	prepare();
	loaded = mode != 0;
	bool done = false;
	{
		Field<int32_t>(c.mem, globals::no_game_running) = 1;
		done = call_at(c, depth, civ3_game_start, {u32(int32_t{loaded})}) != 0;
	}
	while (!done) {
		Field<int32_t>(c.mem, globals::no_game_running) = 0;
		if (!multiplayer(c, depth)) {
			method_at(c, depth, civ3_main_screen_start_turns, globals::main_screen);
			method_at(c, depth, civ3_sound_start, globals::sound_player, {0x12c, 0x91, 1});
		}
		if (!human_turn) method_at(c, depth, civ3_history_record_turn, globals::history);
		method_at(c, depth, civ3_history_book_start, globals::history_book);
		if (!multiplayer(c, depth)) {
			const Map map = the_map(c);
			const int32_t t = Field<int32_t>(c.mem, globals::map_start_tiles + 4 * u32(screen_player(c))) & 0xFFFF;
			const int32_t half = map.width() >> 1;
			const int32_t y = quotient(c, t, half, "game_loop");
			const int32_t x = (y & 1) + (t % half) * 2;
			method_at(c, depth, civ3_window_open, globals::turn_window, {0});
			virtual_at(c, depth, Field<uint32_t>(c.mem, globals::jgl), jgl_is_rgb565);
			method_at(c, depth, civ3_window_set_state, globals::main_screen, {window_hidden});
			method_at(c, depth, civ3_message_log_start, globals::message_log);
			const Unit selected{c.mem, Field<uint32_t>(c.mem, globals::main_screen_unit)};
			if (selected)
				method_at(c, depth, civ3_main_screen_center_on, globals::main_screen, {u32(selected.x()), u32(selected.y()), 0, 0, 0});
			else
				method_at(c, depth, civ3_main_screen_center_on, globals::main_screen, {u32(x) & 0xFFFF, u32(y) & 0xFFFF, 0, 0, 0});
		}
		if (!human_turn) {
			if (Field<int32_t>(c.mem, globals::scenario_unknown_84c) && !multiplayer(c, depth))
				method_at(c, depth, civ3_map_start_turns, globals::map);
			method_at(c, depth, civ3_map_reveal, globals::map, {Field<uint8_t>(c.mem, globals::game_setup_map_visible) ? 1u : 0u});
			if (Field<int32_t>(c.mem, globals::game_setup_debug_mode) && !multiplayer(c, depth))
				method_at(c, depth, civ3_main_screen_debug_start, globals::main_screen);
			method_at(c, depth, civ3_message_log_progress, globals::message_log, {1, 0});
			cursor();
			// The land units at sea into a transport, where one takes them.
			const IdList units = the_unit_list(c);
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit u{c.mem, units.object(i)};
				if (!u) continue;
				if (Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())].unit_class() == biq::UnitType::sea) continue;
				const Tile t{c.mem, direct_at<map::tile_at>(c, depth, u.x(), u.y()).addr};
				if (!static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::is_water))) continue;
				const Unit transport = direct_at<units::select_transport>(c, depth, u, u.x(), u.y(), false);
				if (transport) direct_at<units::load>(c, depth, u, transport);
			}
			if (!multiplayer(c, depth)) {
				if (game.is_offline_mp()) {
					method_at(c, depth, civ3_popup_construct, popup);
					method_at(c, depth, civ3_popup_part_construct, popup + popup_part);
					Field<uint32_t>(c.mem, popup) = globals::popup_vtable;
					Field<uint32_t>(c.mem, popup + popup_part_vtable) = globals::popup_part_vtable;
					Field<uint8_t>(c.mem, popup + popup_part_flag) = 0;
					call_at(c, depth, civ3_input_pause);
					virtual_at(c, depth, Field<uint32_t>(c.mem, globals::jgl), jgl_is_rgb565);
					method_at(c, depth, civ3_window_set_state, globals::main_screen, {window_hidden});
					virtual_at(c, depth, Field<uint32_t>(c.mem, globals::jgl), jgl_is_rgb565);
					method_at(c, depth, civ3_window_set_state, globals::turn_window, {window_hidden});
					method_at(c, depth, civ3_message_log_reset, globals::message_log, {0});
					virtual_at(c, depth, popup, popup_text_slot,
					           {globals::script_path, globals::str_mp_enter_admin_password, none, 0, popup_flags_password, 0});
					const auto label = [&](uint32_t k) {
						return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
						                 {Field<uint32_t>(c.mem, Field<uint32_t>(c.mem, globals::text_labels) + k)});
					};
					method_at(c, depth, civ3_popup_add_text, popup, {label(0x38), 0});
					method_at(c, depth, civ3_text_field_init, popup + popup_field, {label(0x34), globals::str_none, password_size});
					const bool cancelled = method_at(c, depth, civ3_popup_show, popup, {0, 0}) != 0;
					copy_string(c, game.addr + game_master_password, cancelled ? globals::str_none : globals::entered_text);
					call_at(c, depth, civ3_input_resume);
					destruct_popup(c, depth, popup);
				} else {
					call_at(c, depth, civ3_game_start_single);
				}
			}
		}
		cursor();
		method_at(c, depth, civ3_timer_set, globals::turn_timer, {main_screen_timer_tick, globals::main_screen, 30000, 5});
		call_at(c, depth, civ3_advisor_close);
		if (multiplayer(c, depth)) {
			method_at(c, depth, civ3_mp_run_game, globals::mp_object);
			if (multiplayer(c, depth)) method_at(c, depth, civ3_mp_host_end, globals::mp_host);
		} else {
			while (!quit) {
				direct_at<people_turns>(c, depth);
				if (quit) break;
				if (human_turn) continue;
				const int32_t ended = game.end_kind();
				direct_at<interturn>(c, depth);
				if (ended == -1 && game.end_kind() != -1) {
					quit = 1;
					back = 1;
				} else if (static_cast<uint8_t>(call_at(c, depth, civ3_game_check_victory, {0}))) {
					break;
				}
				call_at(c, depth, civ3_pump_messages_idle);
			}
			call_at(c, depth, civ3_interface_update);
		}
		method_at(c, depth, civ3_message_log_reset, globals::message_log, {1});
		const uint32_t focus = Field<uint32_t>(c.mem, globals::focus_window);
		const uint32_t state = focus ? virtual_at(c, depth, focus, 0xc0) : 0xffu;
		method_at(c, depth, civ3_window_set_state, globals::turn_window, {state});
		method_at(c, depth, civ3_window_close, globals::turn_window);
		call_at(c, depth, civ3_sound_stop);
		call_at(c, depth, civ3_game_end_screens);
		if (!back) break;
		prepare();
		done = start();
	}
	call_at(c, depth, civ3_game_cleanup);
	call_at(c, depth, civ3_input_pause);
}

} // namespace civ3::world

namespace civ3::history {

// The years from the book's last (its 0x2758) to now's date's (0 is 1), on
// a date that is a local below the entry esp.
int32_t years_since(rc::Cpu& c, gaddr<void> book) {
	constexpr uint32_t depth = 0x84;
	const Date now{c.mem, c.esp - 0x7c};
	const int32_t turn = the_game(c).turn();
	method_at(c, depth, civ3_dataio_construct, now.addr);
	now.io().vtable() = globals::date_vtable;
	method_at(c, depth, civ3_date_construct, now.addr);
	direct_at<date::set_turn>(c, depth, now, turn);
	const int32_t years = static_cast<int32_t>(u32(year_of(now.year())) - u32(Field<int32_t>(c.mem, book.addr + book_year)));
	method_at(c, depth, civ3_dataio_destruct, now.addr);
	return years;
}

} // namespace civ3::history

namespace civ3::date {

// The turns of each of the GAME's seven parts of the time scale count its
// time units a turn (unsigned, as the original compares them); those past
// the last count one each. In years the date's year is the start's plus
// them; in months and weeks, from the start's month or week, the year and
// the month or week of it. Another unit leaves the date. The original
// reads the parts' turns from game_setup's address, their units in the
// loop from auto_place_kings's and past it from their own, and the starts
// at theirs; the tester keeps those places apart, so the hand-written code
// reads each where the original does.
void set_turn(rc::Cpu& c, Date d, int32_t turn) {
	constexpr uint32_t parts = offsetof(biq::GameSetupLayout, turns_per_timescale_part);
	const auto at = [&](uint32_t base, uint32_t k) { return u32(Field<int32_t>(c.mem, base + parts + 4 * k)); };
	const auto field = [&](uint32_t g) { return int32_t{Field<int32_t>(c.mem, g)}; };
	uint32_t left = u32(turn), units = 0;
	bool ended = false;
	for (uint32_t k = 0; k < 7 && !ended; ++k) {
		const uint32_t n = at(globals::game_setup, k);
		if (left < n) {
			units += u32(Field<int32_t>(c.mem, globals::game_setup_time_units + 4 * k)) * left;
			ended = true;
		} else {
			left -= n;
			units += at(globals::game_setup_auto_place_kings, k) * n;
		}
	}
	if (!ended) units += left;
	const auto split = [&](int32_t start, int32_t per_year, Field<int32_t> part) {
		const int32_t i = static_cast<int32_t>(units + u32(start) - 1);
		d.year() = static_cast<int32_t>(u32(i / per_year) + u32(field(globals::game_setup_start_year)));
		part = i % per_year;
	};
	switch (int32_t{d.unit()}) {
	case Date::years: d.year() = static_cast<int32_t>(units + u32(field(globals::game_setup_start_year))); break;
	case Date::months: split(field(globals::game_setup_start_month), 12, d.month()); break;
	case Date::weeks: split(field(globals::game_setup_start_week), 52, d.week()); break;
	default: break;
	}
}

} // namespace civ3::date

CIV3_ADAPTER(player_begin_unit_turns, civ3::players::begin_unit_turns);
CIV3_ADAPTER(world_mark_culture_leaders, civ3::world::mark_culture_leaders);
CIV3_ADAPTER(perform_interturn, civ3::world::interturn);
CIV3_ADAPTER(game_people_turns, civ3::world::people_turns);
CIV3_ADAPTER(game_loop, civ3::world::game_loop);
CIV3_ADAPTER(game_power_ranking, civ3::world::power_ranking);
CIV3_ADAPTER(history_years_since, civ3::history::years_since);
CIV3_ADAPTER(date_set_turn, civ3::date::set_turn);

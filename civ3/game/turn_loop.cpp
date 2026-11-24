// The loop that orders a turn: the
// turn between the players' (perform_interturn), with each AI's start of
// turn and units' turns, the production phases and the world's turn; a
// player's units' start of turn; the two most cultured cities marked; the
// history book's years; and a turn's date. perform_interturn's frame is
// kept without ebp, and ends in a tail jump.
//
// The original reads other players' fields at addresses of their own (the
// players_ globals) where it indexes them by a player, and through the
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart.

#include "civ3/game/unit_state.h"
#include "civ3/game/native/game_start.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/screen_views.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/unit_art.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/native/text_field_group.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/unit_art.h"
#include "civ3/game/labels.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/native/turn_loop.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/native/id_list.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/popup.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "platform/process.h"
#include "civ3/net/layer.h"
#include "platform/input.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/map_scenario.h"
#include "civ3/game/new_game.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/score.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/unit.h"
#include "civ3/game/victory.h"
#include "civ3/net/mp_screens.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/history_book.h"

namespace {
namespace source_literals {

CIV3_STRING(str_movement_phase, "MOVEMENT_PHASE");
CIV3_STRING(str_mp_enter_admin_password, "MP_ENTER_ADMIN_PASSWORD");
CIV3_STRING(str_mp_pbem_question, "MP_PBEM_QUESTION");

} // namespace source_literals
} // namespace

namespace {

using civ3::Bytes;
using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::Player;
using civ3::Unit;
using rc::Cpu;

CIV3_GLOBAL(turn_history_book, history_book, civ3::HistoryBook);
CIV3_GLOBAL(turn_advisor_map, advisor_map_view, civ3::MapView);
CIV3_GLOBAL(turn_no_game_running, no_game_running, int32_t);
constexpr uint32_t none = 0xFFFFFFFFu;
// The wait cursor (IDC_WAIT).
constexpr uint32_t idc_wait = 0x7f02;
// A city's status bit of the two most cultured [guess: their culture's
// display], and the culture a turn above which a city counts.
constexpr uint32_t culture_leader = 8;
constexpr int32_t least_culture_income = 2;
// The eras from which the history book comes every 500 years, not 1000.
constexpr int32_t later_era = 2, early_years = 1000, later_years = 500;
// The people's turns: the popup's flags of the passwords, the text
// field's length, the game's player of a
// hotseat game and its master password (Game+0x158, 0x15d), the main
// screen's and the log's windows' state of a turn [guess], and the trade's
// lists between two players (Player::hotseat_offers's head). The original
// asks jgl's IsRGB565 (slot 0xb4) before each window's state and doesn't
// use the answer, which is 0 (jgl/include/jgl/surface.h, SurfaceFormat).
constexpr uint32_t popup_flags_password = 0x44, password_size = 0xe4;

constexpr uint32_t window_hidden = 0x80000000u;
// The game loop's mode of a loaded game with none to load [guess].
constexpr int32_t loaded_none = 0x521;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
bool quitting(const Cpu& c) { return civ3::quit_game(c) != 0; }
int32_t year_of(int32_t y) { return y != 0 ? y : 1; }
// The C runtime's strcmp's equality and strcpy, which the original inlines.
bool same(const Cpu& c, uint32_t a, uint32_t b) {
	for (;; ++a, ++b) {
		const uint8_t x = Bytes(c, a).at<uint8_t>(0), y = Bytes(c, b).at<uint8_t>(0);
		if (x != y) return false;
		if (!x) return true;
	}
}
void copy_string(Cpu& c, uint32_t to, uint32_t from) {
	uint8_t b;
	do {
		b = Bytes(c, from++).at<uint8_t>(0);
		Bytes(c, to++).at<uint8_t>(0) = b;
	} while (b);
}
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }

// The power ranking's points: of a city's strategic and luxury resources,
// of a nuclear weapon (ability 0x10), and of an improvement
// player_has_wonder gives it but a great wonder [sic]; the game's players
// by rank (Game+0xbc).
constexpr int32_t strategic_points = 20, luxury_points = 10, nuclear_points = 100, building_points = 200;

} // namespace

namespace civ3::players {

// In a network game, a unit the network holds [guess] has none.
void begin_unit_turns(rc::Cpu& c, Player p) {
	constexpr uint32_t depth = 0xc;
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u(c, units.object(i));
		if (!u || u.owner() != p.id()) continue;
		if (multiplayer(c, depth) && u.unknown_22c() != 0) continue;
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
	City first(c, 0), second(c, 0);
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
	constexpr uint32_t depth = 0xc;
	const Game game = the_game(c);
	civ3::direct_at<civ3::ui::window_refresh>(c, depth, civ3::Form(c, civ3::the_main_gui(c).addr));
	const uint32_t cursor = civ3::platform_at<platform::input::cursor>(c, depth);
	civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::platform_at<platform::input::load_cursor>(c, depth, 0, idc_wait));
	const auto done = [&] {
		civ3::platform_at<platform::input::set_cursor>(c, depth, cursor);
		// From the entry esp, as the original's tail jump to it.
		civ3::direct_at<civ3::engine::pump_messages>(c, 0);
	};
	const auto human = [&](int32_t id) { return (game.human_players() & bit(id)) != 0; };
	const auto offline_mp = [&] { return game.is_offline_mp() != 0; };
	if (!quitting(c)) {
		for (int32_t q = int32_t{Player::count} - 1; q >= 0; --q) {
			const Player p = civ3::player(c, u32(q));
			if (!human(p.id()) || game.is_pbem() || multiplayer(c, depth)) {
				if (game.player_bits() & bit(p.id())) {
					if (offline_mp() || !human(p.id())) civ3::direct_at<civ3::engine::player_reset_unit_animations>(c,
						depth, q);
					direct_at<players::begin_turn>(c, depth, p);
					direct_at<players::review_units>(c, depth, p);
					if (offline_mp() || !human(p.id())) {
						direct_at<players::begin_unit_turns>(c, depth, p);
						for (uint32_t pass = 0; pass < 2; ++pass) {
							if (civ3::direct_at<civ3::ui::main_screen_player_sits_out>(c,
								depth, civ3::the_main_screen(c), q))
								(civ3::direct_at<civ3::ui::main_screen_skip_units>(c, depth,
									civ3::the_main_screen(c), q), civ3::previous_result(c));
							direct_at<players::run_unit_orders>(c, depth, p, pass != 0);
						}
						civ3::direct_at<civ3::engine::player_fortify_unit_animations>(c, depth, q);
						civ3::direct_at<civ3::engine::pump_messages>(c, depth);
					}
				}
			}
			if (quitting(c)) break;
		}
	}
	if (!quitting(c)) {
		for (int32_t q = 0; q < int32_t{Player::count}; ++q) {
			const Player p = civ3::player(c, u32(q));
			const int32_t id = p.id();
			if ((game.player_bits() & bit(id)) && !(offline_mp() && human(id))) {
				direct_at<players::do_production_phase>(c, depth, p);
				civ3::direct_at<civ3::engine::pump_messages>(c, depth);
			}
			if (quitting(c)) break;
		}
		if (!quitting(c)) civ3::direct_at<civ3::game::ai_diplomacy>(c, depth, the_game(c));
	}
	civ3::direct_at<civ3::engine::pump_messages>(c, depth);
	if (quitting(c)) return done();
	direct_at<plague>(c, depth);
	direct_at<climate>(c, depth);
	direct_at<resource_upkeep>(c, depth);
	direct_at<mark_culture_leaders>(c, depth);
	if (!multiplayer(c, depth)) {
		const auto era = [&] { return civ3::player(c, u32(screen_player(c))).era().get(); };
		const HistoryBook book = turn_history_book(c);
		const gaddr<void> at(book.addr);
		if (era() < later_era && direct_at<history::years_since>(c, depth, at) >= early_years)
			direct_at<ui::history_book_show>(c, depth, book);
		if (era() >= later_era && direct_at<history::years_since>(c, depth, at) >= later_years)
			direct_at<ui::history_book_show>(c, depth, book);
	}
	civ3::platform_at<platform::process::debug_output>(c, depth, ::civ3::source_literals::str_city_net_update.ptr().addr);
	civ3::direct_at<civ3::trade_net::recompute_city_connections>(c, depth, civ3::the_trade_net(c), 1);
	direct_at<power_ranking>(c, depth, game);
	direct_at<score::update_averages>(c, depth, game);
	game.turn() = game.turn() + 1;
	direct_at<history::record_turn>(c, depth, the_history(c));
	civ3::direct_at<civ3::ui::window_refresh>(c, depth, civ3::Form(c, civ3::the_main_gui(c).addr));
	civ3::the_animator(c).map_redraw() = 1;
	civ3::direct_at<civ3::engine::unit_art_refresh>(c, depth, civ3::the_unit_art(c));
	civ3::direct_at<civ3::game::deferred_deletions_flush>(c, depth);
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
	const int32_t types = civ3::the_scenario(c).unit_type_count();
	const Ptr<biq::UnitType> type_at = the_scenario(c).unit_types();
	int32_t best_attack[3] = {1, 1, 1}, best_defence[3] = {1, 1, 1}, best_bombard[3] = {1, 1, 1};
	const auto player = [&](int32_t q) { return civ3::player(c, u32(q)); };
	for (int32_t t = 0; t < types; ++t) {
		bool held = false;
		for (int32_t q = 1; q < int32_t{Player::count} && !held; ++q) {
			const Player p = player(q);
			held = (game.player_bits() & bit(p.id())) && p.unit_type_counts()[u32(t)] > 0;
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
		const int32_t culture = p.culture().per_turn();
		v = plus(v, plus(culture < 0 ? 0 : culture, times(times(p.tech_count(), cities), 10)));
		const IdList list = the_city_list(c);
		for (int32_t i = 0; i <= list.last(); ++i) {
			const City city = find_city(list, i);
			if (!city || int32_t{city.owner()} != q) continue;
			for (int32_t g = 0; g < civ3::the_scenario(c).resource_count(); ++g) {
				if (!direct_at<cities::has_resource>(c, depth, city, g)) continue;
				const int32_t kind = civ3::the_scenario(c).resources()[u32(g)].type();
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
			v = plus(v, times(worth, p.unit_type_counts()[u32(t)]));
		}
		const IdList units = the_unit_list(c);
		for (int32_t i = 0; i <= units.last(); ++i) {
			const Unit u(c, units.object(i));
			if (u && u.owner() == q && direct_at<units::has_ability>(c, depth, u, biq::UnitType::nuclear)) v = plus(v, nuclear_points);
		}
		const int32_t buildings = civ3::the_scenario(c).building_count();
		for (int32_t b = 0; b < buildings; ++b) {
			if (civ3::the_scenario(c).buildings()[u32(b)].characteristics() & biq::Building::wonder) continue;
			if (civ3::direct_at<civ3::players::has_wonder>(c, depth, civ3::Player(c, p.addr),
				b)) v = plus(v, building_points);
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
	for (uint32_t k = 0; k < Player::count; ++k) game.players_by_rank()[k] = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		const Player p = player(q);
		if (game.player_bits() & bit(p.id()))
			game.players_by_rank()[u32(p.unknown_24())] = q;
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
// (unless loading says it had it) and autosave; its turn on the main
// screen [guess]; and in a play-by-email game the next person's offer
// (MP_PBEM_QUESTION), whose acceptance runs the turn between the players'
// where it wraps round and saves the game. The original keeps the player
// in a local 4 below the entry esp; the hotseat player is cleared at the
// end.
void people_turns(rc::Cpu& c) {
	constexpr uint32_t depth = 0x14;
	const Game game = the_game(c);
	civ3::Local<int32_t> slot = civ3::Frame(c).local<int32_t>(4);
	Field<int32_t> hotseat_player = game.unknown_158();
	Field<int32_t> screen = civ3::the_main_screen(c).screen_player();
	Field<uint8_t> loading = civ3::loading_game(c);
	const auto player = [&](int32_t k) { return civ3::player(c, u32(k)); };
	const auto id_of = [&](int32_t k) { return player(k).id().get(); };
	const auto in_game = [&](int32_t id) { return (game.player_bits() & bit(id)) != 0; };
	const auto human = [&](int32_t id) { return (game.human_players() & bit(id)) != 0; };
	const auto quit = [&] {
		civ3::quit_game(c) = 1;
		civ3::net::net_globals::back_to_menu(c) = 1;
	};
	const auto hide_windows = [&] {
		direct_at<engine::form_clear>(c, depth, Form(c, the_main_screen(c).addr), window_hidden);
		direct_at<engine::form_clear>(c, depth, the_main_screen(c).turn_window(), window_hidden);
	};
	const auto label = [&](uint32_t k) {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::the_text_buffer(c),
			civ3::text_labels(c)[k / sizeof(uint32_t)].get()).addr;
	};
	const auto name_param = [&](uint32_t i, int32_t k) {
		const gaddr<char> name = direct_at<players::civ_formal_name>(c, depth, player(k));
		direct_at<engine::text_param_string>(c, depth, i, name.as<const char>(), -1, -1);
	};
	const auto show = [&](Popup popup) { return direct_at<ui::popup_show>(c, depth, popup, 0, 0); };
	// MP_ENTER_PASSWORD with its text field: the password given, or none.
	const auto enter_password = [&](Popup popup) {
		name_param(1, screen);
		civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, popup, civ3::script_path(c).addr,
			::civ3::source_literals::str_mp_enter_password.ptr().addr, static_cast<int32_t>(none), 0,
			popup_flags_password, 0);
		civ3::direct_at<civ3::ui::popup_add_text>(c, depth, popup, label(0x38), false);
		direct_at<ui::text_field_group_add>(c, depth, popup.choices_storage().text_fields(),
			label(0x34), ::civ3::source_literals::str_none.ptr().addr, password_size);
		const int32_t r = show(popup);
		copy_string(c, player(screen).password().addr, r == 0 ? civ3::entered_text(c).addr : ::civ3::source_literals::str_none.ptr().addr);
	};
	// The hotseat's password and the start of the person's turn; false where
	// it ended the game.
	const auto hotseat = [&]() -> bool {
		const Popup popup = deref(c, direct_at<ui::get_popup_form>(c, depth));
		hide_windows();
		direct_at<ui::main_gui_close>(c, depth, the_main_gui(c), 0);
		civ3::direct_at<civ3::ui::animator_end_messages>(c, depth, civ3::the_animator(c));
		const uint32_t own = player(screen).password().addr;
		if (game.turn() == 0 && same(c, own, ::civ3::source_literals::str_none.ptr().addr)) {
			enter_password(popup);
		} else if (!same(c, own, ::civ3::source_literals::str_none.ptr().addr)) {
			for (;;) {
				name_param(1, screen);
				civ3::direct_at<civ3::ui::popup_form_set_text>(c, depth, popup,
					civ3::script_path(c).addr, ::civ3::source_literals::str_mp_retrieve_password.ptr().addr,
					static_cast<int32_t>(password_size),
					static_cast<int32_t>(::civ3::source_literals::str_none.ptr().addr), popup_flags_password, 0);
				if (show(popup) != 0) {
					quit();
					return false;
				}
				if (same(c, civ3::entered_text(c).addr, player(screen).password().addr)) break;
				if (same(c, civ3::entered_text(c).addr, game.password().addr)) {
					enter_password(popup);
					break;
				}
				popup.set_script_text_at(c, depth, script_path(c).addr, ::civ3::source_literals::str_mp_invalid_password.ptr(), -1, 0, 0, 0);
				show(popup);
			}
		}
		if (quitting(c)) return false;
		const int32_t q = slot;
		hotseat_player = q;
		const Popup phase = deref(c, direct_at<ui::get_popup_form>(c, depth));
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, player(q).custom_leader_name().addr,
			static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, q);
		phase.set_script_text_at(c, depth, script_path(c).addr, ::source_literals::str_movement_phase.ptr(), -1, 0, 0, 0);
		show(phase);
		// The map at its capital, else at its first unit.
		const IdList cities = the_city_list(c);
		const int32_t capital = player(q).capital();
		const auto center = [&](int32_t x, int32_t y) {
			civ3::direct_at<civ3::ui::main_screen_center_on>(c, depth, civ3::the_main_screen(c), x,
				y, 0, 0, 0);
		};
		if (const City city = find_city(cities, capital)) {
			center(city.x(), city.y());
		} else {
			const IdList units = the_unit_list(c);
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit u(c, units.object(i));
				if (u && u.owner() == screen) {
					center(u.x(), u.y());
					break;
				}
			}
		}
		civ3::direct_at<civ3::ui::map_view_update>(c, depth, civ3::net::screens::map_view(c));
		civ3::direct_at<civ3::ui::window_refresh>(c, depth, civ3::Form(c, civ3::the_main_screen(c).addr));
		for (const Form panel : {net::screens::turn_panel_1(c), net::screens::turn_panel_2(c), net::screens::turn_panel_3(c)})
			panel.window().open_at(c, depth, 0);
		Field<uint8_t> log_shown = civ3::the_main_screen(c).main_gui_open();
		if (!log_shown) {
			log_shown = 1;
			::civ3::Window(c, civ3::the_main_gui(c).addr).refresh_at(c, depth);
		} else {
			civ3::direct_at<civ3::ui::window_open>(c, depth, civ3::Window(c, civ3::the_main_gui(c).addr), 0);
		}
		// The AIs' greetings and proposals [guess], and the trade.
		for (int32_t r = 0; r < int32_t{Player::count}; ++r) {
			const auto ai = [&](int32_t id) { return in_game(id) && id != 0 && !human(id); };
			if (r != screen) {
				if (ai(id_of(r)) && player(screen).contact_waiting()[u32(r)])
					(civ3::direct_at<civ3::players::ai_greet>(c, depth, civ3::Player(c, player(screen).addr), r), civ3::previous_result(c));
				if (r != screen && ai(id_of(r)) && player(screen).deal_waiting()[u32(r)])
					(civ3::direct_at<civ3::players::ai_propose>(c, depth, civ3::Player(c, player(screen).addr), r), civ3::previous_result(c));
			}
			const int32_t id = id_of(r);
			if (id == 0 || !in_game(id) || r == screen) continue;
			const TripleList theirs = player(r).hotseat_offers()[u32(screen)];
			const TripleList ours = player(screen).hotseat_offers()[u32(r)];
			if (theirs.head() || ours.head())
				(civ3::direct_at<civ3::ui::diplomacy_form_do_diplomacy>(c, depth,
					civ3::the_diplomacy_form(c), static_cast<int32_t>(none), 0, r, 1, 0, 0,
					theirs.addr, ours.addr), civ3::previous_result(c));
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
			if (human(id_of(screen)) && (!loading || game.is_pbem())) {
				direct_at<players::do_production_phase>(c, depth, player(screen));
				civ3::direct_at<civ3::engine::pump_messages>(c, depth);
			}
			if (game.is_offline_mp() && human(id_of(screen)) && in_game(id_of(screen))) {
				direct_at<victory::check>(c, depth, false);
				direct_at<victory::hotseat_vote>(c, depth, int32_t{screen});
			}
		}
		if (!loading) {
			direct_at<players::begin_turn>(c, depth, player(screen));
			direct_at<players::review_units>(c, depth, player(screen));
			direct_at<players::begin_unit_turns>(c, depth, player(screen));
			direct_at<save::autosave>(c, depth);
		}
		loading = 0;
		civ3::direct_at<civ3::ui::main_screen_end_human_turn>(c, depth, civ3::the_main_screen(c));
		if (!game.is_pbem() || id_of(screen) == 0) continue;
		// The next person's offer, round from the first where none follows.
		const Popup popup = deref(c, direct_at<ui::get_popup_form>(c, depth));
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
		popup.set_script_text_at(c, depth, script_path(c).addr, ::source_literals::str_mp_pbem_question.ptr(), -1, 0, 0, 0);
		const int32_t r = show(popup);
		if (r == 0) {
			if (wrapped) direct_at<interturn>(c, depth);
			direct_at<save::save_game_dialog>(c, depth);
			quit();
		} else if (r == 1) {
			civ3::the_animator(c).map_redraw() = 1;
		}
	}
	hotseat_player = 0;
}


// The popup on the stack's destructor as the game loop inlines it: its
// text's list's arena part's inlined.
void destruct_popup(Cpu& c, uint32_t depth, GamePopup popup) {
	using ui::Inline;
	constexpr ui::GamePopupInlines inlines{Inline::none, Inline::once, Inline::none, Inline::none, Inline::none};
	ui::destruct_game_popup<inlines>(c, depth, popup);
}

// The game: a new game's (mode 0) main screen set up, a loaded one's start
// (0x521 for none); then the game started (game_start, with whether it was
// loaded), and while it ends back to the menu, again. Each start: the
// screens, the history, the map at the screen player's selected unit or
// start, and but after a person's interrupted turn (loading) the map's
// turn and reveal, the debug screen, the cursor, the units on water that
// the original moves into a transport, and in a hotseat game the master
// password (on a popup on the stack, 0x26c0 below the entry esp), else the
// single game's start [guess]; the timer, and the turns: the people's
// (while loading), the turn between the players', and the victory's
// check, until the quit flag or a game's end. In a network game the
// network runs it [guess].
void game_loop(rc::Cpu& c, int32_t mode) {
	constexpr uint32_t depth = 0x26d4;
	const GamePopup game_popup = Frame(c).local<GamePopup>(0x26c0);
	const Popup popup = game_popup.popup();
	const Game game = the_game(c);
	Field<uint8_t> loading = civ3::loading_game(c);
	Field<int32_t> quit = civ3::quit_game(c);
	Field<uint8_t> back = civ3::net::net_globals::back_to_menu(c);
	civ3::Local<uint8_t> loaded = civ3::Frame(c).local<uint8_t>(0x26c4);
	if (mode == 0) civ3::direct_at<civ3::ui::main_screen_new_game>(c, depth,
		civ3::the_main_screen(c));
	else if (mode == loaded_none) mode = 0;
	const auto prepare = [&] {
		quit = 0;
		back = 0;
		civ3::direct_at<civ3::engine::flush_paint_messages>(c, depth);
		civ3::direct_at<civ3::game::game_prepare_start>(c, depth);
		civ3::direct_at<civ3::engine::game_prepare_screens>(c, depth);
	};
	const auto cursor = [&] {
		Field<uint8_t> busy = the_main_screen(c).cursor_busy_flag();
		if (busy || civ3::direct_at<civ3::engine::window_shown>(c, depth, Form(c, the_main_screen(c).cursor_object().addr).window()) != 0) {
			civ3::platform_at<platform::input::set_cursor>(c, depth, the_main_screen(c).cursor_handle().get());
			busy = 0;
		}
		civ3::direct_at<civ3::engine::form_reset>(c, depth, Form(c, the_main_screen(c).cursor_object().addr));
	};
	const auto start = [&] {
		turn_no_game_running(c) = 1;
		return direct_at<ui::game_start>(c, depth, loaded.get()) != 0;
	};
	prepare();
	loaded = mode != 0;
	bool done = false;
	{
		turn_no_game_running(c) = 1;
		done = direct_at<ui::game_start>(c, depth, loaded.get()) != 0;
	}
	while (!done) {
		turn_no_game_running(c) = 0;
		if (!multiplayer(c, depth)) {
			civ3::direct_at<civ3::ui::main_screen_start_turns>(c, depth, civ3::the_main_screen(c));
			civ3::direct_at<civ3::ui::map_view_lay_out>(c, depth, turn_advisor_map(c),
				0x12c, 0x91, 1);
		}
		if (!loading) direct_at<history::record_turn>(c, depth, the_history(c));
		direct_at<ui::history_book_start>(c, depth, turn_history_book(c));
		if (!multiplayer(c, depth)) {
			const Map map = the_map(c);
			const int32_t t = map.start_locations()[u32(screen_player(c))] & 0xFFFF;
			const int32_t half = map.width() >> 1;
			const int32_t y = quotient(c, t, half, "game_loop");
			const int32_t x = (y & 1) + (t % half) * 2;
			civ3::direct_at<civ3::ui::window_open>(c, depth, the_main_screen(c).turn_window().window(), 0);
			direct_at<engine::form_clear>(c, depth, Form(c, the_main_screen(c).addr), window_hidden);
			direct_at<ui::main_gui_start>(c, depth, the_main_gui(c));
			const Unit selected(c, civ3::the_main_screen(c).current_unit());
			if (selected)
				(civ3::direct_at<civ3::ui::main_screen_center_on>(c, depth,
					civ3::the_main_screen(c), selected.x(), selected.y(), 0, 0, 0), civ3::previous_result(c));
			else
				civ3::direct_at<civ3::ui::main_screen_center_on>(c, depth,
					civ3::the_main_screen(c), static_cast<int32_t>(u32(x) & 0xFFFF),
					static_cast<int32_t>(u32(y) & 0xFFFF), 0, 0, 0);
		}
		if (!loading) {
			if (the_scenario(c).sections_loaded()[1] && !multiplayer(c, depth))
				direct_at<map::place_scenario_things>(c, depth, the_map(c));
			direct_at<map::reveal>(c, depth, the_map(c), civ3::the_scenario(c).game_setup().map_visible() != 0);
			if (civ3::the_scenario(c).game_setup().debug_mode() && !multiplayer(c, depth))
				(civ3::direct_at<civ3::ui::main_screen_debug_start>(c, depth,
					civ3::the_main_screen(c)), civ3::previous_result(c));
			civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), 1, 0);
			cursor();
			// The land units at sea into a transport, where one takes them.
			const IdList units = the_unit_list(c);
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit u(c, units.object(i));
				if (!u) continue;
				if (civ3::the_scenario(c).unit_types()[u32(u.type())].unit_class() == biq::UnitType::sea) continue;
				const Tile t{c, direct_at<map::tile_at>(c, depth, u.x(), u.y()).addr};
				if (!static_cast<uint8_t>(::civ3::Tile(c, t.addr).is_water_at(c, depth))) continue;
				const Unit transport = direct_at<units::select_transport>(c, depth, u, u.x(), u.y(), false);
				if (transport) direct_at<units::load>(c, depth, u, transport);
			}
			if (!multiplayer(c, depth)) {
				if (game.is_offline_mp()) {
					ui::construct_game_popup(c, depth, game_popup);
					civ3::direct_at<civ3::ui::input_pause>(c, depth);
					direct_at<engine::form_clear>(c, depth, Form(c, the_main_screen(c).addr), window_hidden);
					direct_at<engine::form_clear>(c, depth, the_main_screen(c).turn_window(), window_hidden);
					direct_at<ui::main_gui_close>(c, depth, the_main_gui(c), 0);
					popup.set_script_text_at(c, depth, script_path(c).addr, ::source_literals::str_mp_enter_admin_password.ptr(), -1, 0, popup_flags_password, 0);
					const auto label = [&](uint32_t k) {
						return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
							civ3::the_text_buffer(c),
							civ3::text_labels(c)[k / sizeof(uint32_t)].get()).addr;
					};
					civ3::direct_at<civ3::ui::popup_add_text>(c, depth, popup, label(0x38), false);
					direct_at<ui::text_field_group_add>(c, depth, popup.choices_storage().text_fields(),
						label(0x34), ::civ3::source_literals::str_none.ptr().addr, password_size);
					const bool cancelled = static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0,
						0)) != 0;
					copy_string(c, game.password().addr, cancelled ? ::civ3::source_literals::str_none.ptr().addr : civ3::entered_text(c).addr);
					civ3::direct_at<civ3::ui::input_resume>(c, depth);
					destruct_popup(c, depth, game_popup);
				} else {
					direct_at<game::game_start_single>(c, depth);
				}
			}
		}
		cursor();
		civ3::direct_at<civ3::engine::timer_set>(c, depth, EngineTimer(c, the_main_screen(c).turn_timer().addr),
			civ3::TimerCallback(civ3::code_of<&civ3::ui::main_screen_timer_tick>().addr), civ3::the_main_screen(c).addr, 30000, 5);
		civ3::direct_at<civ3::game::advisor_close>(c, depth);
		if (multiplayer(c, depth)) {
			direct_at<net::run_game>(c, depth, the_mp_object(c));
			if (multiplayer(c, depth)) direct_at<civ3::net::host_end>(c, depth);
		} else {
			while (!quit) {
				direct_at<people_turns>(c, depth);
				if (quit) break;
				if (loading) continue;
				const int32_t ended = game.end_kind();
				direct_at<interturn>(c, depth);
				if (ended == -1 && game.end_kind() != -1) {
					quit = 1;
					back = 1;
				} else if (direct_at<victory::check>(c, depth, false)) {
					break;
				}
				civ3::direct_at<civ3::engine::pump_messages_idle>(c, depth);
			}
			civ3::direct_at<civ3::game::deferred_deletions_flush>(c, depth);
		}
		civ3::direct_at<civ3::ui::main_gui_close>(c, depth, the_main_gui(c), 1);
		const Form turn_window = the_main_screen(c).turn_window();
		const engine::WindowSurface surface(c, turn_window.surface().jgl_surface());
		const uint32_t state = surface ? surface.clear_colour_at(c, depth) : 0xffu;
		direct_at<engine::form_clear>(c, depth, turn_window, state);
		civ3::direct_at<civ3::ui::window_close>(c, depth, the_main_screen(c).turn_window().window());
		civ3::direct_at<civ3::game::sound_stop>(c, depth);
		direct_at<game::reset>(c, depth);
		if (!back) break;
		prepare();
		done = start();
	}
	civ3::direct_at<civ3::game::game_cleanup>(c, depth);
	civ3::direct_at<civ3::ui::input_pause>(c, depth);
}

} // namespace civ3::world

namespace civ3::history {

// The years from the book's last (HistoryBook::year) to now's date's (0 is
// 1), on a date that is a local below the entry esp.
int32_t years_since(rc::Cpu& c, gaddr<void> book) {
	constexpr uint32_t depth = 0x84;
	const Date now = civ3::Frame(c).local<Date>(0x7c);
	const int32_t turn = the_game(c).turn();
	civ3::direct_at<civ3::engine::dataio_construct>(c, depth, civ3::DataIO(c, now.addr));
	now.io().vtable() = CIV3_VTABLE(date_vtable).addr;
	civ3::direct_at<civ3::date::construct>(c, depth, civ3::Date(c, now.addr));
	direct_at<date::set_turn>(c, depth, now, turn);
	const int32_t years = static_cast<int32_t>(u32(year_of(now.year())) - u32(HistoryBook(c, book.addr).year()));
	civ3::direct_at<civ3::engine::dataio_destruct>(c, depth, civ3::DataIO(c, now.addr));
	return years;
}

} // namespace civ3::history

namespace civ3::date {

// The turns of each of the GAME's seven parts of the time scale count its
// time units a turn (unsigned, as the original compares them); those past
// the last count one each. In years the date's year is the start's plus
// them; in months and weeks, from the start's month or week, the year and
// the month or week of it. Another unit leaves the date. The original
// reads time units through two aliases of the same GAME array (0x009c4130).
void set_turn(rc::Cpu& c, Date d, int32_t turn) {
	const uint32_t units = u32(units_at_turn(c, d, u32(turn)));
	const biq::GameSetup setup = the_scenario(c).game_setup();
	const auto split = [&](int32_t start, int32_t per_year, Field<int32_t> part) {
		const int32_t i = static_cast<int32_t>(units + u32(start) - 1);
		d.year() = static_cast<int32_t>(u32(i / per_year) + u32(setup.start_year().get()));
		part = i % per_year;
	};
	switch (int32_t{d.unit()}) {
	case Date::years: d.year() = static_cast<int32_t>(units + u32(setup.start_year().get())); break;
	case Date::months: split(setup.start_month().get(), 12, d.month()); break;
	case Date::weeks: split(setup.start_week().get(), 52, d.week()); break;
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

// A game's start made ready (cdecl), where one is pending (start_pending):
// the input resumed, and the game's rules the new game's.
uint32_t civ3::game::game_prepare_start(rc::Cpu& c) {
	civ3::direct_at<civ3::ui::input_resume>(c, 0);
	return civ3::the_game(c).flags() = civ3::the_new_game(c).rules();
}
CIV3_ADAPTER(game_prepare_start, civ3::game::game_prepare_start);


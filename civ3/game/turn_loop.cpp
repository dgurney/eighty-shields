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
int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
bool quitting() { return civ3::quit_game() != 0; }
int32_t year_of(int32_t y) { return y != 0 ? y : 1; }
// The C runtime's strcmp's equality and strcpy, which the original inlines.
bool same(civ3::gaddr<char> a, civ3::gaddr<const char> b) {
	for (;; a += 1, b += 1) {
		const uint8_t x = Bytes(a).at<uint8_t>(0), y = Bytes(b).at<uint8_t>(0);
		if (x != y) return false;
		if (!x) return true;
	}
}
void copy_string(civ3::gaddr<char> to, civ3::gaddr<const char> from) {
	uint8_t b;
	do {
		b = Bytes(from).at<uint8_t>(0);
		from += 1;
		Bytes(to).at<uint8_t>(0) = b;
		to += 1;
	} while (b);
}
int32_t quotient(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(fn);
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
void begin_unit_turns(Player p) {
	const IdList units = the_unit_list();
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u(units.object(i).as<Unit>());
		if (!u || u.owner() != p.id()) continue;
		if (multiplayer() && u.unknown_22c() != 0) continue;
		units::start_turn(u);
	}
}

} // namespace civ3::players

namespace civ3::world {

// The cities' status bit 8 cleared, then set in the city of most culture
// toward its owner (City::culture by its owner) among those of a culture a
// turn above 2, and in the next of another owner, as the original keeps
// the second: replaced only by a city of another owner than the first's.
void mark_culture_leaders() {
	const IdList cities = the_city_list();
	for (int32_t i = 0; i <= cities.last(); ++i)
		if (const City city = find_city(cities, i)) city.status() = city.status() & ~culture_leader;
	City first(0), second(0);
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
void interturn() {
	const Game game = the_game();
	civ3::ui::window_refresh(civ3::the_main_gui().as<civ3::Form>());
	const uint32_t cursor = platform::input::cursor();
	platform::input::set_cursor(platform::input::load_cursor(0, idc_wait));
	const auto done = [&] {
		platform::input::set_cursor(cursor);
		// From the entry esp, as the original's tail jump to it.
		civ3::engine::pump_messages();
	};
	const auto human = [&](int32_t id) { return (game.human_players() & bit(id)) != 0; };
	const auto offline_mp = [&] { return game.is_offline_mp() != 0; };
	if (!quitting()) {
		for (int32_t q = int32_t{Player::count} - 1; q >= 0; --q) {
			const Player p = civ3::player(u32(q));
			if (!human(p.id()) || game.is_pbem() || multiplayer()) {
				if (game.player_bits() & bit(p.id())) {
					if (offline_mp() || !human(p.id())) civ3::engine::player_reset_unit_animations(q);
					players::begin_turn(p);
					players::review_units(p);
					if (offline_mp() || !human(p.id())) {
						players::begin_unit_turns(p);
						for (uint32_t pass = 0; pass < 2; ++pass) {
							if (civ3::ui::main_screen_player_sits_out(civ3::the_main_screen(), q))
								civ3::ui::main_screen_skip_units(civ3::the_main_screen(), q);
							players::run_unit_orders(p, pass != 0);
						}
						civ3::engine::player_fortify_unit_animations(q);
						civ3::engine::pump_messages();
					}
				}
			}
			if (quitting()) break;
		}
	}
	if (!quitting()) {
		for (int32_t q = 0; q < int32_t{Player::count}; ++q) {
			const Player p = civ3::player(u32(q));
			const int32_t id = p.id();
			if ((game.player_bits() & bit(id)) && !(offline_mp() && human(id))) {
				players::do_production_phase(p);
				civ3::engine::pump_messages();
			}
			if (quitting()) break;
		}
		if (!quitting()) civ3::game::ai_diplomacy(the_game());
	}
	civ3::engine::pump_messages();
	if (quitting()) return done();
	plague();
	climate();
	resource_upkeep();
	mark_culture_leaders();
	if (!multiplayer()) {
		const auto era = [&] { return civ3::player(u32(screen_player())).era().get(); };
		const HistoryBook book = turn_history_book();
		const gaddr<void> at = book.ptr();
		if (era() < later_era && history::years_since(at) >= early_years)
			ui::history_book_show(book);
		if (era() >= later_era && history::years_since(at) >= later_years)
			ui::history_book_show(book);
	}
	platform::process::debug_output(civ3::host_text(::civ3::source_literals::str_city_net_update.ptr()));
	civ3::trade_net::recompute_city_connections(civ3::the_trade_net(), 1);
	power_ranking(game);
	score::update_averages(game);
	game.turn() = game.turn() + 1;
	history::record_turn(the_history());
	civ3::ui::window_refresh(civ3::the_main_gui().as<civ3::Form>());
	civ3::the_animator().map_redraw() = 1;
	civ3::engine::unit_art_refresh(civ3::the_unit_art());
	civ3::game::deferred_deletions_flush();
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
void power_ranking(Game) {
	const Game game = the_game();
	const int32_t types = civ3::the_scenario().unit_type_count();
	const Ptr<biq::UnitType> type_at = the_scenario().unit_types();
	int32_t best_attack[3] = {1, 1, 1}, best_defence[3] = {1, 1, 1}, best_bombard[3] = {1, 1, 1};
	const auto player = [&](int32_t q) { return civ3::player(u32(q)); };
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
		int32_t v = plus(quotient(plus(p.gold_key(), p.gold_rest()), plus(cities, 1), "game_power_ranking"),
		                 plus(times(cities, 200), 1));
		const int32_t culture = p.culture().per_turn();
		v = plus(v, plus(culture < 0 ? 0 : culture, times(times(p.tech_count(), cities), 10)));
		const IdList list = the_city_list();
		for (int32_t i = 0; i <= list.last(); ++i) {
			const City city = find_city(list, i);
			if (!city || int32_t{city.owner()} != q) continue;
			for (int32_t g = 0; g < civ3::the_scenario().resource_count(); ++g) {
				if (!cities::has_resource(city, g)) continue;
				const int32_t kind = civ3::the_scenario().resources()[u32(g)].type();
				if (kind == biq::Resource::strategic) v = plus(v, strategic_points);
				else if (kind == biq::Resource::luxury) v = plus(v, luxury_points);
			}
		}
		for (int32_t t = 0; t < types; ++t) {
			const biq::UnitType type = type_at[u32(t)];
			const int32_t k = type.unit_class();
			if (k < 0 || k > 2) continue;
			const int32_t worth = plus(plus(quotient(times(type.bombard_strength(), 20), best_bombard[k], "game_power_ranking"),
			                                quotient(times(type.attack(), 40), best_attack[k], "game_power_ranking")),
			                           quotient(times(type.defence(), 40), best_defence[k], "game_power_ranking"));
			v = plus(v, times(worth, p.unit_type_counts()[u32(t)]));
		}
		const IdList units = the_unit_list();
		for (int32_t i = 0; i <= units.last(); ++i) {
			const Unit u(units.object(i).as<Unit>());
			if (u && u.owner() == q && units::has_ability(u, biq::UnitType::nuclear)) v = plus(v, nuclear_points);
		}
		const int32_t buildings = civ3::the_scenario().building_count();
		for (int32_t b = 0; b < buildings; ++b) {
			if (civ3::the_scenario().buildings()[u32(b)].characteristics() & biq::Building::wonder) continue;
			if (civ3::players::has_wonder(p, b)) v = plus(v, building_points);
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
void people_turns() {
	const Game game = the_game();
	civ3::storage_t<int32_t> slot_storage{};
	civ3::Local<int32_t> slot = civ3::local_view<int32_t>(slot_storage);
	Field<int32_t> hotseat_player = game.unknown_158();
	Field<int32_t> screen = civ3::the_main_screen().screen_player();
	Field<uint8_t> loading = civ3::loading_game();
	const auto player = [&](int32_t k) { return civ3::player(u32(k)); };
	const auto id_of = [&](int32_t k) { return player(k).id().get(); };
	const auto in_game = [&](int32_t id) { return (game.player_bits() & bit(id)) != 0; };
	const auto human = [&](int32_t id) { return (game.human_players() & bit(id)) != 0; };
	const auto quit = [&] {
		civ3::quit_game() = 1;
		civ3::net::net_globals::back_to_menu() = 1;
	};
	const auto hide_windows = [&] {
		engine::form_clear(the_main_screen().as<Form>(), window_hidden);
		engine::form_clear(the_main_screen().turn_window(), window_hidden);
	};
	const auto label = [&](uint32_t k) {
		return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[k / sizeof(uint32_t)].get());
	};
	const auto name_param = [&](uint32_t i, int32_t k) {
		const gaddr<char> name = players::civ_formal_name(player(k));
		engine::text_param_string(i, name.as<const char>(), -1, -1);
	};
	const auto show = [&](Popup popup) { return ui::popup_show(popup, 0, 0); };
	// MP_ENTER_PASSWORD with its text field: the password given, or none.
	const auto enter_password = [&](Popup popup) {
		name_param(1, screen);
		civ3::ui::popup_form_set_text(popup, civ3::script_path().ptr(), ::civ3::source_literals::str_mp_enter_password.ptr(), static_cast<int32_t>(none), nullptr, popup_flags_password, nullptr);
		civ3::ui::popup_add_text(popup, label(0x38), false);
		ui::text_field_group_add(popup.choices_storage().text_fields(), label(0x34), ::civ3::source_literals::str_none.ptr(), password_size);
		const int32_t r = show(popup);
		copy_string(player(screen).password().ptr(), r == 0 ? civ3::entered_text().ptr() : ::civ3::source_literals::str_none.ptr());
	};
	// The hotseat's password and the start of the person's turn; false where
	// it ended the game.
	const auto hotseat = [&]() -> bool {
		const Popup popup = deref(ui::get_popup_form());
		hide_windows();
		ui::main_gui_close(the_main_gui(), 0);
		civ3::ui::animator_end_messages(civ3::the_animator());
		const gaddr<char> own = player(screen).password().ptr();
		if (game.turn() == 0 && same(own, ::civ3::source_literals::str_none.ptr())) {
			enter_password(popup);
		} else if (!same(own, ::civ3::source_literals::str_none.ptr())) {
			for (;;) {
				name_param(1, screen);
				civ3::ui::popup_form_set_text(popup, civ3::script_path().ptr(), ::civ3::source_literals::str_mp_retrieve_password.ptr(), static_cast<int32_t>(password_size), ::civ3::source_literals::str_none.ptr(), popup_flags_password, nullptr);
				if (show(popup) != 0) {
					quit();
					return false;
				}
				if (same(civ3::entered_text().ptr(), player(screen).password().ptr())) break;
				if (same(civ3::entered_text().ptr(), game.password().ptr())) {
					enter_password(popup);
					break;
				}
				popup.set_script_text(script_path().ptr(), ::civ3::source_literals::str_mp_invalid_password.ptr(), -1, 0, 0, 0);
				show(popup);
			}
		}
		if (quitting()) return false;
		const int32_t q = slot;
		hotseat_player = q;
		const Popup phase = deref(ui::get_popup_form());
		civ3::engine::text_param_string(0, player(q).custom_leader_name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_int(0, q);
		phase.set_script_text(script_path().ptr(), ::source_literals::str_movement_phase.ptr(), -1, 0, 0, 0);
		show(phase);
		// The map at its capital, else at its first unit.
		const IdList cities = the_city_list();
		const int32_t capital = player(q).capital();
		const auto center = [&](int32_t x, int32_t y) {
			civ3::ui::main_screen_center_on(civ3::the_main_screen(), x, y, 0, 0, 0);
		};
		if (const City city = find_city(cities, capital)) {
			center(city.x(), city.y());
		} else {
			const IdList units = the_unit_list();
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit u(units.object(i).as<Unit>());
				if (u && u.owner() == screen) {
					center(u.x(), u.y());
					break;
				}
			}
		}
		civ3::ui::map_view_update(civ3::net::screens::map_view());
		civ3::ui::window_refresh(civ3::the_main_screen().as<civ3::Form>());
		for (const Form panel : {net::screens::turn_panel_1(), net::screens::turn_panel_2(), net::screens::turn_panel_3()})
			panel.window().open(0);
		Field<uint8_t> log_shown = civ3::the_main_screen().main_gui_open();
		if (!log_shown) {
			log_shown = 1;
			civ3::the_main_gui().as<::civ3::Window>().refresh();
		} else {
			civ3::ui::window_open(civ3::the_main_gui().as<civ3::Window>(), 0);
		}
		// The AIs' greetings and proposals [guess], and the trade.
		for (int32_t r = 0; r < int32_t{Player::count}; ++r) {
			const auto ai = [&](int32_t id) { return in_game(id) && id != 0 && !human(id); };
			if (r != screen) {
				if (ai(id_of(r)) && player(screen).contact_waiting()[u32(r)])
					civ3::players::ai_greet(player(screen), r);
				if (r != screen && ai(id_of(r)) && player(screen).deal_waiting()[u32(r)])
					civ3::players::ai_propose(player(screen), r);
			}
			const int32_t id = id_of(r);
			if (id == 0 || !in_game(id) || r == screen) continue;
			const TripleList theirs = player(r).hotseat_offers()[u32(screen)];
			const TripleList ours = player(screen).hotseat_offers()[u32(r)];
			if (theirs.head() || ours.head())
				civ3::ui::diplomacy_form_do_diplomacy(civ3::the_diplomacy_form(), static_cast<int32_t>(none), 0, r, 1, 0, 0, theirs, ours);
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
		if (quitting()) break;
		q = slot;
		const int32_t id = id_of(q);
		if (!in_game(id) || !human(id)) continue;
		screen = q;
		if (game.is_offline_mp() && id != 0 && !hotseat()) break;
		if (game.is_offline_mp()) {
			if (human(id_of(screen)) && (!loading || game.is_pbem())) {
				players::do_production_phase(player(screen));
				civ3::engine::pump_messages();
			}
			if (game.is_offline_mp() && human(id_of(screen)) && in_game(id_of(screen))) {
				victory::check(false);
				victory::hotseat_vote(int32_t{screen});
			}
		}
		if (!loading) {
			players::begin_turn(player(screen));
			players::review_units(player(screen));
			players::begin_unit_turns(player(screen));
			save::autosave();
		}
		loading = 0;
		civ3::ui::main_screen_end_human_turn(civ3::the_main_screen());
		if (!game.is_pbem() || id_of(screen) == 0) continue;
		// The next person's offer, round from the first where none follows.
		const Popup popup = deref(ui::get_popup_form());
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
		popup.set_script_text(script_path().ptr(), ::source_literals::str_mp_pbem_question.ptr(), -1, 0, 0, 0);
		const int32_t r = show(popup);
		if (r == 0) {
			if (wrapped) interturn();
			save::save_game_dialog();
			quit();
		} else if (r == 1) {
			civ3::the_animator().map_redraw() = 1;
		}
	}
	hotseat_player = 0;
}

// The popup on the stack's destructor as the game loop inlines it: its
// text's list's arena part's inlined.
void destruct_popup(GamePopup popup) {
	using ui::Inline;
	constexpr ui::GamePopupInlines inlines{Inline::none, Inline::once, Inline::none, Inline::none, Inline::none};
	ui::destruct_game_popup<inlines>(popup);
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
void game_loop(int32_t mode) {
	civ3::storage_t<uint8_t> loaded_storage{};
	civ3::storage_t<GamePopup> game_popup_storage{};
	const GamePopup game_popup = civ3::local_view<GamePopup>(game_popup_storage);
	const Popup popup = game_popup.popup();
	const Game game = the_game();
	Field<uint8_t> loading = civ3::loading_game();
	Field<int32_t> quit = civ3::quit_game();
	Field<uint8_t> back = civ3::net::net_globals::back_to_menu();
	civ3::Local<uint8_t> loaded = civ3::local_view<uint8_t>(loaded_storage);
	if (mode == 0) civ3::ui::main_screen_new_game(civ3::the_main_screen());
	else if (mode == loaded_none) mode = 0;
	const auto prepare = [&] {
		quit = 0;
		back = 0;
		civ3::engine::flush_paint_messages();
		civ3::game::game_prepare_start();
		civ3::engine::game_prepare_screens();
	};
	const auto cursor = [&] {
		Field<uint8_t> busy = the_main_screen().cursor_busy_flag();
		if (busy || civ3::engine::window_shown(civ3::cast<Form>(the_main_screen().cursor_object()).window()) != 0) {
			platform::input::set_cursor(the_main_screen().cursor_handle().get());
			busy = 0;
		}
		civ3::engine::form_reset(civ3::cast<Form>(the_main_screen().cursor_object()));
	};
	const auto start = [&] {
		turn_no_game_running() = 1;
		return ui::game_start(loaded.get()) != 0;
	};
	prepare();
	loaded = mode != 0;
	bool done = false;
	{
		turn_no_game_running() = 1;
		done = ui::game_start(loaded.get()) != 0;
	}
	while (!done) {
		turn_no_game_running() = 0;
		if (!multiplayer()) {
			civ3::ui::main_screen_start_turns(civ3::the_main_screen());
			civ3::ui::map_view_lay_out(turn_advisor_map(), 0x12c, 0x91, 1);
		}
		if (!loading) history::record_turn(the_history());
		ui::history_book_start(turn_history_book());
		if (!multiplayer()) {
			const Map map = the_map();
			const int32_t t = map.start_locations()[u32(screen_player())] & 0xFFFF;
			const int32_t half = map.width() >> 1;
			const int32_t y = quotient(t, half, "game_loop");
			const int32_t x = (y & 1) + (t % half) * 2;
			civ3::ui::window_open(the_main_screen().turn_window().window(), 0);
			engine::form_clear(the_main_screen().as<Form>(), window_hidden);
			ui::main_gui_start(the_main_gui());
			const Unit selected(civ3::the_main_screen().current_unit());
			if (selected)
				civ3::ui::main_screen_center_on(civ3::the_main_screen(), selected.x(), selected.y(), 0, 0, 0);
			else
				civ3::ui::main_screen_center_on(civ3::the_main_screen(), static_cast<int32_t>(u32(x) & 0xFFFF), static_cast<int32_t>(u32(y) & 0xFFFF), 0, 0, 0);
		}
		if (!loading) {
			if (the_scenario().sections_loaded()[1] && !multiplayer())
				map::place_scenario_things(the_map());
			map::reveal(the_map(), civ3::the_scenario().game_setup().map_visible() != 0);
			if (civ3::the_scenario().game_setup().debug_mode() && !multiplayer())
				civ3::ui::main_screen_debug_start(civ3::the_main_screen());
			civ3::ui::message_log_progress(civ3::the_main_gui(), 1, nullptr);
			cursor();
			// The land units at sea into a transport, where one takes them.
			const IdList units = the_unit_list();
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit u(units.object(i).as<Unit>());
				if (!u) continue;
				if (civ3::the_scenario().unit_types()[u32(u.type())].unit_class() == biq::UnitType::sea) continue;
				const Tile t = map::tile_at(u.x(), u.y());
				if (!static_cast<uint8_t>(t.is_water())) continue;
				const Unit transport = units::select_transport(u, u.x(), u.y(), false);
				if (transport) units::load(u, transport);
			}
			if (!multiplayer()) {
				if (game.is_offline_mp()) {
					ui::construct_game_popup(game_popup);
					civ3::ui::input_pause();
					engine::form_clear(the_main_screen().as<Form>(), window_hidden);
					engine::form_clear(the_main_screen().turn_window(), window_hidden);
					ui::main_gui_close(the_main_gui(), 0);
					popup.set_script_text(script_path().ptr(), ::source_literals::str_mp_enter_admin_password.ptr(), -1, 0, popup_flags_password, 0);
					const auto label = [&](uint32_t k) {
						return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[k / sizeof(uint32_t)].get());
					};
					civ3::ui::popup_add_text(popup, label(0x38), false);
					ui::text_field_group_add(popup.choices_storage().text_fields(), label(0x34), ::civ3::source_literals::str_none.ptr(), password_size);
					const bool cancelled = static_cast<uint32_t>(civ3::ui::popup_show(popup, 0, 0)) != 0;
					copy_string(game.password().ptr(), cancelled ? ::civ3::source_literals::str_none.ptr() : civ3::entered_text().ptr());
					civ3::ui::input_resume();
					destruct_popup(game_popup);
				} else {
					game::game_start_single();
				}
			}
		}
		cursor();
		civ3::engine::timer_set(the_main_screen().turn_timer(), civ3::timer_callback<&civ3::ui::main_screen_timer_tick>(), civ3::the_main_screen(), 30000, 5);
		civ3::game::advisor_close();
		if (multiplayer()) {
			net::run_game(the_mp_object());
			if (multiplayer()) civ3::net::host_end();
		} else {
			while (!quit) {
				people_turns();
				if (quit) break;
				if (loading) continue;
				const int32_t ended = game.end_kind();
				interturn();
				if (ended == -1 && game.end_kind() != -1) {
					quit = 1;
					back = 1;
				} else if (victory::check(false)) {
					break;
				}
				civ3::engine::pump_messages_idle();
			}
			civ3::game::deferred_deletions_flush();
		}
		civ3::ui::main_gui_close(the_main_gui(), 1);
		const Form turn_window = the_main_screen().turn_window();
		const engine::WindowSurface surface = turn_window.surface().jgl_surface()->as<engine::WindowSurface>();
		const uint32_t state = surface ? surface.clear_colour() : 0xffu;
		engine::form_clear(turn_window, state);
		civ3::ui::window_close(the_main_screen().turn_window().window());
		civ3::game::sound_stop();
		game::reset();
		if (!back) break;
		prepare();
		done = start();
	}
	civ3::game::game_cleanup();
	civ3::ui::input_pause();
}

} // namespace civ3::world

namespace civ3::history {

// The years from the book's last (HistoryBook::year) to now's date's (0 is
// 1), on a date that is a local below the entry esp.
int32_t years_since(gaddr<void> book) {
	civ3::storage_t<Date> now_storage{};
	const Date now = civ3::local_view<Date>(now_storage);
	const int32_t turn = the_game().turn();
	civ3::engine::dataio_construct(now.as<civ3::DataIO>());
	now.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::date::construct(now);
	date::set_turn(now, turn);
	const int32_t years = static_cast<int32_t>(u32(year_of(now.year())) - u32(HistoryBook(book.as<HistoryBook>()).year()));
	civ3::engine::dataio_destruct(now.as<civ3::DataIO>());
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
void set_turn(Date d, int32_t turn) {
	const uint32_t units = u32(units_at_turn(d, u32(turn)));
	const biq::GameSetup setup = the_scenario().game_setup();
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

// A game's start made ready (cdecl), where one is pending (start_pending):
// the input resumed, and the game's rules the new game's.
uint32_t civ3::game::game_prepare_start() {
	civ3::ui::input_resume();
	return civ3::the_game().flags() = civ3::the_new_game().rules();
}

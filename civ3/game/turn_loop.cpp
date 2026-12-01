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
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/text.h"
#include "civ3/game/game.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/timer.h"
#include "civ3/game/labels.h"
#include "civ3/globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/audio.h"
#include "civ3/game/id_list.h"
#include "civ3/game/interface.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "platform/process.h"
#include "civ3/net/layer.h"
#include "platform/input.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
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
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_movement_phase, "MOVEMENT_PHASE");
CIV3_STRING(str_mp_enter_admin_password, "MP_ENTER_ADMIN_PASSWORD");
CIV3_STRING(str_mp_pbem_question, "MP_PBEM_QUESTION");

} // namespace source_literals
} // namespace

namespace {
using civ3::City;
using civ3::IdList;
using civ3::Player;
using civ3::Unit;
constexpr uint32_t none = 0xFFFFFFFFu;
// The wait cursor.
constexpr platform::input::SystemCursor idc_wait = platform::input::SystemCursor::wait;
// A city's status bit of the two most cultured [guess: their culture's
// display], and the culture a turn above which a city counts.
constexpr uint32_t culture_leader = 8;
constexpr int32_t least_culture_income = 2;
// The people's turns: the popup's flags of the passwords, the text
// field's length, the game's player of a hotseat game and its master
// password (Game+0x158, 0x15d), and the trade's lists between two players
// (Player::hotseat_offers's head).
constexpr uint32_t popup_flags_password = 0x44, password_size = 0xe4;
// The game loop's mode of a loaded game with none to load [guess].
constexpr int32_t loaded_none = 0x521;

bool quitting(civ3::GameState& rules_state) { return rules_state.quit_game != 0; }
// The C runtime's strcmp's equality and strcpy, which the original inlines.
bool same(char* a, const char* b) { return civ3::cstr::view(a) == civ3::cstr::view(b); }
void copy_string(char* to, const char* from) { civ3::cstr::copy(to, from); }

// The power ranking's points: of a city's strategic and luxury resources,
// of a nuclear weapon (ability 0x10), and of an improvement
// player_has_wonder gives it but a great wonder [sic]; the game's players
// by rank (Game+0xbc).
constexpr int32_t strategic_points = 20, luxury_points = 10, nuclear_points = 100, building_points = 200;

} // namespace

// In a network game, a unit the network holds [guess] has none.
void civ3::Player::begin_unit_turns(civ3::GameState& rules_state) {
	Player* p = this;
	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u(static_cast<Unit*>(units->object(i)));
		if (!u || u->owner != p->id) continue;
		if (civ3::net::is_multiplayer() && u->unknown_22c != 0) continue;
		u->start_turn(rules_state);
	}
}

namespace civ3::world {

// The cities' status bit 8 cleared, then set in the city of most culture
// toward its owner (City::culture by its owner) among those of a culture a
// turn above 2, and in the next of another owner, as the original keeps
// the second: replaced only by a city of another owner than the first's.
void mark_culture_leaders(civ3::GameState& rules_state) {
	IdList* cities = &rules_state.city_list;
	for (int32_t i = 0; i <= cities->last; ++i)
		if (City* city = find_city(cities, i)) city->status = city->status & ~culture_leader;
	City* first(0), *second(0);
	const auto culture = [&](City* city) { return int32_t{city->culture[int32_t{city->owner}]}; };
	for (int32_t i = 0; i <= cities->last; ++i) {
		City* city = find_city(cities, i);
		if (!city || city->culture_income <= least_culture_income) continue;
		if (!first) {
			first = city;
			continue;
		}
		const int32_t v = culture(city);
		if (v > culture(first)) {
			if (city->owner != first->owner) second = first;
			first = city;
		} else if (city->owner != first->owner && (!second || v > culture(second))) {
			second = city;
		}
	}
	if (first) first->status = first->status | culture_leader;
	if (second) second->status = second->status | culture_leader;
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
void interturn(civ3::GameState& rules_state) {
	Game* game = &rules_state.game;
	civ3::game::the_interface().refresh(civ3::game::Screen::main_gui);
	const platform::input::SystemCursor cursor = platform::input::cursor();
	platform::input::set_cursor(idc_wait);
	const auto done = [&] {
		platform::input::set_cursor(cursor);
		// From the entry esp, as the original's tail jump to it.
		civ3::engine::pump_messages();
	};
	const auto human = [&](int32_t id) { return (game->human_players & civ3::bit(id)) != 0; };
	const auto offline_mp = [&] { return game->is_offline_mp != 0; };
	if (!quitting(rules_state)) {
		for (int32_t q = int32_t{Player::count} - 1; q >= 0; --q) {
			Player* p = civ3::player(rules_state, q);
			if (!human(p->id) || game->is_pbem || civ3::net::is_multiplayer()) {
				if (game->player_bits & civ3::bit(p->id)) {
					if (offline_mp() || !human(p->id)) civ3::engine::player_reset_unit_animations(q);
					p->begin_turn(rules_state);
					p->review_units(rules_state);
					if (offline_mp() || !human(p->id)) {
						p->begin_unit_turns(rules_state);
						for (uint32_t pass = 0; pass < 2; ++pass) {
							civ3::game::the_interface().skip_if_sitting_out(q);
							p->run_unit_orders(rules_state, pass != 0);
						}
						civ3::engine::player_fortify_unit_animations(q);
						civ3::engine::pump_messages();
					}
				}
			}
			if (quitting(rules_state)) break;
		}
	}
	if (!quitting(rules_state)) {
		for (int32_t q = 0; q < int32_t{Player::count}; ++q) {
			Player* p = civ3::player(rules_state, q);
			const int32_t id = p->id;
			if ((game->player_bits & civ3::bit(id)) && !(offline_mp() && human(id))) {
				p->do_production_phase(rules_state);
				civ3::engine::pump_messages();
			}
			if (quitting(rules_state)) break;
		}
		if (!quitting(rules_state)) rules_state.game.ai_diplomacy(rules_state);
	}
	civ3::engine::pump_messages();
	if (quitting(rules_state)) return done();
	plague(rules_state);
	climate(rules_state);
	resource_upkeep(rules_state);
	mark_culture_leaders(rules_state);
	if (!civ3::net::is_multiplayer()) {
		civ3::game::the_interface().history_book(civ3::player(rules_state, civ3::game::the_interface().screen_player())->era);
	}
	platform::process::debug_output(civ3::host_text(::civ3::source_literals::str_city_net_update.ptr()));
	rules_state.trade_net.recompute_city_connections(rules_state, 1);
	game->power_ranking(rules_state);
	game->update_averages(rules_state);
	game->turn = game->turn + 1;
	rules_state.history.record_turn(rules_state);
	civ3::game::the_interface().refresh(civ3::game::Screen::main_gui);
	civ3::game::the_interface().redraw_map();
	civ3::the_unit_art().refresh();
	civ3::game::deferred_deletions_flush(rules_state);
	done();
}

} // namespace civ3::world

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
void civ3::Game::power_ranking(civ3::GameState& rules_state) {
	Game* game = &rules_state.game;
	const int32_t types = rules_state.scenario.unit_type_count;
	biq::UnitType* type_at = rules_state.scenario.unit_types;
	int32_t best_attack[3] = {1, 1, 1}, best_defence[3] = {1, 1, 1}, best_bombard[3] = {1, 1, 1};
	const auto player = [&](int32_t q) { return civ3::player(rules_state, q); };
	for (int32_t t = 0; t < types; ++t) {
		bool held = false;
		for (int32_t q = 1; q < int32_t{Player::count} && !held; ++q) {
			Player* p = player(q);
			held = (game->player_bits & civ3::bit(p->id)) && p->unit_type_counts[t] > 0;
		}
		if (!held) continue;
		biq::UnitType* type = &type_at[t];
		const int32_t k = type->unit_class;
		if (k < 0 || k > 2) continue;
		if (type->attack > best_attack[k]) best_attack[k] = type->attack;
		if (type->defence > best_defence[k]) best_defence[k] = type->defence;
		if (type->bombard_strength > best_bombard[k]) best_bombard[k] = type->bombard_strength;
	}
	int32_t points[Player::count] = {};
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		Player* p = player(q);
		p->unknown_24 = 0;
		p->unknown_28 = 0;
		if (!(game->player_bits & civ3::bit(p->id))) continue;
		const int32_t cities = p->city_count;
		int32_t v = civ3::checked_div(p->gold_key + p->gold_rest, cities + 1, "Game::power_ranking") + cities * 200 + 1;
		const int32_t culture = p->culture.per_turn;
		v = v + (culture < 0 ? 0 : culture) + p->tech_count * cities * 10;
		IdList* list = &rules_state.city_list;
		for (int32_t i = 0; i <= list->last; ++i) {
			City* city = find_city(list, i);
			if (!city || int32_t{city->owner} != q) continue;
			for (int32_t g = 0; g < rules_state.scenario.resource_count; ++g) {
				if (!city->has_resource(rules_state, g)) continue;
				const int32_t kind = rules_state.scenario.resources[g].type;
				if (kind == biq::Resource::strategic) v = v + strategic_points;
				else if (kind == biq::Resource::luxury) v = v + luxury_points;
			}
		}
		for (int32_t t = 0; t < types; ++t) {
			biq::UnitType* type = &type_at[t];
			const int32_t k = type->unit_class;
			if (k < 0 || k > 2) continue;
			const int32_t worth = civ3::checked_div(type->bombard_strength * 20, best_bombard[k], "Game::power_ranking") + civ3::checked_div(type->attack * 40, best_attack[k], "Game::power_ranking") + civ3::checked_div(type->defence * 40, best_defence[k], "Game::power_ranking");
			v = v + worth * p->unit_type_counts[t];
		}
		IdList* units = &rules_state.unit_list;
		for (int32_t i = 0; i <= units->last; ++i) {
			Unit* u(static_cast<Unit*>(units->object(i)));
			if (u && u->owner == q && u->has_ability(rules_state, biq::UnitType::nuclear)) v = v + nuclear_points;
		}
		const int32_t buildings = rules_state.scenario.building_count;
		for (int32_t b = 0; b < buildings; ++b) {
			if (rules_state.scenario.buildings[b].characteristics & biq::Building::wonder) continue;
			if (p->has_wonder(rules_state, b)) v = v + building_points;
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
		player(at)->unknown_24 = rank;
		player(at)->unknown_28 = most;
	}
	for (uint32_t k = 0; k < Player::count; ++k) game->players_by_rank[k] = 0;
	for (int32_t q = 1; q < int32_t{Player::count}; ++q) {
		Player* p = player(q);
		if (game->player_bits & civ3::bit(p->id))
			game->players_by_rank[p->unknown_24] = q;
	}
}

namespace civ3::world {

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
void people_turns(civ3::GameState& rules_state) {
	Game* game = &rules_state.game;
	int32_t slot{};
	int32_t& hotseat_player = game->unknown_158;
	civ3::game::Interface& ui = civ3::game::the_interface();
	const auto screen_player = [&] { return ui.screen_player(); };
	const auto loading = [] { return civ3::game::the_interface().loading(); };
	const auto player = [&](int32_t k) { return civ3::player(rules_state, k); };
	const auto id_of = [&](int32_t k) { return player(k)->id; };
	const auto in_game = [&](int32_t id) { return (game->player_bits & civ3::bit(id)) != 0; };
	const auto human = [&](int32_t id) { return (game->human_players & civ3::bit(id)) != 0; };
	const auto quit = [&] {
		rules_state.quit_game = 1;
		civ3::net::net_globals::back_to_menu() = 1;
	};
	const auto label = [&](uint32_t k) {
		return civ3::the_text_buffer().check_ptr(rules_state.text_labels[k / sizeof(uint32_t)]);
	};
	const auto name_param = [&](uint32_t i, int32_t k) {
		char* const name = player(k)->civ_formal_name(rules_state);
		engine::text_param_string(i, static_cast<const char*>(name), -1, -1);
	};
	// MP_ENTER_PASSWORD with its text field: the password given, or none.
	const auto enter_password = [&](civ3::game::Popup& popup) {
		name_param(1, screen_player());
		popup.text(::civ3::source_literals::str_mp_enter_password.ptr(), static_cast<int32_t>(none), nullptr, popup_flags_password);
		popup.add_text(label(0x38), false);
		popup.add_field(label(0x34), ::civ3::source_literals::str_none.ptr(), password_size);
		const int32_t r = popup.show();
		copy_string(player(screen_player())->password.ptr(), r == 0 ? popup.entered() : ::civ3::source_literals::str_none.ptr());
	};
	// The hotseat's password and the start of the person's turn; false where
	// it ended the game.
	const auto hotseat = [&]() -> bool {
		civ3::game::Popup popup(civ3::game::PopupKind::shared);
		ui.hide_main();
		ui.end_messages();
		char* const own = player(screen_player())->password.ptr();
		if (game->turn == 0 && same(own, ::civ3::source_literals::str_none.ptr())) {
			enter_password(popup);
		} else if (!same(own, ::civ3::source_literals::str_none.ptr())) {
			for (;;) {
				name_param(1, screen_player());
				popup.text(::civ3::source_literals::str_mp_retrieve_password.ptr(), static_cast<int32_t>(password_size), ::civ3::source_literals::str_none.ptr(), popup_flags_password);
				if (popup.show() != 0) {
					quit();
					return false;
				}
				if (same(popup.entered(), player(screen_player())->password.ptr())) break;
				if (same(popup.entered(), game->password.ptr())) {
					enter_password(popup);
					break;
				}
				popup.text(::civ3::source_literals::str_mp_invalid_password.ptr(), -1, nullptr, 0);
				popup.show();
			}
		}
		if (quitting(rules_state)) return false;
		const int32_t q = slot;
		hotseat_player = q;
		civ3::game::Popup phase(civ3::game::PopupKind::shared);
		civ3::engine::text_param_string(0, player(q)->custom_leader_name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_int(0, q);
		phase.text(::source_literals::str_movement_phase.ptr(), -1, nullptr, 0);
		phase.show();
		// The map at its capital, else at its first unit.
		IdList* cities = &rules_state.city_list;
		const int32_t capital = player(q)->capital;
		const auto center = [&](int32_t x, int32_t y) { ui.center_on(x, y, 0, false); };
		if (City* city = find_city(cities, capital)) {
			center(city->x, city->y);
		} else {
			IdList* units = &rules_state.unit_list;
			for (int32_t i = 0; i <= units->last; ++i) {
				Unit* u(static_cast<Unit*>(units->object(i)));
				if (u && u->owner == screen_player()) {
					center(u->x, u->y);
					break;
				}
			}
		}
		ui.show_turn_screens();
		// The AIs' greetings and proposals [guess], and the trade.
		for (int32_t r = 0; r < int32_t{Player::count}; ++r) {
			const auto ai = [&](int32_t id) { return in_game(id) && id != 0 && !human(id); };
			if (r != screen_player()) {
				if (ai(id_of(r)) && player(screen_player())->contact_waiting[r])
					player(screen_player())->ai_greet(rules_state, r);
				if (r != screen_player() && ai(id_of(r)) && player(screen_player())->deal_waiting[r])
					player(screen_player())->ai_propose(rules_state, r);
			}
			const int32_t id = id_of(r);
			if (id == 0 || !in_game(id) || r == screen_player()) continue;
			TripleList* theirs = &player(r)->hotseat_offers[screen_player()];
			TripleList* ours = &player(screen_player())->hotseat_offers[r];
			if (theirs->head || ours->head)
				ui.diplomacy(static_cast<int32_t>(none), 0, r, true, false, false, theirs, ours);
		}
		return true;
	};
	int32_t q;
	if (game->is_offline_mp) {
		q = hotseat_player;
	} else {
		game->human_players = civ3::bit(screen_player());
		q = 0;
	}
	slot = q;
	for (; slot < int32_t{Player::count}; slot = slot + 1) {
		if (quitting(rules_state)) break;
		q = slot;
		const int32_t id = id_of(q);
		if (!in_game(id) || !human(id)) continue;
		ui.set_screen_player(q);
		if (game->is_offline_mp && id != 0 && !hotseat()) break;
		if (game->is_offline_mp) {
			if (human(id_of(screen_player())) && (!loading() || game->is_pbem)) {
				player(screen_player())->do_production_phase(rules_state);
				civ3::engine::pump_messages();
			}
			if (game->is_offline_mp && human(id_of(screen_player())) && in_game(id_of(screen_player()))) {
				victory::check(rules_state, false);
				victory::hotseat_vote(rules_state, screen_player());
			}
		}
		if (!loading()) {
			player(screen_player())->begin_turn(rules_state);
			player(screen_player())->review_units(rules_state);
			player(screen_player())->begin_unit_turns(rules_state);
			save::autosave(rules_state);
		}
		civ3::game::the_interface().set_loading(false);
		ui.end_human_turn();
		if (!game->is_pbem || id_of(screen_player()) == 0) continue;
		// The next person's offer, round from the first where none follows.
		civ3::game::Popup popup(civ3::game::PopupKind::shared);
		const uint32_t bits = game->player_bits;
		int32_t next = slot + 1;
		bool wrapped = false;
		for (int32_t n = 0; n < int32_t{Player::count}; ++n) {
			const int32_t nid = id_of(next);
			if ((bits & civ3::bit(nid)) && human(nid)) break;
			if (++next == int32_t{Player::count}) {
				next = 0;
				wrapped = true;
			}
		}
		hotseat_player = next;
		name_param(0, next);
		popup.text(::source_literals::str_mp_pbem_question.ptr(), -1, nullptr, 0);
		const int32_t r = popup.show();
		if (r == 0) {
			if (wrapped) interturn(rules_state);
			save::save_game_dialog(rules_state);
			quit();
		} else if (r == 1) {
			ui.redraw_map();
		}
	}
	hotseat_player = 0;
}

// The popup on the stack's destructor as the game loop inlines it: its
// text's list's arena part's inlined.

// The game: a new game's (mode 0) main screen set up, a loaded one's start
// (0x521 for none); then the game started (game_start, with whether it was
// loaded), and while it ends back to the menu, again. Each start: the
// screens, the history, the map at the screen player's selected unit or
// start, and but after a person's interrupted turn (loading) the map's
// turn and reveal, the debug screen, the cursor, the units on water that
// the original moves into a transport, and in a hotseat game the master
// password (on a popup of its own), else the
// single game's start [guess]; the timer, and the turns: the people's
// (while loading), the turn between the players', and the victory's
// check, until the quit flag or a game's end. In a network game the
// network runs it [guess].
void game_loop(civ3::GameState& rules_state, int32_t mode) {
	uint8_t loaded{};
	civ3::game::Interface& ui = civ3::game::the_interface();
	// The master password's popup: one frame slot of the original's for
	// every game this loop starts, each popup built over what the last left.
	civ3::game::Popup popup(civ3::game::PopupKind::own_slot);
	Game* game = &rules_state.game;
	const auto loading = [] { return civ3::game::the_interface().loading(); };
	auto&& quit = rules_state.quit_game;
	auto&& back = civ3::net::net_globals::back_to_menu();
	if (mode == 0) ui.new_game();
	else if (mode == loaded_none) mode = 0;
	const auto prepare = [&] {
		quit = 0;
		back = 0;
		civ3::engine::flush_paint_messages();
		civ3::game::game_prepare_start(rules_state);
		civ3::engine::game_prepare_screens();
	};
	const auto start = [&] { return ui.front_end(loaded != 0) != 0; };
	prepare();
	loaded = mode != 0;
	bool done = false;
	done = start();
	while (!done) {
		ui.game_running();
		if (!civ3::net::is_multiplayer()) {
			ui.start_turns();
			ui.lay_out_advisor_map();
		}
		if (!loading()) rules_state.history.record_turn(rules_state);
		ui.history_book_start();
		if (!civ3::net::is_multiplayer()) {
			Map* map = &rules_state.scenario.map;
			const int32_t t = map->start_locations[ui.screen_player()] & 0xFFFF;
			const int32_t half = map->width >> 1;
			const int32_t y = civ3::checked_div(t, half, "game_loop");
			const int32_t x = (y & 1) + (t % half) * 2;
			ui.show_main_screen(static_cast<int32_t>(static_cast<uint32_t>(x) & 0xFFFF), static_cast<int32_t>(static_cast<uint32_t>(y) & 0xFFFF));
		}
		if (!loading()) {
			if (rules_state.scenario.sections_loaded[1] && !civ3::net::is_multiplayer())
				rules_state.scenario.map.place_scenario_things(rules_state);
			rules_state.scenario.map.reveal(rules_state, rules_state.scenario.game_setup.map_visible != 0);
			if (rules_state.scenario.game_setup.debug_mode && !civ3::net::is_multiplayer())
				ui.debug_start();
			ui.progress(1, nullptr);
			ui.end_busy();
			// The land units at sea into a transport, where one takes them.
			IdList* units = &rules_state.unit_list;
			for (int32_t i = 0; i <= units->last; ++i) {
				Unit* u(static_cast<Unit*>(units->object(i)));
				if (!u) continue;
				if (rules_state.scenario.unit_types[u->type].unit_class == biq::UnitType::sea) continue;
				Tile* t = map::tile_at(rules_state, u->x, u->y);
				if (!static_cast<uint8_t>(t->is_water())) continue;
				Unit* transport = u->select_transport(rules_state, u->x, u->y, false);
				if (transport) u->load(rules_state, transport);
			}
			if (!civ3::net::is_multiplayer()) {
				if (game->is_offline_mp) {
					popup.open();
					ui.pause_input();
					ui.hide_main();
					popup.text(::source_literals::str_mp_enter_admin_password.ptr(), -1, nullptr, popup_flags_password);
					const auto label = [&](uint32_t k) {
						return civ3::the_text_buffer().check_ptr(rules_state.text_labels[k / sizeof(uint32_t)]);
					};
					popup.add_text(label(0x38), false);
					popup.add_field(label(0x34), ::civ3::source_literals::str_none.ptr(), password_size);
					const bool cancelled = static_cast<uint32_t>(popup.show()) != 0;
					copy_string(game->password.ptr(), cancelled ? ::civ3::source_literals::str_none.ptr() : popup.entered());
					ui.resume_input();
					popup.end(civ3::game::PopupEnd::destruct);
				} else {
					game::game_start_single(rules_state);
				}
			}
		}
		ui.end_busy();
		ui.start_turn_timer();
		civ3::game::map_music_next_track(rules_state);
		if (civ3::net::is_multiplayer()) {
			the_mp_object().MpObject::run_game();
			if (civ3::net::is_multiplayer()) civ3::net::host_end();
		} else {
			while (!quit) {
				people_turns(rules_state);
				if (quit) break;
				if (loading()) continue;
				const int32_t ended = game->end_kind;
				interturn(rules_state);
				if (ended == -1 && game->end_kind != -1) {
					quit = 1;
					back = 1;
				} else if (victory::check(rules_state, false)) {
					break;
				}
				civ3::engine::pump_messages_idle();
			}
			civ3::game::deferred_deletions_flush(rules_state);
		}
		ui.leave_main();
		civ3::game::map_music_poll(rules_state);
		game::reset(rules_state);
		if (!back) break;
		prepare();
		done = start();
	}
	civ3::game::game_cleanup(rules_state);
	ui.pause_input();
}

} // namespace civ3::world

// The turns of each of the GAME's seven parts of the time scale count its
// time units a turn (unsigned, as the original compares them); those past
// the last count one each. In years the date's year is the start's plus
// them; in months and weeks, from the start's month or week, the year and
// the month or week of it. Another unit leaves the date. The original
// reads time units through two aliases of the same GAME array (0x009c4130).
void civ3::Date::set_turn(civ3::GameState& rules_state, int32_t turn) {
	Date* d = this;
	const uint32_t units = static_cast<uint32_t>(d->units_at_turn(rules_state, static_cast<uint32_t>(turn)));
	biq::GameSetup* setup = &rules_state.scenario.game_setup;
	const auto split = [&](int32_t start, int32_t per_year, int32_t& part) {
		const int32_t i = static_cast<int32_t>(units + static_cast<uint32_t>(start) - 1);
		d->year = static_cast<int32_t>(static_cast<uint32_t>(i / per_year) + static_cast<uint32_t>(setup->start_year));
		part = i % per_year;
	};
	switch (int32_t{d->unit}) {
	case Date::years: d->year = static_cast<int32_t>(units + static_cast<uint32_t>(setup->start_year)); break;
	case Date::months: split(setup->start_month, 12, d->month); break;
	case Date::weeks: split(setup->start_week, 52, d->week); break;
	default: break;
	}
}

// A game's start made ready (cdecl), where one is pending (start_pending):
// the input resumed, and the game's rules the new game's.
uint32_t civ3::game::game_prepare_start(civ3::GameState& rules_state) {
	the_interface().resume_input();
	return rules_state.game.flags = rules_state.new_game.rules;
}

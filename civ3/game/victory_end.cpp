// The game's end: its popup of the result and its screens' show, and the
// retirement that the Retire command ends a game with.

#include "civ3/crt/runtime.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/audio.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/window.h"
#include "civ3/game/audio.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/dates.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario.h"
#include "civ3/game/score.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/victory.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/net/layer.h"
#include "civ3/net/layer_globals.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/game/interface.h"
#include "civ3/game/state.h"

#include <string_view>

namespace {
namespace source_literals {

CIV3_STRING(str_end_game_loss, "END_GAME_LOSS");
CIV3_STRING(str_end_game_win, "END_GAME_WIN");
CIV3_STRING(str_time_taken_suffix, "_TT");
CIV3_STRING(str_turn_limit_suffix, "2");

} // namespace source_literals
} // namespace

namespace {
using civ3::Game;
using civ3::Player;
constexpr uint32_t none = 0xFFFFFFFFu;
constexpr int32_t player_count = int32_t{Player::count};
constexpr uint32_t prefs_credits_music = 0x8;
constexpr uint32_t debug_no_score = 0x4, debug_network_bits = 0xc;
constexpr int32_t victory_label[] = {0, 3, 4, 2, 1, 0, 3, 5, 6};
constexpr int32_t defeat_label[] = {1, 4, 5, 3, 2, 7, 0, 6, 8};
constexpr int32_t other_victory_label = 3, other_defeat_label = 0;
constexpr int32_t ms_per_second = 1000, sixty = 60;

int32_t units_at(civ3::GameState& rules_state, civ3::Date* date, int32_t turn) {
	return date->units_at_turn(rules_state, static_cast<uint32_t>(turn));
}

void add_bonus(civ3::GameState& rules_state, Game* game, civ3::Date* date, int32_t winner) {
	civ3::Float<float>& score = civ3::player(rules_state, winner)->score;
	const float before = score;
	const int32_t now = units_at(rules_state, date, game->turn);
	const int32_t limit = units_at(rules_state, date, game->turn_limit);
	score = static_cast<float>(
		static_cast<double>(static_cast<int32_t>(static_cast<uint32_t>(limit - now) * static_cast<uint32_t>(game->difficulty + 1))) +
		static_cast<double>(before));
}

void time_taken(civ3::GameState& rules_state, Game* game) {
	if (civ3::net::is_multiplayer() || game->is_offline_mp || rules_state.save_minor < 5) return;
	civ3::temp_append(::source_literals::str_time_taken_suffix.ptr());
	const uint32_t now = platform::timer::milliseconds();
	const uint32_t last = game->ticks_at_save;
	game->play_time += now > last ? now - last : now - last - 1;
	game->ticks_at_save = platform::timer::milliseconds();
	const int32_t seconds = static_cast<int32_t>(game->play_time) / ms_per_second;
	civ3::engine::text_param_int(0, seconds / sixty / sixty);
	civ3::engine::text_param_int(1, seconds / sixty % sixty);
	civ3::engine::text_param_int(2, seconds % sixty);
}

void show_end_popup(civ3::GameState& rules_state, Game* game, civ3::Date* date, civ3::game::Popup& form, int32_t kind, int32_t winner) {
	const bool won = winner == civ3::game::the_interface().screen_player() && kind != Game::end_retirement;
	if (kind != Game::end_retirement && kind != Game::end_score) add_bonus(rules_state, game, date, winner);
	const bool known = static_cast<uint32_t>(kind) < std::size(victory_label);
	civ3::temp_str()[0] = 0;
	if (won) {
		civ3::temp_append(::source_literals::str_end_game_win.ptr());
		if (kind == Game::end_score) civ3::temp_append(::source_literals::str_turn_limit_suffix.ptr());
		const int32_t k = known ? victory_label[kind] : other_victory_label;
		civ3::engine::text_param_string(0, civ3::labels::get(rules_state, civ3::labels::victories + 4 * static_cast<uint32_t>(k)), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_string(1, civ3::player(rules_state, winner)->leader_name(rules_state), static_cast<int32_t>(none), static_cast<int32_t>(none));
	} else {
		civ3::temp_append(::source_literals::str_end_game_loss.ptr());
		const int32_t k = known ? defeat_label[kind] : other_defeat_label;
		const bool humiliating = static_cast<int32_t>(civ3::crt::rand()) % 2 != 0;
		const uint32_t first = humiliating ? civ3::labels::humiliating_losses : civ3::labels::embarrassing_defeats;
		civ3::engine::text_param_string(0, civ3::labels::get(rules_state, first + 4 * static_cast<uint32_t>(k)), static_cast<int32_t>(none), static_cast<int32_t>(none));
	}
	time_taken(rules_state, game);
	form.text(civ3::temp_str().ptr(), static_cast<int32_t>(none), nullptr, 0);
	form.show();
}

void show_end_screens(civ3::GameState& rules_state, Game* game, int32_t kind, int32_t winner) {
	bool clear = rules_state.scenario.game_setup.debug_mode != 0;
	if (!clear) {
		if (civ3::net::is_multiplayer()) game->debug_bits &= ~debug_network_bits;
		clear = (game->debug_bits & debug_no_score) != 0;
	}
	if (clear) civ3::player(rules_state, civ3::game::the_interface().screen_player())->score = 0.0f;
	civ3::game::the_interface().end_screens(kind, winner);
}

void stop_map_music(civ3::GameState& rules_state) {
	if (civ3::SoundProxy* music = rules_state.map_music) music->stop();
}

} // namespace

namespace civ3::victory {

void end(civ3::GameState& rules_state, int32_t kind, int32_t winner) {
	Game* game = &rules_state.game;
	Date date_storage(rules_state);
	Date* date = &date_storage;
	uint8_t& running = the_mp_object().game_end_running;
	if (civ3::net::is_multiplayer()) {
		if (running) return;
		running = 1;
	}
	civ3::game::the_interface().close_popups(true);
	civ3::game::Popup form(civ3::game::PopupKind::shared);
	if (game->is_offline_mp && kind != Game::end_retirement && civ3::game::player_is_human(rules_state, civ3::player(rules_state, winner)->id) && winner != civ3::game::the_interface().screen_player())
		civ3::game::the_interface().set_screen_player(winner);
	const uint32_t counted = rules_state.history.players;
	if (counted & (counted - 1)) {
		civ3::game::the_interface().stop_turn_timer();
		stop_map_music(rules_state);
		if (rules_state.new_game.preferences & prefs_credits_music) rules_state.credits_music.wave_play();
		show_end_popup(rules_state, game, date, form, kind, winner);
		show_end_screens(rules_state, game, kind, winner);
	}
	if (civ3::net::is_multiplayer()) running = 0;
}

void retire(civ3::GameState& rules_state) {
	Game* game = &rules_state.game;
	auto&& back = civ3::net::net_globals::back_to_menu();
	auto&& quit = rules_state.quit_game;
	back = 1;
	quit = 1;
	if (game->is_offline_mp) {
		for (int32_t k = 1; k < player_count; ++k) {
			const int32_t id = civ3::player(rules_state, k)->id;
			if (k != civ3::game::the_interface().screen_player() && civ3::game::player_is_human(rules_state, id) && civ3::game::player_in_game(rules_state, id)) {
				quit = 0;
				back = 0;
			}
		}
	}
	int32_t winner = -1;
	double best = static_cast<double>(::civ3::source_literals::float_minus_1.get());
	for (int32_t k = player_count - 1; k >= 1; --k) {
		if (k > game->last_player) continue;
		const double s = static_cast<double>(civ3::player(rules_state, k)->score);
		if (!(best < s)) continue;
		best = s;
		winner = k;
	}
	civ3::game::the_interface().stop_turn_timer();
	stop_map_music(rules_state);
	const int32_t was = game->end_kind;
	game->end_kind = Game::end_retirement;
	game->winner = winner;
	if (was == Game::end_none) {
		if (civ3::net::is_multiplayer()) civ3::net::close();
		victory::end(rules_state, int32_t{Game::end_retirement}, winner);
	}
	if (quit == 0) {
		civ3::game::the_interface().set_turn_waiting(false);
		civ3::player(rules_state, civ3::game::the_interface().screen_player())->check_elimination(rules_state, -1, 0, true);
		game->end_kind = Game::end_none;
	}
}

} // namespace civ3::victory

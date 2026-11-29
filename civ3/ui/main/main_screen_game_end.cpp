// The main screen's end of a game (civ3/include/civ3/ui/main_screen.h): the
// Retire command's question, and the victory movies.

#include "civ3/engine/audio.h"
#include "civ3/engine/movies.h"
#include "civ3/engine/window.h"
#include "civ3/game/audio.h"
#include "civ3/game/install.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/victory.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/game/state.h"
#include "civ3/engine/state.h"
#include "civ3/ui/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_race_movie, "Art\\Movies\\race.bik");
CIV3_STRING(str_really_retire, "REALLYRETIRE");
CIV3_STRING(str_victory_movie_file, "Art\\Movies\\victory_movie.bik");

} // namespace source_literals
} // namespace

namespace civ3::ui {

// The screen is the main screen, which the retirement reaches through the
// rules' interface.
void main_screen_retire(MainScreen) {
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const civ3::GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	civ3::ui::construct_game_popup(popup);
	// Explicitly calls the base Popup slot despite GamePopup's override.
	using ScriptText = uint32_t(civ3::Popup, gaddr<const char>, gaddr<const char>, int32_t, uint32_t, uint32_t, uint32_t);
	const auto base_text = civ3::class_method<ScriptText>(CIV3_VTABLE(popup_vtable), civ3::Popup::text_slot);
	base_text(popup.popup(), civ3::script_path().ptr(), ::source_literals::str_really_retire.ptr(), -1, 0u, 0u, 0u);
	if (popup_show(popup.popup(), 0, 0) != 0) victory::retire();
	game_popup_destruct(popup);
}

void main_screen_victory_movie(MainScreen screen, uint8_t race) {
	MoviePlayer::Layout playback{};
	const MoviePlayer player = civ3::native_view<MoviePlayer>(playback);
	civ3::storage_t<char[0x104]> path_storage{};
	const Bytes path = civ3::bytes_of(civ3::local_view<char[0x104]>(path_storage));
	civ3::game::game_cleanup();
	civ3::engine::movie_player_construct(player);
	player.window() = civ3::the_jgl()->window_handle();
	civ3::install::min_install();
	const gaddr<const char> movie = race ? ::source_literals::str_race_movie.ptr() : ::source_literals::str_victory_movie_file.ptr();
	const gaddr<char> file = paths::scenario_resolve(the_scenario(), movie, false);
	path.strcpy(Bytes(file));
	const civ3::JglObject graphics = *civ3::the_jgl();
	const auto clear = [&](civ3::Form form) {
		civ3::engine::form_clear(form, 0x80000000u);
	};
	const auto fade = [&](uint32_t from, uint32_t to) {
		if (const civ3::SoundProxy music = *civ3::map_music()) music.as<civ3::SoundPlaylist>().fade(from, to, 0x7d0);
	};
	civ3::engine::pump_messages_idle();
	const civ3::Form form = screen.as<civ3::Form>();
	clear(form);
	form.window().present();
	fade(0, 0xffffffffu);
	civ3::engine::pump_messages_idle();
	const auto play = [&](int32_t x, int32_t y) {
		const gaddr<void> sound = civ3::engine::sound_wave_device_direct_sound(civ3::the_sound_wave_manager());
		civ3::engine::movie_player_play(player, path.ptr<const char>(), x, y, sound);
	};
	if (graphics.set_movie_mode(0x280, 0x1e0) == 0) {
		play(0, 0x3c);
		civ3::the_jgl()->restore_movie_mode();
	} else {
		const int32_t height = civ3::the_scenario().screen_height(), width = civ3::the_scenario().screen_width();
		play((width - 0x280) / 2, (height - 0x168) / 2);
	}
	fade(0xffffffffu, 0);
	clear(form);
	if (civ3::net::is_multiplayer()) clear(screen.turn_window());
	civ3::engine::pump_messages_idle();
	civ3::engine::movie_player_destruct(player);
}

} // namespace civ3::ui

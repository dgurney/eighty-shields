// The main screen at a game's start and in its turns
// (civ3/include/civ3/ui/main_screen.h): the intro movie, the debug mode's
// start, the screen's fonts and messages set up for the turns, and whether
// the screen player sees a unit, or a tile's units hide it.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/audio.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/movies.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/guest/override.h"
#include "civ3/net/multiplayer.h"

namespace {
namespace source_literals {

CIV3_STRING(str_intro_movie, "Art\\Movies\\CivComplete.bik");
CIV3_STRING(str_play_intro, "PlayIntro");

} // namespace source_literals
} // namespace

#include "civ3/game/biq/civilization.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"

#include <cstddef>


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }

} // namespace

void main_screen_new_game(rc::Cpu& c, MainScreen self) {
	if (mp_join_pending(c)) return;
	if (direct<prefs::read_int>(c, ::source_literals::str_play_intro.ptr().as<const char>(), 1, 0) != 1) return;
	// The movie's player and the movie's path in the frame, where the
	// original has them, which the callees take.
	constexpr uint32_t depth = 0x130;

	MoviePlayer::Layout playback{};
	const MoviePlayer movie = civ3::native_view<MoviePlayer>(c, playback);
	civ3::storage_t<char[0x110]> path_storage{};
	const gaddr<char> path = civ3::local_view<char[0x110]>(path_storage).ptr();
	const engine::WindowGraphics graphics = *engine::window_graphics(c);
	civ3::direct_at<civ3::engine::movie_player_construct>(c, depth, movie);
	movie.window() = graphics.window_handle_at(c, depth);
	const gaddr<char> source = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c),
		::source_literals::str_intro_movie.ptr(), false);
	Bytes(c, path).strcpy(Bytes(c, source));
	civ3::direct_at<civ3::engine::pump_messages_idle>(c, depth);
	direct_at<engine::form_clear>(c, depth, self.as<Form>(), 0x80000000u);
	// At 640 by 480 where the display takes the mode, else in the middle of
	// the screen.
	if (!graphics.switch_mode_at(c, depth, 0x280, 0x1e0)) {
		const civ3::gaddr<void> device = civ3::direct_at<civ3::engine::sound_wave_device_direct_sound>(c, depth,
			the_sound_wave_manager(c));
		direct_at<engine::movie_player_play>(c, depth, movie, path, 0, 0x3c, device);
		graphics.restore_mode_at(c, depth);
	} else {
		const int32_t height = civ3::the_scenario(c).screen_height(), width = civ3::the_scenario(c).screen_width();
		const civ3::gaddr<void> device = civ3::direct_at<civ3::engine::sound_wave_device_direct_sound>(c, depth,
			the_sound_wave_manager(c));
		direct_at<engine::movie_player_play>(c, depth, movie, path, (width - 0x280) / 2, (height - 0x168) / 2, device);
	}
	direct_at<engine::form_clear>(c, depth, self.as<Form>(), 0x80000000u);
	key_swallowed(c) = 0;
	civ3::direct_at<civ3::engine::movie_player_destruct>(c, depth, movie);
}

void main_screen_debug_start(rc::Cpu& c, MainScreen self) {
	// The debug mode's show-all bit (4) toggled, its copy (8) set to it,
	// neither in a network game.
	const Game game = the_game(c);
	game.debug_bits() ^= 4;
	if (multiplayer(c)) game.debug_bits() &= ~0xcu;
	if ((game.debug_bits() & 4) == 4)
		game.debug_bits() |= 8;
	else
		game.debug_bits() &= ~8u;
	civ3::direct<civ3::ui::request_redraw>(c);
	civ3::cast<Animator>(c, self.animator()).map_redraw() = 1;
	civ3::cast<::civ3::Window>(c, self.main_gui()).refresh(c);
	// The screen player's score and its civilization's names marked.
	const int32_t p = civ3::the_main_screen(c).screen_player();
	player(c, u32(p)).score() = 0;
	const auto civilization = [&] {
		return civ3::the_scenario(c).civilizations()[u32(player(c, u32(civ3::the_main_screen(c).screen_player())).race())];
	};
	const std::string_view debug = "DEBUG";
	civilization().name().set(debug);
	civilization().adjective().set(debug);
	civilization().noun().set(debug);
}

void main_screen_start_turns(rc::Cpu& c, MainScreen self) {
	direct<main_screen_scroll_to>(c, self, 0, 0, 0, uint8_t{0});
	self.city_font_size() = 0xa;
	self.map_font_size() = 0xc;
	self.city_font() = civ3::ui::font_get_at(c, 0, 0xa, 0, 0).ptr();
	self.map_font() = civ3::ui::font_get_at(c, 0, 0xc, 2, 0).ptr();
	// The map's messages: their font and white, RGB555's, with the flag
	// 0x80000000.
	for (uint32_t k = 0; k < 50; ++k) {
		const MapMessage m = self.map_messages()[k];
		const DrawingFont font = civ3::ui::font_get_at(c, 0, 0xa, 0, 0);
		m.flags() = 0x80000000;
		m.back_color() = -1;
		m.font() = font.ptr();
		m.color() = 0x80007fffu;
	}
}

uint8_t main_screen_watches_unit_at(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, Unit u) {
	// What the screen player sees of the tile: by its units, cities and
	// other means, and by air reconnaissance.
	const Tile t = direct<map::tile_at>(c, x, y);
	const uint32_t seen = t.visible()[0] | t.visible()[1] | t.visible()[2] | t.visible_by_recon();
	const uint32_t id = u32(player(c, u32(self.screen_player())).id());
	return (seen & 1u << (id & 31)) || u.owner() == self.screen_player();
}

uint8_t main_screen_hides_unit(rc::Cpu& c, MainScreen self, Unit u) {
	// The debug mode's show-all hides nothing outside a network game.
	if (!multiplayer(c)) {
		const Game game = the_game(c);
		if (multiplayer(c)) game.debug_bits() &= ~0xcu;
		if ((game.debug_bits() & 4) == 4) return 0;
	}
	const int32_t screen = self.screen_player();
	if (u.owner() == screen) return 0;
	if (player(c, u32(screen)).contact()[u32(u.owner())] >> 6 & 1) return 0;
	if (!direct<units::is_visible_to>(c, u, screen, true)) return 1;
	const Map map = the_map(c);
	if (u.x() < 0 || u.x() >= map.width() || u.y() < 0 || u.y() >= map.height()) return 1;
	if (direct<tile::has_city>(c, direct<map::tile_at>(c, u.x(), u.y()))) return 1;
	// One in no transport or army shows, and one in an army that is in none;
	// one in a transport, or in an army in one, does not.
	if (u.container() == -1) return 0;
	const Unit army = direct<units::containing_army>(c, u);
	if (army && army.container() == -1) return 0;
	return 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_new_game, civ3::ui::main_screen_new_game);
CIV3_ADAPTER(main_screen_debug_start, civ3::ui::main_screen_debug_start);
CIV3_ADAPTER(main_screen_start_turns, civ3::ui::main_screen_start_turns);
CIV3_ADAPTER(main_screen_watches_unit_at, civ3::ui::main_screen_watches_unit_at);
CIV3_ADAPTER(main_screen_hides_unit, civ3::ui::main_screen_hides_unit);

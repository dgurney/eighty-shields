// The main screen at a game's start and in its turns
// (civ3/include/civ3/ui/main_screen.h): the intro movie, the debug mode's
// start, the screen's fonts and messages set up for the turns, and whether
// the screen player sees a unit, or a tile's units hide it.

#include "civ3/game/biq/civilization.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"

#include <cstddef>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(movie_player_construct);
CIV3_HAND_WRITTEN(movie_player_play);
CIV3_HAND_WRITTEN(movie_player_destruct);
CIV3_HAND_WRITTEN(pump_messages_idle);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(sound_wave_device_direct_sound);
CIV3_HAND_WRITTEN(tile_set_unit);
CIV3_HAND_WRITTEN(request_redraw);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// jgl's slots that these call: its window (0x20), whether it draws in
// RGB 565 (0xb4), and the display's mode set to a size and back (0x6c, 0x70).
constexpr uint32_t jgl_hwnd = 0x20, jgl_is_rgb565 = 0xb4, jgl_set_mode = 0x6c, jgl_restore_mode = 0x70;

bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(call(c, civ3_is_multiplayer)) != 0; }

} // namespace

void main_screen_new_game(rc::Cpu& c, MainScreen self) {
	if (Field<uint8_t>(c.mem, globals::mp_join_pending)) return;
	if (direct<prefs::read_int>(c, gaddr<const char>(globals::str_play_intro), 1, 0) != 1) return;
	// The movie's player and the movie's path in the frame, where the
	// original has them, which the callees take.
	constexpr uint32_t depth = 0x130;
	const uint32_t movie = c.esp - 0x12c, path = c.esp - 0x110;
	const uint32_t jgl = rc::rd32(c.mem, globals::jgl);
	method_at(c, depth, civ3_movie_player_construct, movie);
	method_at(c, depth, civ3_tile_set_unit, movie, {virtual_at(c, depth, jgl, jgl_hwnd)});
	uint32_t from = direct_at<paths::scenario_resolve>(c, depth, the_scenario(c), gaddr<const char>(globals::str_intro_movie), false).addr;
	for (uint32_t to = path;; ++from, ++to) {
		const uint8_t b = rc::rd8(c.mem, from);
		rc::wr8(c.mem, to, b);
		if (!b) break;
	}
	call_at(c, depth, civ3_pump_messages_idle);
	virtual_at(c, depth, jgl, jgl_is_rgb565);
	method_at(c, depth, civ3_form_clear, self.addr, {0x80000000});
	// At 640 by 480 where the display takes the mode, else in the middle of
	// the screen.
	if (!virtual_at(c, depth, jgl, jgl_set_mode, {0x280, 0x1e0})) {
		const uint32_t device = method_at(c, depth, civ3_sound_wave_device_direct_sound, globals::sound_wave_manager);
		method_at(c, depth, civ3_movie_player_play, movie, {path, 0, 0x3c, device});
		virtual_at(c, depth, jgl, jgl_restore_mode);
	} else {
		const int32_t height = Field<int32_t>(c.mem, globals::screen_height), width = Field<int32_t>(c.mem, globals::screen_width);
		const uint32_t device = method_at(c, depth, civ3_sound_wave_device_direct_sound, globals::sound_wave_manager);
		method_at(c, depth, civ3_movie_player_play, movie, {path, u32((width - 0x280) / 2), u32((height - 0x168) / 2), device});
	}
	virtual_at(c, depth, jgl, jgl_is_rgb565);
	method_at(c, depth, civ3_form_clear, self.addr, {0x80000000});
	Field<uint8_t>(c.mem, globals::key_swallowed) = 0;
	method_at(c, depth, civ3_movie_player_destruct, movie);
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
	call(c, civ3_request_redraw);
	Animator(c, self.addr + MainScreen::animator_at).map_redraw() = 1;
	call_virtual(c, self.addr + MainScreen::main_gui_at, Window::refresh);
	// The screen player's score and its civilization's names marked.
	const int32_t p = Field<int32_t>(c.mem, globals::screen_player);
	rc::wr32(c.mem, player(c, u32(p)).addr + offsetof(PlayerLayout, score), 0);
	const auto civilization = [&] {
		return Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(player(c, u32(Field<int32_t>(c.mem, globals::screen_player))).race())];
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
	self.city_font() = static_cast<uint32_t>(call(c, civ3_font_get, {0xa, 0, 0}));
	self.map_font() = static_cast<uint32_t>(call(c, civ3_font_get, {0xc, 2, 0}));
	// The map's messages: their font and white, of 15 or 16 bits by the
	// display's, with the flag 0x80000000.
	const uint32_t jgl = rc::rd32(c.mem, globals::jgl);
	for (uint32_t k = 0; k < 50; ++k) {
		const MapMessage m = self.map_messages()[k];
		const uint32_t font = static_cast<uint32_t>(call(c, civ3_font_get, {0xa, 0, 0}));
		call_virtual(c, jgl, jgl_is_rgb565);
		m.flags() = 0x80000000;
		m.back_color() = -1;
		const uint32_t rgb565 = call_virtual(c, jgl, jgl_is_rgb565);
		m.font() = font;
		m.color() = rgb565 == 1 ? 0x8000ffffu : 0x80007fffu;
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

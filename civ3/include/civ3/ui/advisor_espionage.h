// The espionage screen: the civilizations the player has met, the missions
// and levels of its diplomats and spies, and the cities a mission can aim at.
// A form whose controls are drawn into a second surface too, each with its
// index as the colour, so that a click finds the control by that pixel.
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/guest/native.h"

namespace civ3::ui {

// The screen, by its offsets.
struct EspionageScreen {
	static constexpr uint32_t background = 0x574, ok_button = 0x5a0, close_button = 0xc74,
	    // Sprites of 0x2c bytes: three of a civilization's row, four of a
	    // city's row and four of a button (off, hover, on, plain); the
	    // embassy's and the spy's icons.
	    row_sprites = 0x1348, city_sprites = 0x13cc, button_sprites = 0x147c, plain_button = 0x1500,
	    embassy_icon = 0x152c, spy_icon = 0x1558,
	    first_row = 0x1584, first_city = 0x1588, rows_bar = 0x158c, cities_bar = 0x294c, civ_count = 0x3d0c, civs = 0x3d10,
	    // The city each row of the list shows, and how many the selected
	    // civilization has to show.
	    row_cities = 0x3d90, city_count = 0x3dc4, hit_surface = 0x3dc8,
	    // The control under the pointer: below 0x20 a civilization's row, 0x20
	    // a mission's, 0x29 a city's, 0x36 the diplomat's and the spy's, 0x38 a
	    // level's, then 0x3b and 0x3c for the two buttons.
	    hover = 0x4080, selected = 0x4084, target = 0x4088, mission = 0x408c, level = 0x4090, agent = 0x4094,
	    cursor_set = 0x4098, restart = 0x4099, chosen = 0x409c, open = 0x40a0;
};

// Opens the screen on the civilization row `row` (-1: the first one), unless
// a network game is in a deal, which the message log then tells.
void espionage_screen_open(rc::Cpu& c, uint32_t self, int32_t row);
// Sets the screen up for the civilization row `row` (-1: the first one), with
// its art and buttons, as it opens.
void espionage_screen_setup(rc::Cpu& c, uint32_t self, int32_t row);
// The screen drawn (slot 0x58). It opens anew if the civilization chosen has
// left the game, and closes if the player has.
void espionage_screen_draw(rc::Cpu& c, uint32_t self);
// A city's state in row `row` of the list for the mission chosen: 1 hovered, 2
// the target, 0 another, or 3 for none to choose.
int32_t espionage_screen_city_state(rc::Cpu& c, uint32_t self, City city, int32_t row);
// The screen's slot 0x8: closed, its art released if it was shown.
void espionage_screen_close(rc::Cpu& c, uint32_t self);
// A button's press (slot 0xd4): the OK's (0) or the close's (-1).
void espionage_screen_on_button(rc::Cpu& c, uint32_t self, int32_t id);
// A key (slot 0x8c): RETURN or ESC closes it.
int32_t espionage_screen_on_key(rc::Cpu& c, uint32_t self, int32_t unused, int32_t key);
// A scroll bar's new position (slot 0xe4).
void espionage_screen_scrolled(rc::Cpu& c, uint32_t self, int32_t bar, int32_t position);
// The wheel (slot 0x64), over either list.
void espionage_screen_on_wheel(rc::Cpu& c, uint32_t self, int32_t delta, int32_t x, int32_t y);
// The pointer moved (slot 0x6c).
void espionage_screen_on_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);
// The right button (slot 0x80): the Civilopedia's missions or civilization.
void espionage_screen_on_right(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);
// The left button (slot 0x74): chooses what it hits; the go button starts the
// mission, and the screen opens anew.
void espionage_screen_on_left(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);
// Whether a building of `flags` (its small_wonder_flags) needs no tech or one
// the player knows.
bool player_knows_building_with_flags(rc::Cpu& c, Player self, uint32_t flags);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_open, espionage_screen_open);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_setup, espionage_screen_setup);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_draw, espionage_screen_draw);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_city_state, espionage_screen_city_state);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_close, espionage_screen_close);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_on_button, espionage_screen_on_button);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_on_key, espionage_screen_on_key);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_scrolled, espionage_screen_scrolled);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_on_wheel, espionage_screen_on_wheel);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_on_move, espionage_screen_on_move);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_on_right, espionage_screen_on_right);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_on_left, espionage_screen_on_left);
CIV3_NATIVE(thiscall, civ3::ui::player_knows_building_with_flags, player_knows_building_with_flags);

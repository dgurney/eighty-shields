// The espionage screen: the civilizations the player has met, the missions
// and levels of its diplomats and spies, and the cities a mission can aim at.
// A form whose controls are drawn into a second surface too, each with its
// index as the colour, so that a click finds the control by that pixel.
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3::ui {

struct EspionageState;
EspionageState espionage_screen_delete(rc::Cpu& c, EspionageState self, uint32_t flags);
EspionageState espionage_screen_base_delete(rc::Cpu& c, Surface surface, uint32_t flags);
uint32_t window_scroll_notice(rc::Cpu& c, Window self, uint32_t bar, uint32_t position);

// Offsets also shared with the multiplayer receive path.
struct EspionageScreen {
	static constexpr uint32_t selected = 0x4084, restart = 0x4099, open = 0x40a0;
};

// The screen's form, art, input and list state. The two scroll positions are also
// addressed as a pair by the scroll notice.
struct EspionageStateLayout {
	static constexpr bool partial = true;
	embed<Form> form;
	embed<Sprite> background;
	embed<Button> ok_button;
	embed<Button> close_button;
	embed<Sprite> row_sprites[3];
	embed<Sprite> city_sprites[4];
	// Off, hover, on, and plain, in that order.
	embed<Sprite> button_sprites[4];
	embed<Sprite> intelligence_icons[2];
	int32_t first_shown[2];
	embed<ScrollBar> bars[2];
	int32_t civ_count;
	int32_t civs[32];
	int32_t row_cities[13];
	int32_t city_count;
	embed<Surface> hit_surface;
	int32_t hover;
	int32_t selected;
	int32_t target;
	int32_t mission;
	int32_t level;
	int32_t agent;
	uint8_t cursor_set;
	uint8_t restart;
	uint8_t before_chosen[0x2];
	int32_t chosen;
	uint8_t open;
};
static_assert(offsetof(EspionageStateLayout, form) == 0x0);
static_assert(offsetof(EspionageStateLayout, background) == 0x574);
static_assert(offsetof(EspionageStateLayout, ok_button) == 0x5a0);
static_assert(offsetof(EspionageStateLayout, close_button) == 0xc74);
static_assert(offsetof(EspionageStateLayout, row_sprites) == 0x1348);
static_assert(offsetof(EspionageStateLayout, city_sprites) == 0x13cc);
static_assert(offsetof(EspionageStateLayout, button_sprites) == 0x147c);
static_assert(offsetof(EspionageStateLayout, intelligence_icons) == 0x152c);
static_assert(offsetof(EspionageStateLayout, first_shown) == 0x1584);
static_assert(offsetof(EspionageStateLayout, bars) == 0x158c);
static_assert(offsetof(EspionageStateLayout, civ_count) == 0x3d0c);
static_assert(offsetof(EspionageStateLayout, civs) == 0x3d10);
static_assert(offsetof(EspionageStateLayout, row_cities) == 0x3d90);
static_assert(offsetof(EspionageStateLayout, city_count) == 0x3dc4);
static_assert(offsetof(EspionageStateLayout, hit_surface) == 0x3dc8);
static_assert(offsetof(EspionageStateLayout, hover) == 0x4080);
static_assert(offsetof(EspionageStateLayout, selected) == EspionageScreen::selected);
static_assert(offsetof(EspionageStateLayout, target) == 0x4088);
static_assert(offsetof(EspionageStateLayout, mission) == 0x408c);
static_assert(offsetof(EspionageStateLayout, level) == 0x4090);
static_assert(offsetof(EspionageStateLayout, agent) == 0x4094);
static_assert(offsetof(EspionageStateLayout, cursor_set) == 0x4098);
static_assert(offsetof(EspionageStateLayout, restart) == EspionageScreen::restart);
static_assert(offsetof(EspionageStateLayout, chosen) == 0x409c);
static_assert(offsetof(EspionageStateLayout, open) == EspionageScreen::open);

struct EspionageState : View<EspionageState, EspionageStateLayout> {
	using View::View;
	CIV3_FIELDS(form, background, ok_button, close_button, row_sprites, city_sprites, button_sprites,
	            intelligence_icons, first_shown, bars, civ_count, civs, row_cities, city_count,
	            hit_surface, hover, selected, target, mission, level, agent, cursor_set, restart, chosen, open)

	Sprite plain_button() const { return button_sprites()[3]; }
	Sprite embassy_icon() const { return intelligence_icons()[0]; }
	Sprite spy_icon() const { return intelligence_icons()[1]; }
};

// Opens the screen on the civilization row `row` (-1: the first one), unless
// a network game is in a deal, which the message log then tells.
void espionage_screen_open(rc::Cpu& c, EspionageState self, int32_t row);
// Sets the screen up for the civilization row `row` (-1: the first one), with
// its art and buttons, as it opens.
void espionage_screen_setup(rc::Cpu& c, EspionageState self, int32_t row);
// The screen drawn (slot 0x58). It opens anew if the civilization chosen has
// left the game, and closes if the player has.
void espionage_screen_draw(rc::Cpu& c, EspionageState self);
// A city's state in row `row` of the list for the mission chosen: 1 hovered, 2
// the target, 0 another, or 3 for none to choose.
int32_t espionage_screen_city_state(rc::Cpu& c, EspionageState self, City city, int32_t row);
// The screen's slot 0x8: closed, its art released if it was shown.
void espionage_screen_close(rc::Cpu& c, EspionageState self);
// A button's press (slot 0xd4): the OK's (0) or the close's (-1).
void espionage_screen_on_button(rc::Cpu& c, EspionageState self, int32_t id);
// A key (slot 0x8c): RETURN or ESC closes it.
int32_t espionage_screen_on_key(rc::Cpu& c, EspionageState self, int32_t unused, int32_t key);
// A scroll bar's new position (slot 0xe4).
void espionage_screen_scrolled(rc::Cpu& c, EspionageState self, int32_t bar, int32_t position);
// The wheel (slot 0x64), over either list.
void espionage_screen_on_wheel(rc::Cpu& c, EspionageState self, int32_t delta, int32_t x, int32_t y);
// The pointer moved (slot 0x6c).
void espionage_screen_on_move(rc::Cpu& c, EspionageState self, int32_t x, int32_t y);
// The right button (slot 0x80): the Civilopedia's missions or civilization.
void espionage_screen_on_right(rc::Cpu& c, EspionageState self, int32_t x, int32_t y);
// The left button (slot 0x74): chooses what it hits; the go button starts the
// mission, and the screen opens anew.
void espionage_screen_on_left(rc::Cpu& c, EspionageState self, int32_t x, int32_t y);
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

CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_delete, espionage_screen_delete);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_base_delete, espionage_screen_base_delete);
CIV3_NATIVE(thiscall, civ3::ui::window_scroll_notice, window_scroll_notice);

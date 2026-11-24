// The advisors' form (the global advisors): the window that holds the six
// advisors' screens and the tabs that choose among them.
#pragma once

#include "civ3/engine/audio.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/map_view.h"

namespace civ3 {

struct AdvisorsFormLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	uint32_t screens[8];               // 0x0574, by index, six and two empty places
	char tab_names[7][0x104];          // 0x0594, the tabs' names, and the word after them
	char mood_names[4][0x104];         // 0x0cb0, the advisors' moods (#ADVISOR_MOODS), which a script line's condition may name
	char tip[0x104];                   // 0x10c0, the hovered tab's tooltip
	char loaded_backgrounds[10][0x104]; // 0x11c4, the ten backgrounds' last-loaded paths
	char loaded_pictures[6][0x104];    // 0x1bec, the six advisors' pictures' last-loaded paths
	char loaded_tabs[0x104];           // 0x2204, the tabs' last-loaded path
	char loaded_close[0x104];          // 0x2308, the close button's last-loaded path
	char loaded_labels[0x104];         // 0x240c, the labels' last-loaded path
	int32_t current;                   // 0x2510, the screen shown
	int32_t hovered;                   // 0x2514, the tab under the mouse, or -1
	int32_t mood;                      // 0x2518, of the advisor's picture [guess]
	int32_t key_after;                 // 0x251c, a key to send on after it closes
	uint32_t plain_font;               // 0x2520, of size 10, from its start-up
	uint32_t bold_font;                // 0x2524
	// Its place on the screen, 1024 by 768 in the screen's middle, which its
	// screens take as theirs.
	int32_t area_left;                 // 0x2528
	int32_t area_top;                  // 0x252c
	int32_t area_right;                // 0x2530
	int32_t area_bottom;               // 0x2534
	embed<Sprite> background_sprites[10]; // 0x2538
	embed<Sprite> tab_sprites[6][3];    // 0x26f0, plain, hovered and selected
	embed<Sprite> close_pictures[3];  // 0x2a08
	embed<Button> dismiss_button;     // 0x2a8c
	embed<Sprite> advisor_pictures[96]; // 0x3160, by advisor, era and mood
	embed<MapView> advisor_map;        // 0x41e0
};
static_assert(offsetof(AdvisorsFormLayout, screens) == 0x574);
static_assert(offsetof(AdvisorsFormLayout, tab_names) == 0x594);
static_assert(offsetof(AdvisorsFormLayout, mood_names) == 0x0cb0);
static_assert(offsetof(AdvisorsFormLayout, tip) == 0x10c0);
static_assert(offsetof(AdvisorsFormLayout, loaded_backgrounds) == 0x11c4);
static_assert(offsetof(AdvisorsFormLayout, loaded_pictures) == 0x1bec);
static_assert(offsetof(AdvisorsFormLayout, loaded_tabs) == 0x2204);
static_assert(offsetof(AdvisorsFormLayout, loaded_close) == 0x2308);
static_assert(offsetof(AdvisorsFormLayout, loaded_labels) == 0x240c);
static_assert(offsetof(AdvisorsFormLayout, current) == 0x2510);
static_assert(offsetof(AdvisorsFormLayout, key_after) == 0x251c);
static_assert(offsetof(AdvisorsFormLayout, plain_font) == 0x2520);
static_assert(offsetof(AdvisorsFormLayout, bold_font) == 0x2524);
static_assert(offsetof(AdvisorsFormLayout, area_left) == 0x2528);
static_assert(offsetof(AdvisorsFormLayout, area_bottom) == 0x2534);
static_assert(offsetof(AdvisorsFormLayout, background_sprites) == 0x2538);
static_assert(offsetof(AdvisorsFormLayout, tab_sprites) == 0x26f0);
static_assert(offsetof(AdvisorsFormLayout, close_pictures) == 0x2a08);
static_assert(offsetof(AdvisorsFormLayout, dismiss_button) == 0x2a8c);
static_assert(offsetof(AdvisorsFormLayout, advisor_pictures) == 0x3160);
static_assert(offsetof(AdvisorsFormLayout, advisor_map) == 0x41e0);

struct AdvisorsForm : View<AdvisorsForm, AdvisorsFormLayout> {
	using View::View;
	CIV3_FIELDS(form, screens, tab_names, mood_names, tip, loaded_backgrounds, loaded_pictures, loaded_tabs, loaded_close,
	            loaded_labels, current, hovered, mood, key_after, plain_font, bold_font, area_left, area_top, area_right,
	            area_bottom, background_sprites, tab_sprites, close_pictures, dismiss_button, advisor_pictures, advisor_map)

	// Its sprites, 0x2c bytes each: its ten backgrounds (the last the word
	// box's), a tab's three (plain, hovered, shown) and the advisors'
	// pictures, by advisor, era and mood.
	static constexpr uint32_t backgrounds = 0x2538, word_box_sprite = 0x26c4, tabs = 0x26f0, pictures = 0x3160;
	static constexpr uint32_t sprite_size = 0x2c;
	// Its other members, as its destructor ends them.
	static constexpr uint32_t close_sprites = 0x2a08, close_button = 0x2a8c, map_view = 0x41e0;
	// A screen's slots: whether it may close, whether it shows itself when
	// chosen, a poll, a key, the mouse's, and one the form passes on.
	static constexpr uint32_t can_close = 0x178, shows_itself = 0x17c, poll = 0x118, key = 0x8c;
	static constexpr uint32_t mouse_move = 0x6c, mouse_down = 0x74, mouse_up = 0x80, passed_on = 0x64;
	// A screen's slot that makes it anew (advisor_reset's, Advisor's 0x184),
	// which the form's start-up calls once it has given it its place.
	static constexpr uint32_t screen_made = 0x184;
	// A screen's slot that loads its own art, after the form's
	// (ui::advisors_load_all).
	static constexpr uint32_t load_art = 0x188;
	// The art's paths that the form read last, of 0x104 bytes each, which it
	// reads again only where they change (civ3/ui/scenario_art.cpp): the ten
	// backgrounds', the six advisors' pictures', the science advisor's
	// industrial background's, the tabs', the close button's and the labels'
	// (Text\labels.txt's ADVISORS, the tabs' names, and ADVISOR_MOODS, four
	// lines at `moods`); and the industrial background's sprite.
	static constexpr uint32_t background_paths = 0x11c4, picture_paths = 0x1bec, industrial_path = 0x18e0,
	                          tabs_path = 0x2204, close_path = 0x2308, labels_path = 0x240c, moods = 0xcb0,
	                          industrial_background = 0x266c;
};

CIV3_GLOBAL(the_advisors, advisors, AdvisorsForm);

CIV3_GLOBAL(science_advisor_page, science_advisor_page, uint32_t);
CIV3_GLOBAL(advisors_close_sound, advisors_close_sound, SoundProxy);

namespace ui {

// The screen shown refreshed, and shown if it asks to be; the science
// advisor's (5) refreshed once more through its own slot.
void advisors_refresh(rc::Cpu& c, AdvisorsForm self);

// Whether the screen shown agrees to close; it is closed if so, and the
// map told to redraw (the global map_redraw).
bool advisors_can_close(rc::Cpu& c, AdvisorsForm self);

// A poll of the window (slot 0x118): the network's, then the screen's,
// but for screen 6, which has none.
int32_t advisors_poll(rc::Cpu& c, AdvisorsForm self);

// A key (slot 0x8c): the screen's first; Return and Escape close the form,
// F1 to F6 choose a tab, F7 to F11 close it and leave the key to be sent on
// to the main screen. Always 1.
int32_t advisors_key(rc::Cpu& c, AdvisorsForm self, int32_t character, int32_t key);

// The mouse (slots 0x74, 0x6c and 0x80): a left release chooses the tab under it,
// a move lights it, and each goes on to the screen, in its coordinates.
void advisors_left_up(rc::Cpu& c, AdvisorsForm self, int32_t x, int32_t y);
void advisors_mouse_move(rc::Cpu& c, AdvisorsForm self, int32_t x, int32_t y);
void advisors_right_up(rc::Cpu& c, AdvisorsForm self, int32_t x, int32_t y);

// The tab under the mouse lit with its tooltip, the last one put back.
// Whether there is one.
bool advisors_hover_tabs(rc::Cpu& c, AdvisorsForm self, int32_t x, int32_t y);

// The form drawn (slot 0x58): the background of the screen, the advisor's
// picture, the tabs and the screen.
void advisors_draw(rc::Cpu& c, AdvisorsForm self);

// The form's button (slot 0xd4): its first closes the form.
void advisors_button(rc::Cpu& c, AdvisorsForm self, int32_t id);

// Slot 0x64, for a screen that is shown.
void advisors_pass_on(rc::Cpu& c, AdvisorsForm self, uint32_t a, uint32_t b, uint32_t d);

// Its close (slot 8), where the screen agrees.
void advisors_close(rc::Cpu& c, AdvisorsForm self);

// The advisor `which` chosen, and the form opened, run till it closes where
// it is not shown; a key left for the main screen then posted to it.
void advisors_open(rc::Cpu& c, AdvisorsForm self, int32_t which);

// Its constructor, destructor, deleting destructor (slot 0) and that one's
// thunk for the form's surface.
AdvisorsForm advisors_construct(rc::Cpu& c, AdvisorsForm self);
void advisors_destruct(rc::Cpu& c, AdvisorsForm self);
AdvisorsForm advisors_delete(rc::Cpu& c, AdvisorsForm self, uint32_t flags);
AdvisorsForm advisors_surface_delete(rc::Cpu& c, uint32_t surface, uint32_t flags);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::advisors_refresh, advisors_refresh);
CIV3_NATIVE(thiscall, civ3::ui::advisors_can_close, advisors_can_close);
CIV3_NATIVE(thiscall, civ3::ui::advisors_poll, advisors_poll);
CIV3_NATIVE(thiscall, civ3::ui::advisors_key, advisors_key);
CIV3_NATIVE(thiscall, civ3::ui::advisors_left_up, advisors_left_up);
CIV3_NATIVE(thiscall, civ3::ui::advisors_mouse_move, advisors_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::advisors_right_up, advisors_right_up);
CIV3_NATIVE(thiscall, civ3::ui::advisors_hover_tabs, advisors_hover_tabs);
CIV3_NATIVE(thiscall, civ3::ui::advisors_draw, advisors_draw);
CIV3_NATIVE(thiscall, civ3::ui::advisors_button, advisors_button);
CIV3_NATIVE(thiscall, civ3::ui::advisors_pass_on, advisors_pass_on);
CIV3_NATIVE(thiscall, civ3::ui::advisors_close, advisors_close);
CIV3_NATIVE(thiscall, civ3::ui::advisors_open, advisors_open);
CIV3_NATIVE(thiscall, civ3::ui::advisors_construct, advisors_construct);
CIV3_NATIVE(thiscall, civ3::ui::advisors_destruct, advisors_destruct);
CIV3_NATIVE(thiscall, civ3::ui::advisors_delete, advisors_delete);
CIV3_NATIVE(thiscall, civ3::ui::advisors_surface_delete, advisors_surface_delete);

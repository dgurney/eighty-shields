// The city screen (C3X's City_Form): the form, the global object city_form,
// that shows a city, its tiles, citizens, production and improvements.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/game/city.h"
#include "civ3/native.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/view.h"

namespace civ3 {

// The screen, as far as its hand-written methods read it.
struct CityFormLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x0000
	uint8_t pad0[0x574 - 0x4];
	// The paths of the pictures of `City Screen` and of Text\labels.txt
	// (the 18th) as it read them last, whose art it reads anew where the
	// scenario resolves another (C3X's City_Screen_FileNames): the second
	// the background's.
	char paths[20][0x104];             // 0x0574
	uint8_t unknown_19c4;              // 0x19c4, set at the end of its start-up
	uint8_t pad0a[0x19cd - 0x19c5];
	uint8_t open;                      // 0x19cd, set while it shows a city
	uint8_t unknown_19ce;              // 0x19ce
	uint8_t unknown_19cf;              // 0x19cf, cleared as it opens
	int32_t unknown_19d0;              // 0x19d0, cleared as it opens
	// -1 from its start-up [guess: C3X's eras and culture groups whose art
	// it read].
	int32_t unknown_19d4[4];           // 0x19d4
	int32_t opener;                    // 0x19e4, the opener's second argument [guess: what opened it]
	int32_t unknown_19e8;              // 0x19e8, cleared as it opens
	uint32_t city;                     // 0x19ec, the city it shows
	uint8_t pad1[0x5764 - 0x19f0];
	embed<Sprite> background;          // 0x5764, cut from City Screen\background.pcx
	uint8_t pad1b[0x5d8c - 0x5790];
	// Sprites (0x2c bytes each, their width at 0x18 and height at 0x1c):
	// a food of the surplus and a food eaten.
	uint8_t surplus_icon[0x2c];        // 0x5d8c
	uint8_t eaten_icon[0x2c];          // 0x5db8
	uint8_t pad2[0x64f0 - 0x5de4];
	embed<Sprite> unknown_64f0;        // 0x64f0, drawn into the production queue's window by its start-up
	uint8_t pad2b[0x66bc - 0x651c];
	// The boxes (left, top, right, bottom) of its parts, which its start-up
	// places around the screen's middle: the citizens', two more, the food
	// surplus's and the food eaten's, seven from the model one
	// (CityForm::model_box_at) on, and ten from 0x681c, of which the third
	// is a panel's (panel_box_at) and the fourth the production list's
	// (list_box_at).
	int32_t citizens_box[4];           // 0x66bc
	int32_t boxes_66cc[2][4];          // 0x66cc
	int32_t surplus_box[4];            // 0x66ec
	int32_t eaten_box[4];              // 0x66fc
	int32_t boxes_670c[7][4];          // 0x670c
	uint8_t pad3[0x681c - 0x677c];
	int32_t boxes_681c[10][4];         // 0x681c
	embed<ScrollBar> units_scroll_bar; // 0x68bc, of the units in the city
	uint8_t pad4[0x9134 - 0x7c7c];
	embed<Form> queue_window;          // 0x9134, the production queue's
	uint8_t pad5[0x96ac - 0x96a8];
	int32_t unknown_96ac;              // 0x96ac, cleared as it opens
	uint8_t pad6[0x96bc - 0x96b0];
	int32_t hover_row;                 // 0x96bc, the unit's row of the production list the mouse was over, or -1
	uint8_t pad7[0x96c4 - 0x96c0];
	uint8_t cursor_set;                // 0x96c4
};
static_assert(offsetof(CityFormLayout, paths) == 0x574);
static_assert(offsetof(CityFormLayout, unknown_19c4) == 0x19c4);
static_assert(offsetof(CityFormLayout, open) == 0x19cd);
static_assert(offsetof(CityFormLayout, unknown_19d0) == 0x19d0);
static_assert(offsetof(CityFormLayout, unknown_19d4) == 0x19d4);
static_assert(offsetof(CityFormLayout, opener) == 0x19e4);
static_assert(offsetof(CityFormLayout, city) == 0x19ec);
static_assert(offsetof(CityFormLayout, background) == 0x5764);
static_assert(offsetof(CityFormLayout, surplus_icon) == 0x5d8c);
static_assert(offsetof(CityFormLayout, eaten_icon) == 0x5db8);
static_assert(offsetof(CityFormLayout, unknown_64f0) == 0x64f0);
static_assert(offsetof(CityFormLayout, citizens_box) == 0x66bc);
static_assert(offsetof(CityFormLayout, boxes_66cc) == 0x66cc);
static_assert(offsetof(CityFormLayout, surplus_box) == 0x66ec);
static_assert(offsetof(CityFormLayout, eaten_box) == 0x66fc);
static_assert(offsetof(CityFormLayout, boxes_670c) == 0x670c);
static_assert(offsetof(CityFormLayout, boxes_681c) == 0x681c);
static_assert(offsetof(CityFormLayout, units_scroll_bar) == 0x68bc);
static_assert(offsetof(CityFormLayout, queue_window) == 0x9134);
static_assert(offsetof(CityFormLayout, unknown_96ac) == 0x96ac);
static_assert(offsetof(CityFormLayout, hover_row) == 0x96bc);
static_assert(offsetof(CityFormLayout, cursor_set) == 0x96c4);

struct CityForm : View<CityForm, CityFormLayout> {
	using View::View;
	CIV3_FIELDS(vtable, paths, unknown_19c4, open, unknown_19ce, unknown_19cf, unknown_19d0, unknown_19d4, opener, unknown_19e8,
	            city, background, surplus_icon, eaten_icon, unknown_64f0, citizens_box, boxes_66cc, surplus_box, eaten_box,
	            boxes_670c, boxes_681c, units_scroll_bar, queue_window, unknown_96ac, hover_row, cursor_set)

	// Its texts of the production's turns (0x9878, pointers): before the
	// count, and after it for one turn and for more.
	static constexpr uint32_t turns_text_at = 0x9878, turn_text_at = 0x987c, turns_after_text_at = 0x9880;
	// Its production list (0x7c7c), which the refresh fills anew, and the
	// unit's animation it shows while it builds a unit (0x96c8).
	static constexpr uint32_t production_list_at = 0x7c7c, unit_animation_at = 0x96c8;
	// The vtable's slots (the window's): its show (0x4, with 0), the layout
	// of its parts (0x128), its modal loop (0x110, with three 0s) and its
	// refresh (0x124).
	static constexpr uint32_t show_slot = 0x4, redraw_slot = 0x124, arrange_slot = 0x128, modal_slot = 0x110;
	// A dword cleared as it opens (0x96ac); the draft button (0x42e8, its
	// vtable's 4 enables it with 0 and 8 disables it [guess]); the box of
	// its citizens (0x66bc).
	static constexpr uint32_t unknown_96ac_at = 0x96ac, draft_button_at = 0x42e8, citizens_box_at = 0x66bc;
	// The production queue's box (0x8368, a virtual base's: its vbtable's 4
	// gives its window, 8 its list's fields: the count at 0x8438 and the
	// selected row at 0x8458 past it), the queue's window (0x9134), and the
	// size of the citizens' panel (0x577c, 0x5780).
	// The mouse's: the region of the screen it is over (0x96c0, -1 for
	// none), the cursor set (0x96c4), a unit's tip shown (0x96b4), the
	// citizens' redraw due (0x96b5), the citizen it was over (0x96b8), the
	// unit's row of the production list it was over (0x96bc), the tip's
	// [guess] (0x99d8); the screen's map of regions (0xbc) and the boxes of
	// the production list (0x684c), of a panel (0x683c) and a model of
	// another (0x670c).
	static constexpr uint32_t hover_at = 0x96c0, cursor_set_at = 0x96c4, tip_shown_at = 0x96b4,
	                          citizens_due_at = 0x96b5, hover_citizen_at = 0x96b8, hover_row_at = 0x96bc,
	                          tip_at = 0x99d8, regions_at = 0xbc, list_box_at = 0x684c, panel_box_at = 0x683c,
	                          model_box_at = 0x670c;
	static constexpr uint32_t queue_box_at = 0x8368, queue_count_at = 0x8438, queue_selected_at = 0x8458,
	                          queue_window_at = 0x9134, citizens_size_at = 0x577c;
};

namespace ui {

// The screen redrawn (0x0041c0b0): its production list filled
// anew and, where the city builds a unit, the unit's animation of its
// owner's era loaded.
void city_form_refresh(rc::Cpu& c, CityForm self);

// The yields of the city's tiles drawn on the map of the screen
// (0x00420c40, C3X's City_Form_draw_yields_on_worked_tiles):
// of each of the 21 tiles around it on the map that its owner has explored
// and that is in its owner's territory, those of its area by the map's
// yields' drawing, those of another city's area marked.
void city_form_draw_yields(rc::Cpu& c, CityForm self);

// The border of the city's area on the map of the screen (0x00420f20,
// C3X's City_Form_draw_border_around_workable_tiles): of each
// of the 21 tiles around it on the map in its owner's territory, a white
// line toward each diagonal neighbour on the map that the city does not
// control (one off its 21 tiles, or one that controls_tile denies).
void city_form_draw_border(rc::Cpu& c, CityForm self);

// The food's icons (0x004229f0, C3X's
// City_Form_draw_food_income_icons): a food for each the city eats, from
// the left of its box, and one for each of its surplus, from the right of
// the surplus's box, each centred on its box's height and squeezed
// together where they would overflow the box.
void city_form_draw_food(rc::Cpu& c, CityForm self);

// An improvement's row of the screen's list of them (0x00421240,
// C3X's draw_improv_icons_on_city_screen), the list's callback
// that draws an item (cdecl; `unused` is not read): where the screen is
// shown, its icon at (x, y), then four groups of small icons, each a
// quarter of what the list's width leaves beside the icon and squeezed to
// fit it: the gold it costs the shown city a turn, its tourism [guess]
// (from where the first group ended), the culture it earns its owner, and,
// for a building of characteristic 4 that its owner's government allows
// and that is not obsolete, its happy faces, doubled by a wonder.
void city_form_draw_improvement_icons(rc::Cpu& c, uint32_t list, int32_t building, uint32_t unused, int32_t x,
                                      int32_t y);

// The production's two lines (0x0041b4c0, C3X's
// City_Form_print_production_info) into `out` (two of 0x100 bytes): what
// the city builds, its name (asking its owner the cost of it first), and
// the turns it takes, with the screen's texts around the count. The
// callers pass the line's size, 0x100, which it does not read.
void city_form_print_production(rc::Cpu& c, CityForm self, gaddr<char> out, uint32_t size);

// The screen opened on a city (0x004216a0, C3X's
// City_Form_open), unless it shows one already: the main screen's state
// kept (the message log's and two other windows' being shown, the zoom),
// the zoom out of the map and the advisors closed, the map centred two
// tiles above the city, the draft button enabled where the city can draft
// and it is the screen player's (or any outside a network game with the
// debug bits' 4), the citizens drawn, the tutorial stepped, and the
// controls' buttons set up for the player's city, or showing only for
// another's; then the popups closed and the screen's modal loop run, which
// returns as it closes.
void city_form_show(rc::Cpu& c, CityForm self, uint32_t city, int32_t opener);

// The screen's keys (0x0041f6d0): with Shift and Ctrl stripped
// from `key` (the character only lowered or raised, as the window's keys
// do), nothing for another's city but Esc and Enter (unless outside a
// network game with the debug bits' 4); Delete takes the selected order
// off the queue (all but the first with Shift, sent in a network game),
// Esc and Enter close the screen with their sounds, F1 to F6 close it to
// that advisor, the arrows go to the previous and next city, G opens the
// governor (with Ctrl toggles the map's grid), Q with Shift keeps the
// queue as the player's, without sets the kept one where the city can
// build it, H hurries, and with the debug bits' 4 outside a network game
// S adds 100 shields up to the order's cost, A a citizen, B an improvement
// of the player's choice. It returns 1.
uint32_t city_form_key_down(rc::Cpu& c, CityForm self, uint32_t character, uint32_t key);

// The mouse moved over the screen (0x0041e2c0, a slot of its
// vtable): only for the player's city (or another's outside a network game
// with the debug bits' 4), the region it is over found (the screen's map
// of regions, where some need the city to make something of a yield, then
// boxes of its panels), the cursor set as the preferences' 0x80000 has it,
// and a sound played as it enters another; over the citizens, the one
// under it highlighted with the tile it works and its tip; over the units'
// rows of the production list, the unit's name as a tip. It does nothing
// to the game.
void city_form_mouse_move(rc::Cpu& c, CityForm self, int32_t x, int32_t y);

// The screen's art read, its buttons made and its texts read (0x00417520):
// each picture of `City Screen` that the scenario resolves to
// another path than the copy of its name the screen kept, read and cut into
// the screen's sprites (a cell at a time for the icons and buttons, whole
// for the backgrounds and bars, in arrays of the heap for the luxuries'
// icons); the controls' buttons made at their places beside the screen's
// middle with their pictures and tooltips from the labels; and, where
// Text\labels.txt resolves anew, its sections' lines kept in blocks of the
// heap and the regions of the mouse's sounds and tips set. The two old
// arrays of sprites at 0x6548 and 0x654c are deleted.
void city_form_load_art(rc::Cpu& c, CityForm self);

// The screen drawn (0x004196f0, C3X's City_Form_draw, its vtable's draw at
// .rdata 0x00665908): its background
// and map with the city's tiles' yields and border, the citizens, the
// header, the improvements' list; the culture with its bar, the turns to
// the borders' expansion and its count against the next power of the
// border factor; the food with the turns to grow (or to starve), the
// shields, the commerce with its corruption and its tax, science and
// luxury at their rates, each with its icons; the food's and the shields'
// stocks; the luxuries, the strategic resources (or the button that shows
// them, past 8); the units in the city with their scroll bar, the
// pollution, the production's picture and turns, and the buttons.
void city_form_draw(rc::Cpu& c, CityForm self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::city_form_refresh, city_form_refresh);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_yields, city_form_draw_yields);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_border, city_form_draw_border);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw_food, city_form_draw_food);
CIV3_NATIVE(cdecl, civ3::ui::city_form_draw_improvement_icons, city_form_draw_improvement_icons);
CIV3_NATIVE(thiscall, civ3::ui::city_form_print_production, city_form_print_production);
CIV3_NATIVE(thiscall, civ3::ui::city_form_show, city_form_show);
CIV3_NATIVE(thiscall, civ3::ui::city_form_key_down, city_form_key_down);
CIV3_NATIVE(thiscall, civ3::ui::city_form_mouse_move, city_form_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::city_form_load_art, city_form_load_art);
CIV3_NATIVE(thiscall, civ3::ui::city_form_draw, city_form_draw);

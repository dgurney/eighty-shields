// The main screen (docs/re/interface.md, "The main screen"): the form
// (C3X's Main_Screen_Form, the global main_screen) that shows the map, takes
// the player's keys and clicks and turns them into the game's commands, and
// the messages it shows on the map.
#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// A message shown on the map (C3X's MapMessage), 0x170 bytes, as far as
// the main screen reads it: whether it is shown, and when it was and for how
// long, in timeGetTime's milliseconds.
struct MapMessageLayout {
	uint8_t pad0[0x26];
	uint8_t shown;                     // 0x026
	uint8_t pad1[0x168 - 0x27];
	uint32_t shown_at;                 // 0x168
	uint32_t duration;                 // 0x16c
};
static_assert(offsetof(MapMessageLayout, shown) == 0x026);
static_assert(offsetof(MapMessageLayout, shown_at) == 0x168);
static_assert(sizeof(MapMessageLayout) == 0x170);

struct MapMessage : View<MapMessage, MapMessageLayout> {
	using View::View;
	CIV3_FIELDS(shown, shown_at, duration)
};

// A list of unit ids (C3X's UnitIDList), 0x10 bytes, and its nodes, 0x10
// bytes, which the list's add (unit_id_list_append) makes with operator new
// and whose slot 0 deletes one.
struct UnitIdNodeLayout {
	uint32_t vtable;                   // 0x00
	int32_t id;                        // 0x04
	uint32_t next;                     // 0x08
	uint32_t prev;                     // 0x0c
};
static_assert(sizeof(UnitIdNodeLayout) == 0x10);

struct UnitIdNode : View<UnitIdNode, UnitIdNodeLayout> {
	using View::View;
	CIV3_FIELDS(vtable, id, next, prev)
};

struct UnitIdListLayout {
	uint32_t vtable;                   // 0x00
	int32_t count;                     // 0x04
	uint32_t first;                    // 0x08
	uint32_t last;                     // 0x0c
};
static_assert(sizeof(UnitIdListLayout) == 0x10);

struct UnitIdList : View<UnitIdList, UnitIdListLayout> {
	using View::View;
	CIV3_FIELDS(vtable, count, first, last)
};

// A unit of the tile's menu (C3X's MenuUnitItem), 0xc bytes, which its
// constructor (0x004f05a0 / 0x004e7ae0) fills from the unit, and the menu's
// list of them (the global menu_unit_items, a vector of them: its begin and
// end at 4 and 8).
struct MenuUnitItemLayout {
	uint32_t unit;                     // 0x00, or null
	int32_t depth;                     // 0x04, the containers it is in, one in another
	uint8_t in_army;                   // 0x08, one of them is an army
	uint8_t colored;                   // 0x09, its type has ability 0x0d, its item coloured [guess]
	uint8_t idle;                      // 0x0a, it has no orders (Unit::state 0)
};
static_assert(offsetof(MenuUnitItemLayout, in_army) == 0x08);
static_assert(offsetof(MenuUnitItemLayout, idle) == 0x0a);
static_assert(sizeof(MenuUnitItemLayout) <= 0x0c);

struct MenuUnitItem : View<MenuUnitItem, MenuUnitItemLayout> {
	using View::View;
	CIV3_FIELDS(unit, depth, in_army, colored, idle)

	static constexpr uint32_t size = 0x0c;
};

// The main screen, as far as its hand-written methods read it. Its offsets
// past 0x4e00 are C3X's guides where its names are [guess].
struct MainScreenLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x0000
	uint8_t pad0[0x590 - 0x4];
	embed<MapMessage> map_messages[50]; // 0x0590
	uint8_t pad1[0x4d74 - 0x4d70];
	uint32_t current_unit;             // 0x4d74, the selected unit, or null
	uint8_t pad2[0x4db8 - 0x4d78];
	int32_t scroll_speed;              // 0x4db8, 0 to 2, which + and - change (C3X's scroll_speed)
	int32_t player;                    // 0x4dbc, the screen player's (screen_player is this field)
	int32_t unknown_4dc0;              // 0x4dc0, -1 as a unit is selected
	uint8_t pad3[0x4e20 - 0x4dc4];
	uint8_t units_listed;              // 0x4e20, set where the tile's menu lists units, which adds their types' Civilopedia items
	uint8_t pad3b[0x4e70 - 0x4e21];
	// The tiles shown, whose middle the selectable units are ordered from.
	int32_t tile_x_min;                // 0x4e70
	int32_t tile_x_max;                // 0x4e74
	int32_t tile_y_min;                // 0x4e78
	int32_t tile_y_max;                // 0x4e7c
	uint8_t unknown_4e80;              // 0x4e80, cleared as a unit is selected, which sets select_redraw
	uint8_t pad4[3];
	int32_t unknown_4e84[4];           // 0x4e84, -1 as a unit is selected
	uint8_t unknown_4e94;              // 0x4e94, cleared as a unit is selected
	uint8_t joining;                   // 0x4e95, set while J or X issues its command [guess]
	uint8_t joining_ctrl;              // 0x4e96, whether the key had Ctrl
	uint8_t pad5;
	int32_t center_x;                  // 0x4e98, the tile in the middle of the map [guess]
	int32_t center_y;                  // 0x4e9c
	// The unit that the debug key's mode creates where it is clicked.
	int32_t debug_player;              // 0x4ea0
	int32_t debug_type;                // 0x4ea4
	int32_t debug_experience;          // 0x4ea8
	int32_t mode_city;                 // 0x4eac, the city that modes 20 and 21 are of
	uint8_t pad5b[0x4ec0 - 0x4eb0];
	uint8_t completed_unit_cycle;      // 0x4ec0, set where the cycle went round
	uint8_t pad6[0x4ec8 - 0x4ec1];
	int32_t unknown_4ec8;              // 0x4ec8, 0 as it centres on a unit off the screen
	int32_t mode;                      // 0x4ecc, the mode of a command that takes a tile (C3X's Mode_Action), or 0
	uint8_t mode_5;                    // 0x4ed0, a mode that counts as 5 [guess]
	uint8_t pad7[3];
	int32_t unknown_4ed4;              // 0x4ed4, -1 as a unit is selected in a mode
	uint8_t pad8[0x5450 - 0x4ed8];
	uint32_t units_control;            // 0x5450, a form's vtable (C3X's Units_Control), refreshed as a unit is selected
	uint8_t pad9[0x59d5 - 0x5454];
	uint8_t units_control_open;        // 0x59d5, the control's 0x585, set once it opened
	uint8_t pad9b[0x59dc - 0x59d6];
	int32_t units_control_59dc;        // 0x59dc, which Backspace gives the control's 0x47daa0 toggled
	uint8_t pad9c[0x2e150 - 0x59e0];
	embed<UnitIdList> selectable;      // 0x2e150, the units that cycle, nearest first
	uint32_t cycle_cursor;             // 0x2e160, the node the cycle is on, or null
	uint8_t pad10[0x2e194 - 0x2e164];
	int32_t console_line;              // 0x2e194, 0 to 10, the line the chat console shows [guess]
	uint8_t turn_end;                  // 0x2e198, C3X's turn_end_flag
	uint8_t loading;                   // 0x2e199, set while a game loads (C3X's is_now_loading_game)
	uint8_t pad11[0x2e1b0 - 0x2e19a];
	int32_t mouse_x;                   // 0x2e1b0
	int32_t mouse_y;                   // 0x2e1b4
	uint8_t pad12[0x2fac4 - 0x2e1b8];
	uint8_t unknown_2fac4;             // 0x2fac4, set as a unit is selected in a mode
	uint8_t pad13[0x2facc - 0x2fac5];
	uint32_t animator_flags;           // 0x2facc, the animator's (at 0x2e1b8) flags at its 0x1914: 1 while it waits
};
static_assert(offsetof(MainScreenLayout, map_messages) == 0x590);
static_assert(offsetof(MainScreenLayout, current_unit) == 0x4d74);
static_assert(offsetof(MainScreenLayout, scroll_speed) == 0x4db8);
static_assert(offsetof(MainScreenLayout, player) == 0x4dbc);
static_assert(offsetof(MainScreenLayout, joining) == 0x4e95);
static_assert(offsetof(MainScreenLayout, center_x) == 0x4e98);
static_assert(offsetof(MainScreenLayout, units_control_open) == 0x59d5);
static_assert(offsetof(MainScreenLayout, units_control_59dc) == 0x59dc);
static_assert(offsetof(MainScreenLayout, console_line) == 0x2e194);
static_assert(offsetof(MainScreenLayout, turn_end) == 0x2e198);
static_assert(offsetof(MainScreenLayout, units_listed) == 0x4e20);
static_assert(offsetof(MainScreenLayout, tile_x_min) == 0x4e70);
static_assert(offsetof(MainScreenLayout, unknown_4e80) == 0x4e80);
static_assert(offsetof(MainScreenLayout, unknown_4e84) == 0x4e84);
static_assert(offsetof(MainScreenLayout, unknown_4e94) == 0x4e94);
static_assert(offsetof(MainScreenLayout, completed_unit_cycle) == 0x4ec0);
static_assert(offsetof(MainScreenLayout, unknown_4ec8) == 0x4ec8);
static_assert(offsetof(MainScreenLayout, mode) == 0x4ecc);
static_assert(offsetof(MainScreenLayout, mode_5) == 0x4ed0);
static_assert(offsetof(MainScreenLayout, unknown_4ed4) == 0x4ed4);
static_assert(offsetof(MainScreenLayout, units_control) == 0x5450);
static_assert(offsetof(MainScreenLayout, selectable) == 0x2e150);
static_assert(offsetof(MainScreenLayout, cycle_cursor) == 0x2e160);
static_assert(offsetof(MainScreenLayout, loading) == 0x2e199);
static_assert(offsetof(MainScreenLayout, mouse_x) == 0x2e1b0);
static_assert(offsetof(MainScreenLayout, unknown_2fac4) == 0x2fac4);
static_assert(offsetof(MainScreenLayout, animator_flags) == 0x2facc);

struct MainScreen : View<MainScreen, MainScreenLayout> {
	using View::View;
	CIV3_FIELDS(vtable, map_messages, current_unit, scroll_speed, player, unknown_4dc0, units_listed, tile_x_min, tile_x_max,
	            tile_y_min, tile_y_max, unknown_4e80, unknown_4e84, unknown_4e94, joining, joining_ctrl, center_x,
	            center_y, debug_player, debug_type, debug_experience, mode_city, completed_unit_cycle, unknown_4ec8, mode, mode_5, unknown_4ed4, units_control,
	            units_control_open, units_control_59dc, selectable, cycle_cursor, console_line, turn_end, loading,
	            mouse_x, mouse_y, unknown_2fac4, animator_flags)

	static constexpr uint32_t units_control_at = 0x5450, animator_at = 0x2e1b8, timer_at = 0x1c0d0;
	// The mode that a selection leaves as it is.
	static constexpr int32_t mode_7f00 = 0x7f00;
};

namespace ui {

// A message of the script's `key` shown on the map at (`x`, `y`)
// (0x004f6140 / 0x004ed220), with the sound 0x17: in the first slot that
// shows none or whose message has been shown its time (that one hidden
// first); none where all 50 show one still. `flag` is the show's
// (map_message_show) [guess: whether it centres the map on it].
void main_screen_map_message(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, gaddr<const char> key,
                             int32_t flag);

// A right click on the tile (`x`, `y`) at (`sx`, `sy`) on the screen
// (0x004f3000 / 0x004ea210): with Shift on a city that the screen player
// owns, its production's menu; else the tile's menu where it has such a
// city or a unit that the player sees or is in contact with, its info
// otherwise. Then the map's drag state is reset (map_drag).
void main_screen_right_click_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t sx, int32_t sy);

// The unit the cycle selects next (0x004e4740 / 0x004dbd70, C3X's
// Main_Screen_Form_find_next_unit_for_cycling): from the cursor on, round
// the list once, the first of the screen player's units that can move
// (unit_can_move), or none, completed_unit_cycle set where it went round.
// Outside a network game, where the unit is not on the screen, the map's
// messages are waited out and, unless the debug bits say not to, the
// animator waits 300 ms. Of a unit that escorts others, the one at the end
// of its escort chain.
uint32_t main_screen_next_unit(rc::Cpu& c, MainScreen self);

// The list of the screen player's units that cycle built anew (0x004e4990 /
// 0x004dbfc0, C3X's Main_Screen_Form_assemble_selectable_units): from the
// middle of the tiles shown, the nearest unit not yet listed, then the one
// nearest to it, and so on; units that can bombard first, measured by
// map_distance_x, the others by the x difference wrapped by hand.
void main_screen_assemble_units(rc::Cpu& c, MainScreen self);

// `unit` selected (0x004e4440 / 0x004dba70, C3X's
// Main_Screen_Form_set_selected_unit), or none; nothing for the selected
// one, or one that moves with others in a network game. The selection's
// fields reset, a mode's target redone, the units' control refreshed and
// the map centred on it where it is off the screen. The cycle's cursor then
// goes to the unit's node, or with `regroup` the unit's id moves ahead of
// the first unit on its tile.
void main_screen_select_unit(rc::Cpu& c, MainScreen self, uint32_t unit, uint32_t regroup);

// Whether the screen player abandons `city` for a unit of `type` that takes
// its last citizen (0x004e2ad0 / 0x004da120): the script's ABANDONBASE
// popup with the city's and the type's names, shown on the stack; its
// choice.
int32_t main_screen_confirm_population_unit(rc::Cpu& c, MainScreen self, int32_t type, uint32_t city);

// The debug key's popup (Shift+F1 with the debug bits' 4; 0x004ebed0 /
// 0x004e3680): the unit to create, of a type the scenario has, with its
// buttons All (a toggle [guess]), Player (main_screen_choose_player) and
// Experience (a popup of the four levels), shown again after each; then the
// create-unit mode (12) at the tile under the mouse. On the stack, with its
// inline destructor, or its called one where it was cancelled.
void main_screen_debug_key(rc::Cpu& c, MainScreen self);

// A key the main screen takes (0x004e8f90 / 0x004e05f0, C3X's
// Main_Screen_Form_handle_key_down, its vtable's slot at Steam .rdata
// 0x00688564): `ch` its character, `key` its virtual key with the
// modifiers' bits 0x10000 (Shift, whose letters are upper case) and
// 0x20000 (Ctrl: Ctrl+S saves, Ctrl+Q retires). docs/re/interface.md, "The keys", lists
// what each does. 1.
int32_t main_screen_key_down(rc::Cpu& c, MainScreen self, int32_t ch, int32_t key);

// What the mode does at the tile (`x`, `y`) that it was clicked on
// (0x004ef820 / 0x004e6db0, C3X's Main_Screen_Form_perform_action_on_tile):
// a command of the selected unit, or in a network game the message that
// asks the host for it, by `mode`; without a unit, the debug key's unit
// created (12) or the city's 0x1d8 (20) or 0x4c5520 (21) [guess: its rally
// point]. The units' control refreshed after each that did something.
void main_screen_perform_action(rc::Cpu& c, MainScreen self, int32_t mode, int32_t x, int32_t y);

// The menu of the tile (`x`, `y`) that was right-clicked at (`sx`, `sy`)
// on the screen (0x004f14e0 / 0x004e8850, C3X's
// Main_Screen_Form_open_right_click_menu), opened on the menu bar's context
// menu, and what its item chosen does (docs/re/interface.md, "The tile's
// menu"): Terrain Info; where the units there show, the units, ordered,
// with Wake All, Fortify All and Wake Transported for more than one of the
// player's; for a city of the player's (or with the debug bits' 8), its
// items; and the Civilopedia's entries of the units' types. A unit of the
// player's chosen with Shift held is selected and the menu opened again.
void main_screen_open_right_click_menu(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t sx, int32_t sy);

// The info box of the tile at (`sx`, `sy`) on the screen for `player`
// (0x005b8f40 / 0x005aa820, C3X's open_tile_info, on the form tile_info):
// art\TileInfo.pcx as its picture, a window of 256 by 173 beside the tile
// (kept on the screen), its close button; where the player has explored
// the tile or the debug bits show everything, the tile drawn with its
// yields (food and commerce, then shields), its terrain (or landmark) and
// the resource the player sees; else the label 0x548 [guess: unexplored];
// with the debug bits' 4, the tile's place. Then it runs as a modal window.
void open_tile_info(rc::Cpu& c, uint32_t self, int32_t sx, int32_t sy, int32_t player);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::main_screen_map_message, main_screen_map_message);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_right_click_tile, main_screen_right_click_tile);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_next_unit, main_screen_next_unit);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_assemble_units, main_screen_assemble_units);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_select_unit, main_screen_select_unit);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_confirm_population_unit, main_screen_confirm_population_unit);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_key_down, main_screen_key_down);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_debug_key, main_screen_debug_key);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_perform_action, main_screen_perform_action);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_open_right_click_menu, main_screen_open_right_click_menu);
CIV3_NATIVE(thiscall, civ3::ui::open_tile_info, open_tile_info);

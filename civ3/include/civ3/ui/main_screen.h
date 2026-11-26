// The main screen: the form (C3X's Main_Screen_Form, the global main_screen)
// that shows the map, takes the player's keys and clicks and turns them into
// the game's commands, and the messages it shows on the map.
#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/engine/timer.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/native/progress_window.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/view.h"

namespace civ3 {
struct ContextMenu;
}

namespace civ3 {

// A message shown on the map (C3X's MapMessage), 0x170 bytes: its text
// above a tile, shown from shown_at for `duration` milliseconds of
// timeGetTime's, and drawn by the animator while it is in its messages.
struct MapMessageLayout {
	vptr vtable;                       // 0x000, map_message_vtable
	uint8_t waiting;                   // 0x004, set for its first second, which a waiting show waits out
	uint8_t pad0a[0x8 - 0x5];
	gaddr<DrawingFont> font;           // 0x008, the font its text is drawn in
	uint32_t flags;                    // 0x00c, 0x80000000 as the turns start [what: not known]
	int32_t back_color;                // 0x010, its text style's second colour, -1 as the turns start [guess: none]
	uint32_t color;                    // 0x014, white: 0x80007fff (RGB555's)
	int32_t x;                         // 0x018, the tile it is shown above
	int32_t y;                         // 0x01c
	int32_t index;                     // 0x020, its slot in the animator's messages
	uint8_t lowered;                   // 0x024, shown half a tile lower, off another message
	uint8_t on_screen;                 // 0x025, its tile is on the screen, and `rect` its place
	uint8_t shown;                     // 0x026
	uint8_t pad2[0x28 - 0x27];
	int32_t rect[4];                   // 0x028, left, top, right and bottom on the screen, or 0s
	embed<EngineTimer> timer;          // 0x038, a Timer: its first second's end, then the restart of its time
	char text[0x100];                  // 0x068, cleared as the animator ends it
	uint32_t shown_at;                 // 0x168
	uint32_t duration;                 // 0x16c, in milliseconds
};
static_assert(offsetof(MapMessageLayout, font) == 0x008);
static_assert(offsetof(MapMessageLayout, color) == 0x014);
static_assert(offsetof(MapMessageLayout, index) == 0x020);
static_assert(offsetof(MapMessageLayout, shown) == 0x026);
static_assert(offsetof(MapMessageLayout, timer) == 0x038);
static_assert(offsetof(MapMessageLayout, text) == 0x068);
static_assert(offsetof(MapMessageLayout, shown_at) == 0x168);
static_assert(sizeof(MapMessageLayout) == 0x170);

struct MapMessage : View<MapMessage, MapMessageLayout> {
	using View::View;
	CIV3_FIELDS(vtable, waiting, font, flags, back_color, color, x, y, index, lowered, on_screen, shown, rect, timer, text, shown_at, duration)
};

// A list of unit ids (C3X's UnitIDList), 0x10 bytes, and its nodes, 0x10
// bytes, which the list's add (unit_id_list_append) makes with operator new
// and whose slot 0 deletes one.
struct UnitIdNodeLayout {
	vptr vtable;                   // 0x00
	int32_t id;                        // 0x04
	gaddr<struct UnitIdNode> next; // 0x08
	gaddr<struct UnitIdNode> prev; // 0x0c
};
static_assert(sizeof(UnitIdNodeLayout) == 0x10);

struct UnitIdNode : View<UnitIdNode, UnitIdNodeLayout> {
	using View::View;
	CIV3_FIELDS(vtable, id, next, prev)
	CIV3_VIRTUAL(delete_node, 0, void(uint32_t))
	CIV3_VIRTUAL(delete_with, 0, UnitIdNode(uint32_t))
};

struct UnitIdListLayout {
	vptr vtable;                       // 0x00
	int32_t count;                     // 0x04
	gaddr<UnitIdNode> first;           // 0x08
	gaddr<UnitIdNode> last;            // 0x0c
};
static_assert(sizeof(UnitIdListLayout) == 0x10);

struct UnitIdList : View<UnitIdList, UnitIdListLayout> {
	using View::View;
	CIV3_FIELDS(vtable, count, first, last)
};

// A unit of the tile's menu (C3X's MenuUnitItem), 0xc bytes, which its
// constructor (0x004e7ae0) fills from the unit, and the menu's
// list of them (the global menu_unit_items, a vector of them: its begin and
// end at 4 and 8).
struct MenuUnitItemLayout {
	gaddr<Unit> unit;                  // 0x00, or null
	int32_t depth;                     // 0x04, the containers it is in, one in another
	uint8_t in_army;                   // 0x08, one of them is an army
	uint8_t colored;                   // 0x09, its type has ability 0x0d, its item coloured [guess]
	uint8_t idle;                      // 0x0a, it has no orders (Unit::state 0)
};
static_assert(offsetof(MenuUnitItemLayout, in_army) == 0x08);
static_assert(offsetof(MenuUnitItemLayout, idle) == 0x0a);
static_assert(sizeof(MenuUnitItemLayout) == 0x0c);

struct MenuUnitItem : View<MenuUnitItem, MenuUnitItemLayout> {
	using View::View;
	CIV3_FIELDS(unit, depth, in_army, colored, idle)

	static constexpr uint32_t size = 0x0c;
};

// The menu's list of its units (menu_unit_items, MSVC 6's vector of
// MenuUnitItem): its allocator, an empty class's byte, then its items'
// first, their end and the end of its room.
struct MenuUnitItemsLayout {
	uint8_t allocator;                 // 0x00
	gaddr<MenuUnitItem> first;         // 0x04, or null without room
	gaddr<MenuUnitItem> last;          // 0x08
	gaddr<MenuUnitItem> end;           // 0x0c
};
static_assert(offsetof(MenuUnitItemsLayout, first) == 0x04);
static_assert(offsetof(MenuUnitItemsLayout, end) == 0x0c);

struct MenuUnitItems : View<MenuUnitItems, MenuUnitItemsLayout> {
	using View::View;
	CIV3_FIELDS(allocator, first, last, end)
};

// The selected unit and its deleting-destructor table.
struct CurrentUnitHolderLayout {
	vptr vtable;
	uint32_t current_unit;
};
static_assert(sizeof(CurrentUnitHolderLayout) == 8);
struct CurrentUnitHolder : View<CurrentUnitHolder, CurrentUnitHolderLayout> {
	using View::View;
	CIV3_FIELDS(vtable, current_unit)
};

// The redraw list holds four-byte places in an MSVC 6 vector.
struct MapRedrawListLayout {
	uint8_t allocator;
	gaddr<struct Point16> first;
	gaddr<Point16> last;
	gaddr<Point16> end;
};
static_assert(offsetof(MapRedrawListLayout, first) == 4);
static_assert(sizeof(MapRedrawListLayout) == 0x10);
struct MapRedrawList : View<MapRedrawList, MapRedrawListLayout> {
	using View::View;
	CIV3_FIELDS(allocator, first, last, end)
};

// The main screen, as far as its hand-written methods read it. Its offsets
// past 0x4e00 are C3X's guides where its names are [guess].
struct MainScreenLayout {
	static constexpr bool partial = true;

	vptr vtable;                       // 0x0000
	uint8_t pad0a[0x274 - 0x4];
	embed<Surface> surface;            // 0x0274, the Form base's drawing surface
	uint8_t pad0b[0x574 - 0x52c];
	embed<DataIO> cnsl;                // 0x0574, the record "CNSL" that a save holds
	embed<MapMessage> map_messages[50]; // 0x0590
	vptr current_unit_holder_vtable;   // 0x4d70
	gaddr<Unit> current_unit;          // 0x4d74, the selected unit, or null
	// A click's: set by a double click, so that the left button's press it
	// ends takes no other action; what the click came on, the part of a
	// city's box (main_screen_city_box_at's, -1 for none), its city and
	// the unit there; and the timer that waits out a double click before a
	// click on a city's box selects the tile.
	uint8_t double_clicked;            // 0x4d78
	uint8_t pad2a[0x4d7c - 0x4d79];
	gaddr<City> clicked_city;          // 0x4d7c, or null
	int32_t clicked_box_part;          // 0x4d80
	gaddr<Unit> clicked_unit;          // 0x4d84, or null
	embed<EngineTimer> click_timer;    // 0x4d88
		int32_t scroll_speed;              // 0x4db8, 0 to 2, which + and - change (C3X's scroll_speed)
	int32_t screen_player;             // 0x4dbc, the player whose screen it is
	// The city site that a unit that can found a city shows
	// (main_screen_draw_city_site): the unit and the tile its sides were
	// worked out for, the unit -1 as a unit is selected and at a new game;
	// and of each of the site's 21 tiles, by neighbour index, the sides of
	// the four diagonal neighbours on which the site's border runs.
	int32_t site_unit;                 // 0x4dc0
	int32_t site_x;                    // 0x4dc4
	int32_t site_y;                    // 0x4dc8
	uint8_t site_sides[21][4];         // 0x4dcc
	uint8_t units_listed;              // 0x4e20, set where the tile's menu lists units, which adds their types' Civilopedia items
	// The left button held on a tile with a unit selected, and the timer
	// after which the hold starts its go-to's drag.
	uint8_t left_held;                 // 0x4e21
	uint8_t pad3a[0x4e24 - 0x4e22];
	embed<EngineTimer> hold_timer;     // 0x4e24
	uint8_t pad3b[0x4e5c - 0x4e54];
	int32_t dirty_area[4];             // 0x4e5c, the bounds of the tiles changed (main_screen_extend_dirty): least x, most x, least y, most y; -1 at a new game
	uint8_t pad3c[0x4e70 - 0x4e6c];
	// The tiles shown, whose middle the selectable units are ordered from.
	int32_t screen_tile_left;          // 0x4e70
	int32_t screen_tile_right;         // 0x4e74
	int32_t screen_tile_top;           // 0x4e78
	int32_t screen_tile_bottom;        // 0x4e7c
	uint8_t dragging;                  // 0x4e80, a go-to dragged by the mouse; its end sets keep_cursor
	uint8_t pad4[3];
	// The drag's tiles: from x and y, the unit's, and to x and y; -1s for none.
	int32_t drag[4];                   // 0x4e84
	uint8_t unknown_4e94;              // 0x4e94, cleared as a unit is selected, set as a shown battle ends [guess: a redraw]
	uint8_t joining;                   // 0x4e95, set while J or X issues its command [guess]
	uint8_t joining_ctrl;              // 0x4e96, whether the key had Ctrl
	uint8_t pad5;
	// The view's top-left corner on the map, in pixels
	// (main_screen_scroll_to).
	int32_t scroll_x;                  // 0x4e98
	int32_t scroll_y;                  // 0x4e9c
	// The unit that the debug key's mode creates where it is clicked.
	int32_t debug_player;              // 0x4ea0
	int32_t debug_type;                // 0x4ea4
	int32_t debug_experience;          // 0x4ea8
	int32_t mode_city;                 // 0x4eac, the city that modes 20 and 21 are of
	gaddr<DrawingFont> city_font;      // 0x4eb0, the cities' boxes' on the map
	int32_t city_font_size;            // 0x4eb4, 10
	gaddr<DrawingFont> map_font;       // 0x4eb8, the surface's after the boxes [guess: the map's]
	int32_t map_font_size;             // 0x4ebc, 12
	uint8_t completed_unit_cycle;      // 0x4ec0, set where the cycle went round
	uint8_t pad6[0x4ec4 - 0x4ec1];
	int32_t ambient_sound;             // 0x4ec4, the interface's sound the ambient timer played last, 0x37 to 0x3e
	int32_t blink;                     // 0x4ec8, the selected unit's blink, which input_tick flips each half second; 0 as it centres on a unit off the screen
	int32_t mode;                      // 0x4ecc, the mode of a command that takes a tile (C3X's Mode_Action), or 0
	uint8_t mode_5;                    // 0x4ed0, a mode that counts as 5 [guess]
	uint8_t pad7[3];
	int32_t unknown_4ed4;              // 0x4ed4, -1 as a unit is selected in a mode
	// A form over the whole screen, made as the screen's child at its
	// start-up, which the turn loop opens and clears between the turns.
	embed<Form> turn_window;           // 0x4ed8
	uint8_t pad8[0x5450 - 0x544c];
	// The main interface (C3X's Main_GUI): its vtable (0x0066b570), whose
	// object the message log's methods are called on too, refreshed as a
	// unit is selected.
	uint32_t main_gui;                 // 0x5450
	uint8_t pad9[0x59d0 - 0x5454];
	uint8_t cursor_busy_flag;          // 0x59d0, the cursor shown busy by a long task
	uint8_t pad9a[0x59d5 - 0x59d1];
	uint8_t main_gui_open;             // 0x59d5, the interface's 0x585, set once it opened
	uint8_t pad9b[0x59dc - 0x59d6];
	int32_t main_gui_units_control;    // 0x59dc, the interface's units_control, which Backspace gives units_control_toggle toggled
	uint8_t pad9c[0xd8ac - 0x59e0];
	// The turn's panels, whose slot 4 the turn loop calls.
	uint32_t turn_panel_3;             // 0xd8ac
	uint8_t pad9d[0xdf80 - 0xd8b0];
	uint32_t turn_panel_2;             // 0xdf80
	uint8_t pad9e[0xed28 - 0xdf84];
	uint32_t turn_panel_1;             // 0xed28
	uint8_t pad9f[0x15a7c - 0xed2c];
	uint32_t cursor_handle;            // 0x15a7c
	uint8_t pad9g[0x15b70 - 0x15a80];
	uint32_t map_view;                 // 0x15b70, the map view's object (its vtable)
	uint8_t pad9h[0x16688 - 0x15b74];
	uint32_t map_view_flags;           // 0x16688
	embed<Popup> game_popup;           // 0x1668c, used for a civilization's destruction summary
	uint8_t pad9i[0x18d40 - 0x1668c - sizeof(PopupLayout)];
	uint32_t cursor_object;            // 0x18d40
	uint8_t pad9j[0x19448 - 0x18d44];
	int32_t main_gui_map_box[4];       // 0x19448, the interface's boxes[0], its map's
	uint8_t pad9k[0x2e150 - 0x19458];
	embed<UnitIdList> selectable;      // 0x2e150, the units that cycle, nearest first
	gaddr<UnitIdNode> cycle_cursor;    // 0x2e160, the node the cycle is on, or null
	embed<EngineTimer> turn_timer;     // 0x2e164
	int32_t main_menu_line;            // 0x2e194, 0 to 10, the main menu's highlighted item (main_menu_draw)
	uint8_t turn_waiting;              // 0x2e198, set while the player's turn waits for its end (C3X's turn_end_flag)
	uint8_t loading;                   // 0x2e199, set by a load and cleared once the turn loop resumed its turn (C3X's is_now_loading_game)
	uint8_t pad11[0x2e19c - 0x2e19a];
	embed<MapRedrawList> map_list;            // 0x2e19c, the tiles to redraw (main_screen_redraw_tile adds them): an MSVC vector of their places, x and y words, its first, last and end at 4, 8 and 0xc
	uint8_t goto_shown;                // 0x2e1ac, set where the go-to's mode is on for the selected unit [guess]
	uint8_t city_site_drawn;           // 0x2e1ad, the city site drawn since the map was last drawn anew, which clears it
	uint8_t pad11b[0x2e1b0 - 0x2e1ae];
	int32_t mouse_x;                   // 0x2e1b0
	int32_t mouse_y;                   // 0x2e1b4
	uint8_t animator[0x1af0];          // 0x2e1b8, the animator (civ3/include/civ3/ui/animator.h, animator_at)
};
static_assert(offsetof(MainScreenLayout, map_messages) == 0x590);
static_assert(offsetof(MainScreenLayout, current_unit) == 0x4d74);
static_assert(offsetof(MainScreenLayout, scroll_speed) == 0x4db8);
static_assert(offsetof(MainScreenLayout, screen_player) == 0x4dbc);
static_assert(offsetof(MainScreenLayout, site_sides) == 0x4dcc);
static_assert(offsetof(MainScreenLayout, joining) == 0x4e95);
static_assert(offsetof(MainScreenLayout, scroll_x) == 0x4e98);
static_assert(offsetof(MainScreenLayout, main_gui_open) == 0x59d5);
static_assert(offsetof(MainScreenLayout, main_gui_units_control) == 0x59dc);
static_assert(offsetof(MainScreenLayout, main_menu_line) == 0x2e194);
static_assert(offsetof(MainScreenLayout, turn_waiting) == 0x2e198);
static_assert(offsetof(MainScreenLayout, units_listed) == 0x4e20);
static_assert(offsetof(MainScreenLayout, screen_tile_left) == 0x4e70);
static_assert(offsetof(MainScreenLayout, dragging) == 0x4e80);
static_assert(offsetof(MainScreenLayout, drag) == 0x4e84);
static_assert(offsetof(MainScreenLayout, clicked_unit) == 0x4d84);
static_assert(offsetof(MainScreenLayout, hold_timer) == 0x4e24);
static_assert(offsetof(MainScreenLayout, unknown_4e94) == 0x4e94);
static_assert(offsetof(MainScreenLayout, completed_unit_cycle) == 0x4ec0);
static_assert(offsetof(MainScreenLayout, ambient_sound) == 0x4ec4);
static_assert(offsetof(MainScreenLayout, blink) == 0x4ec8);
static_assert(offsetof(MainScreenLayout, mode) == 0x4ecc);
static_assert(offsetof(MainScreenLayout, mode_5) == 0x4ed0);
static_assert(offsetof(MainScreenLayout, unknown_4ed4) == 0x4ed4);
static_assert(offsetof(MainScreenLayout, turn_window) == 0x4ed8);
CIV3_GLOBAL_MEMBER(main_screen, MainScreenLayout, turn_window);
CIV3_GLOBAL_MEMBER(main_screen, MainScreenLayout, turn_waiting);
static_assert(offsetof(MainScreenLayout, main_gui) == 0x5450);
static_assert(offsetof(MainScreenLayout, selectable) == 0x2e150);
static_assert(offsetof(MainScreenLayout, cycle_cursor) == 0x2e160);
static_assert(offsetof(MainScreenLayout, loading) == 0x2e199);
static_assert(offsetof(MainScreenLayout, goto_shown) == 0x2e1ac);
static_assert(offsetof(MainScreenLayout, mouse_x) == 0x2e1b0);

struct MainScreen : View<MainScreen, MainScreenLayout> {
	using View::View;
	CIV3_FIELDS(vtable, surface, cnsl, map_messages, current_unit_holder_vtable, current_unit, double_clicked, clicked_city, clicked_box_part, clicked_unit,
	            click_timer, scroll_speed, screen_player, site_unit, site_x, site_y, site_sides, units_listed, left_held, hold_timer,
	            dirty_area, screen_tile_left, screen_tile_right, screen_tile_top, screen_tile_bottom, dragging,
	            drag, unknown_4e94, joining, joining_ctrl, scroll_x, scroll_y, debug_player, debug_type,
	            debug_experience, mode_city, city_font, city_font_size, map_font, map_font_size, completed_unit_cycle, ambient_sound, blink, mode, mode_5,
	            unknown_4ed4, turn_window, main_gui, cursor_busy_flag, main_gui_open, main_gui_units_control, turn_panel_3,
	            turn_panel_2, turn_panel_1, cursor_handle, map_view, map_view_flags, game_popup, cursor_object, selectable,
	            cycle_cursor, turn_timer, main_menu_line, turn_waiting, loading, map_list, goto_shown,
	            city_site_drawn, mouse_x, mouse_y, animator)

	static constexpr uint32_t main_gui_at = 0x5450, animator_at = 0x2e1b8, timer_at = 0x1c0d0, turn_timer_at = 0x2e164;
	// Its DataIO base, after its Form: the part its saves' records go through.
	static constexpr uint32_t dataio_at = 0x574;
	static MainScreen from_cnsl(DataIO record) { return civ3::containing<MainScreen>(record, dataio_at); }
	// Its game popup, whose text a civilization's destruction sets for its summary.
	static constexpr uint32_t popup_at = 0x1668c;
	// The mode that a selection leaves as it is.
	static constexpr int32_t mode_7f00 = 0x7f00;
};

static_assert(offsetof(MainScreenLayout, surface) == Form::surface_at);
static_assert(offsetof(MainScreenLayout, game_popup) == MainScreen::popup_at);
// The right-click menu's page state follows its ContextMenu base. The
// image also names the global menu's page state independently.
struct RightClickScrollLayout {
	int32_t top;
	int32_t direction;
	uint8_t split;
	uint8_t padding[3];
	int32_t last;
	int32_t first;
	int32_t page;
	uint8_t arrow_shown;
};
static_assert(offsetof(RightClickScrollLayout, last) == 0xc);
static_assert(offsetof(RightClickScrollLayout, arrow_shown) == 0x18);
static_assert(sizeof(RightClickScrollLayout) == 0x1c);

struct RightClickScroll : View<RightClickScroll, RightClickScrollLayout> {
	using View::View;
	CIV3_FIELDS(top, direction, split, last, first, page, arrow_shown)

	void reset() const {
		top() = 0;
		direction() = 1;
		split() = 0;
		last() = 0;
		first() = 0;
		page() = 0;
		arrow_shown() = 1;
	}
};
CIV3_GLOBAL(menu_scroll_icons, menu_scroll_arrows, embed<Sprite>[2]);
CIV3_GLOBAL_INIT(main_screen_input_disabled, keys_off, uint8_t, 1);
CIV3_GLOBAL_INIT(last_zoom_city, zoom_city, int32_t, -1);
CIV3_GLOBAL(key_swallowed, key_swallowed, uint8_t);
CIV3_GLOBAL(map_range_shown, map_range_shown, int32_t);
CIV3_GLOBAL(right_click_scroll, right_click_menu_scroll, RightClickScroll);
CIV3_GLOBAL(map_range, map_range, int32_t);
CIV3_GLOBAL(map_range_x, map_range_x, int32_t);
CIV3_GLOBAL(map_range_y, map_range_y, int32_t);
CIV3_GLOBAL(screen_cursor_sprites, cursor_sprites, embed<Sprite>[23]);
CIV3_GLOBAL(cursor_hot_x, cursor_hot_x, int32_t[23]);
CIV3_GLOBAL(cursor_hot_y, cursor_hot_y, int32_t[23]);

CIV3_GLOBAL(the_main_screen, main_screen, MainScreen);

// A unit command's button on the main screen's interface (C3X's
// Command_Button), 0x6dc bytes: a button, the command it issues and the
// index of its text among the interface's command texts.
struct CommandButtonLayout {
	embed<Button> button;              // 0x000
	uint32_t command;                  // 0x6d4, UnitType::Actions' word and bit
	int32_t text;                      // 0x6d8
};
static_assert(offsetof(CommandButtonLayout, command) == 0x6d4);
static_assert(sizeof(CommandButtonLayout) == 0x6dc);

struct CommandButton : View<CommandButton, CommandButtonLayout> {
	using View::View;
	CIV3_FIELDS(button, command, text)
};

// The main screen's interface (C3X's Main_GUI, at the screen's 0x5450,
// which the screen's code calls its units' control): a form with the
// command buttons, the map's navigator and the unit's status panel, as far
// as its hand-written methods read it.
using NoticeAction = Code<void(int32_t)>;

struct MainGuiLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x00000
	// The notice it shows without waiting (main_gui_show_notice): the popup,
	// set as it shows, and what it runs [guess: on a click], 0 or a
	// function.
	gaddr<void> notice;                // 0x00574
	// The advisor whose picture its players' panel shows with the notice
	// (0 to 5, 6 for none), and that advisor's mood, which pick the picture
	// of advisor_sprites by the screen player's era.
	int32_t notice_mood;               // 0x00578
	int32_t notice_advisor;            // 0x0057c
	uint8_t progress_open;             // 0x00580, set as main_gui_open_progress opens its progress window, which message_log_progress steps
	uint8_t toggle_hovered;            // 0x00581, the pointer is on the players' panel's toggle (its mouse's move), cleared as the panel is laid out
	uint8_t players_expanded;          // 0x00582, the players' panel lists its rows (its toggle's)
	uint8_t boxes_placed;              // 0x00583, set once main_gui_place_boxes placed its boxes
	uint8_t unknown_584;               // 0x00584, the status panel's end of the turn is shown [guess]
	uint8_t open;                      // 0x00585, set once it opened (C3X's is_enabled)
	uint8_t notice_shown;              // 0x00586
	uint8_t unknown_587;               // 0x00587, which the left button's release anywhere clears (the screen's and its own, main_gui_left_released), and the message log's code sets [what: not known]
	uint8_t mark_hovered;              // 0x00588, the pointer is on a mark of the players' panel (its mouse's move)
	uint8_t pad1b[0x58c - 0x589];
	// How its command buttons are laid out, which Backspace toggles
	// (units_control_toggle): 0 in rows of 14 on its third box, 1 in three
	// columns of 14 at its fourth box's right; others make none.
	int32_t units_control;             // 0x0058c
	// The message log: its texts by slot (twelve in turn, and a thirteenth
	// that the check of the newest against the last reads for slot 0).
	char messages[13][0x100];          // 0x00590
	uint8_t pad1[0x1294 - 0x1290];
	// The texts of its own buttons, Text\labels.txt's #INTERFACE_LABELS
	// (main_gui_load_art), 0x104 bytes each.
	char labels[26][0x104];            // 0x01294
	char menu_tooltip[0x104];           // 0x02cfc
	char civilopedia_tooltip[0x104];   // 0x02e00
	uint8_t pad2[0x2f0c - 0x2f04];
	// The paths of the pictures that main_gui_load_art read last, each as the
	// scenario resolved it: it reads one again only where the scenario
	// resolves it to another path, case aside. The x_cycle buttons' four
	// (normal, rollover, select, alpha), the next turn's two (color, alpha),
	// the global warming's, the boxes' six (right, left and trans, each color
	// and alpha), the menu buttons' and their alpha, the player list's
	// arrows' three (alpha, rollover, select) and its bar.
	char loaded_cycle_buttons[4][0x104]; // 0x02f0c
	char loaded_next_turn[2][0x104];   // 0x0331c
	char loaded_global_warming[0x104]; // 0x03524
	char loaded_boxes[6][0x104];       // 0x03628
	char loaded_menu_buttons[2][0x104]; // 0x03c40
	char loaded_player_list_arrows[3][0x104]; // 0x03e48
	char loaded_player_list_bar[0x104]; // 0x04154
	// The commands' texts are at command_texts by CommandButton::text, a
	// command's index among all 59 of them plus 6, which reaches
	// unit_actions; the six before it are these paths: the player list's
	// parts', Text\labels.txt's, and the normal, alpha, rollover and
	// highlighted buttons'.
	char loaded_player_list_parts[0x104]; // 0x04258
	char loaded_labels[0x104];         // 0x0435c
	char loaded_buttons[4][0x104];     // 0x04460: normal, alpha, rollover, highlighted
	// The commands' texts, Text\labels.txt's #UNIT_ACTIONS.
	char unit_actions[59][0x104];      // 0x04870
	// Its buttons: the advisors', the menu's, the map's (geography),
	// the Civilopedia's, then the map navigator's eight.
	embed<Button> advisors_button;     // 0x0845c
	embed<Button> menu_button;         // 0x08b30
	embed<Button> map_button;          // 0x09204
	embed<Button> civilopedia_button;  // 0x098d8
	embed<Button> navigator_buttons[8]; // 0x09fac: previous city, the cities' mode, next city, previous unit, the units' mode, next unit, the group's move, the like units' move
	// The buttons that open the diplomacy, espionage, palace, victory
	// status and spaceship screens and a new game (main_gui_button_press's
	// 1 to 6).
	embed<Button> screen_buttons[6];   // 0x0d64c
	embed<Button> button_ff44;         // 0x0ff44, closed with them by main_gui_close [what: not known]
	// Its fonts of 12 and 16 points (font_get's, as main_gui_start
	// opens it).
	gaddr<DrawingFont> font_12; // 0x10618
	gaddr<DrawingFont> font_16; // 0x1061c
	gaddr<DrawingFont> fonts_12[3];    // 0x10620, three more of 12 points [what: not known]
	uint32_t saved_cursor;             // 0x1062c, the cursor before main_gui_open_progress's wait cursor
	int32_t next_message;              // 0x10630, the slot of the log's next message, 0 to 11
	int32_t end_turn_alerts;           // 0x10634, the times the unit box prompted the end of the turn in a row, which sound the first three (main_gui_draw_unit_box)
	int32_t city_mode;                 // 0x10638, the navigator's cities' mode, 0 or 1
	// The id of the selected unit as it last painted (-1 for none), and of
	// the unit its status panel's picture shows: -1 from a change of the
	// selected unit, which the picture's drawing sets again.
	int32_t painted_unit;              // 0x1063c
	int32_t unknown_10640;             // 0x10640, -1 as main_gui_create_command_buttons makes its buttons [what: not known]
	int32_t picture_unit;              // 0x10644
	int32_t like_units;                // 0x10648, the group's move takes the units of its type only
	// Whether the pointer was and is on the end of the turn's box of the
	// status panel (its mouse's move), which draws the box anew as it
	// changes.
	int32_t end_turn_hovered;          // 0x1064c
	int32_t end_turn_hover;            // 0x10650
	int32_t end_turn_picture;          // 0x10654, the unit box's picture of the end of the turn, image 39 + it: 0 waiting, 1 the prompt off, 2 on (main_gui_draw_unit_box); 1 as its navigator's buttons are made
	int32_t unit_mode;                 // 0x10658, the navigator's units' mode, 0 or 1
	// The places of the log's messages, the newest first, and the next of
	// them that Shift-J jumps to (message_log_jump); by slot, their times.
	int32_t message_x[12];             // 0x1065c
	int32_t message_y[12];             // 0x1068c
	int32_t jump_at;                   // 0x106bc
	uint32_t message_time[12];         // 0x106c0, timeGetTime's as it was added
	// By slot, the player who sent a chat message (0 to 31), or the colour
	// of another (message_log_add's, negative); -1 for none.
	int32_t message_from[12];          // 0x106f0
	uint8_t navigator[0x11238 - 0x10720]; // 0x10720, the map's navigator (C3X's Navigator_Data), a map view (map_view.h): its 4 points at its 0x18 or its 0x2d0
	uint32_t refresh_flags;            // 0x11238, bit 0 set when the animator refreshes the map
	// The popup a notice's action is run with (main_gui_click_players_panel):
	// a popup (popup_construct's, 0x2134 bytes) and a form after it at its
	// 0x2138, of its own vtables (the constructor's 0x005588c1).
	embed<GamePopup> notice_window; // 0x1123c
	// The progress window that main_gui_open_progress opens
	// (civ3/engine/progress_window.cpp; its last field at 0x618).
	embed<ProgressWindow> progress; // 0x138f0
	// The players' panel's toggle of its rows and a box beside it [what:
	// not known], each a RECT (main_gui_lay_out_players_panel).
	int32_t players_toggle[4];         // 0x13f18
	int32_t players_box_13f28[4];      // 0x13f28
	int32_t navigator_rect[4];         // 0x13f38, where it draws it
	uint8_t pad7[0x13f58 - 0x13f48];
	int32_t unknown_13f58[4];          // 0x13f58, a square of 25 pixels inside its second box's corner, as main_gui_create_command_buttons sets it [what: not known]
	// Its eight rows' marks, which a click toggles (mp_player_marks), each a
	// RECT; their other boxes at 0x14058.
	int32_t players_marks[8][4];       // 0x13f68
	int32_t status_left;               // 0x13fe8, the unit's status panel (C3X's Unit_Status_Rect)
	int32_t status_top;                // 0x13fec
	int32_t status_right;              // 0x13ff0
	int32_t status_bottom;             // 0x13ff4
	// The other six of the seven boxes that main_gui_place_boxes places
	// (the status panel is the first), each its left, top, right and bottom.
	int32_t boxes[6][4];               // 0x13ff8
	int32_t players_rows[8][4];        // 0x14058, beside the marks [what: not known]
	// The game's end's picture (Art\interface\gameEnd.pcx) and the player
	// list's divider [guess: a line one pixel wide], sprites of 0x2c bytes.
	embed<Sprite> game_end_image;      // 0x140d8
	embed<Sprite> player_list_divider; // 0x14104
	embed<Sprite> images[252]; // 0x14130, its sprites, 0x2c bytes each: the buttons' alpha first
	embed<EngineTimer> timer;          // 0x16c80, reset by the pointer handlers
	embed<EngineTimer> second_timer;   // 0x16cb0
	NoticeAction notice_action;            // 0x16ce0
	embed<CommandButton> command_buttons[42]; // 0x16ce4
};
static_assert(offsetof(MainGuiLayout, unknown_584) == 0x584);
static_assert(offsetof(MainGuiLayout, open) == 0x585);
static_assert(offsetof(MainGuiLayout, labels) == 0x1294);
static_assert(offsetof(MainGuiLayout, menu_tooltip) == 0x2cfc);
static_assert(offsetof(MainGuiLayout, civilopedia_tooltip) == 0x2e00);
static_assert(offsetof(MainGuiLayout, loaded_cycle_buttons) == 0x2f0c);
static_assert(offsetof(MainGuiLayout, loaded_next_turn) == 0x331c);
static_assert(offsetof(MainGuiLayout, loaded_global_warming) == 0x3524);
static_assert(offsetof(MainGuiLayout, loaded_boxes) == 0x3628);
static_assert(offsetof(MainGuiLayout, loaded_menu_buttons) == 0x3c40);
static_assert(offsetof(MainGuiLayout, loaded_player_list_arrows) == 0x3e48);
static_assert(offsetof(MainGuiLayout, loaded_player_list_bar) == 0x4154);
static_assert(offsetof(MainGuiLayout, loaded_player_list_parts) == 0x4258);
static_assert(offsetof(MainGuiLayout, loaded_labels) == 0x435c);
static_assert(offsetof(MainGuiLayout, loaded_buttons) == 0x4460);
static_assert(offsetof(MainGuiLayout, unit_actions) == 0x4870);
static_assert(offsetof(MainGuiLayout, advisors_button) == 0x845c);
static_assert(offsetof(MainGuiLayout, map_button) == 0x9204);
static_assert(offsetof(MainGuiLayout, civilopedia_button) == 0x98d8);
static_assert(offsetof(MainGuiLayout, navigator_buttons) == 0x9fac);
static_assert(offsetof(MainGuiLayout, city_mode) == 0x10638);
static_assert(offsetof(MainGuiLayout, like_units) == 0x10648);
static_assert(offsetof(MainGuiLayout, unit_mode) == 0x10658);
static_assert(offsetof(MainGuiLayout, navigator) == 0x10720);
static_assert(offsetof(MainGuiLayout, refresh_flags) == 0x11238);
static_assert(offsetof(MainGuiLayout, navigator_rect) == 0x13f38);
static_assert(offsetof(MainGuiLayout, messages) == 0x590);
static_assert(offsetof(MainGuiLayout, screen_buttons) == 0xd64c);
static_assert(offsetof(MainGuiLayout, font_12) == 0x10618);
static_assert(offsetof(MainGuiLayout, notice_window) == 0x1123c);
static_assert(offsetof(MainGuiLayout, players_toggle) == 0x13f18);
static_assert(offsetof(MainGuiLayout, players_marks) == 0x13f68);
static_assert(offsetof(MainGuiLayout, players_rows) == 0x14058);
static_assert(offsetof(MainGuiLayout, next_message) == 0x10630);
static_assert(offsetof(MainGuiLayout, message_x) == 0x1065c);
static_assert(offsetof(MainGuiLayout, message_from) == 0x106f0);
static_assert(offsetof(MainGuiLayout, progress) == 0x138f0);
static_assert(offsetof(MainGuiLayout, status_left) == 0x13fe8);
static_assert(offsetof(MainGuiLayout, status_bottom) == 0x13ff4);
static_assert(offsetof(MainGuiLayout, game_end_image) == 0x140d8);
static_assert(offsetof(MainGuiLayout, player_list_divider) == 0x14104);
static_assert(offsetof(MainGuiLayout, images) == 0x14130);
static_assert(offsetof(MainGuiLayout, timer) == 0x16c80);
static_assert(offsetof(MainGuiLayout, second_timer) == 0x16cb0);
static_assert(offsetof(MainGuiLayout, notice_action) == 0x16ce0);
static_assert(offsetof(MainGuiLayout, command_buttons) == 0x16ce4);

struct MainGui : View<MainGui, MainGuiLayout> {
	using View::View;
	CIV3_FIELDS(form, notice, notice_mood, notice_advisor, progress_open, toggle_hovered, players_expanded, boxes_placed, unknown_584, open, notice_shown, unknown_587, mark_hovered, units_control, messages, next_message, message_x, message_y, jump_at, message_time, message_from, notice_window, progress, players_toggle, players_box_13f28, labels, menu_tooltip, civilopedia_tooltip, loaded_cycle_buttons, loaded_next_turn, loaded_global_warming,
	            loaded_boxes, loaded_menu_buttons, loaded_player_list_arrows, loaded_player_list_bar,
	            loaded_player_list_parts, loaded_labels, loaded_buttons, unit_actions, advisors_button, menu_button,
	            map_button, civilopedia_button, navigator_buttons, screen_buttons, button_ff44, font_12, font_16, fonts_12, saved_cursor, end_turn_alerts, city_mode, painted_unit, unknown_10640, picture_unit, like_units, end_turn_hovered, end_turn_hover, end_turn_picture, unit_mode, navigator, refresh_flags, navigator_rect, unknown_13f58, players_marks, status_left, status_top, status_right, status_bottom, boxes, players_rows, game_end_image,
	            player_list_divider, images, timer, second_timer, notice_action, command_buttons)

	// A sprite of `images`, by its index.
	static constexpr uint32_t sprite_size = 0x2c;
	Sprite image(uint32_t k) const { return images()[k]; }
	// The command buttons' pictures: three rows (normal, under the mouse,
	// pressed [C3X's]) of all 59 commands', from the orders' first; and the
	// buttons' alpha.
	static constexpr uint32_t command_row = 59, command_images = 60, alpha_image = 0;
	// The other pictures that main_gui_load_art cuts, by their first index:
	// the menu buttons' third column, the console's buttons, the x_cycle
	// buttons (eight parts, each of the four pictures), the next turn's
	// states and their alpha, the menu buttons' alpha and their first two
	// columns, the boxes, the global warming's states and the player list's
	// pieces.
	static constexpr uint32_t menu_third_images = 1, console_images = 4, cycle_images = 7, next_turn_images = 39,
	                          next_turn_alpha_images = 42, menu_alpha_images = 45, menu_first_images = 48,
	                          menu_second_images = 51, box_images = 54, global_warming_images = 237,
	                          player_list_images = 240;
	// The buttons' indexes that main_gui_button_press takes past the
	// command buttons' (C3X's Main_GUI_Buttons), from the map's.
	static constexpr int32_t first_button = 0x2a;
};

CIV3_GLOBAL(the_main_gui, main_gui, MainGui);

namespace ui {

void main_gui_show_notice(rc::Cpu& c, MainGui gui, gaddr<const char> key, NoticeAction action);
int32_t unit_id_list_append(rc::Cpu& c, UnitIdList list, int32_t id);
UnitIdNode unit_id_node_delete(rc::Cpu& c, UnitIdNode node, uint32_t flags);
UnitIdList unit_id_list_delete(rc::Cpu& c, UnitIdList list, uint32_t flags);


// A map message's methods (civ3/ui/map_messages.cpp): its show above
// (x, y) of the script's text under `key`, waiting out its first second
// where `wait` asks (0x004d7810); its drawing on `surface`, shaded from the
// screen's surface `screen` (0x004d7d40); its place on the screen, which it gives
// (0x004d7dc0); and its timer's callbacks, the first second's end
// (0x004ee500) and its time's restart (0x004ee4e0).
// A map message made (0x004ee490): its timer, not waiting, lowered or on the
// screen, no text, no font, its colours, flags and tile -1.
MapMessage map_message_construct(rc::Cpu& c, MapMessage self);
void map_message_show(rc::Cpu& c, MapMessage self, int32_t x, int32_t y, gaddr<const char> key, uint8_t wait);
void map_message_draw(rc::Cpu& c, MapMessage self, Surface surface, Surface screen);
gaddr<int32_t> map_message_rect(rc::Cpu& c, MapMessage self);
uint32_t map_message_first_second(rc::Cpu& c, MapMessage message);
uint32_t map_message_time_restart(rc::Cpu& c, MapMessage message);

// A message of the script's `key` shown on the map at (`x`, `y`)
// (0x004ed220), with the sound 0x17: in the first slot that
// shows none or whose message has been shown its time (that one hidden
// first); none where all 50 show one still. `flag` is the show's
// (map_message_show) [guess: whether it centres the map on it].
void main_screen_map_message(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, gaddr<const char> key,
                             int32_t flag);

// A right click on the tile (`x`, `y`) at (`sx`, `sy`) on the screen
// (0x004ea210): with Shift on a city that the screen player
// owns, its production's menu; else the tile's menu where it has such a
// city or a unit that the player sees or is in contact with, its info
// otherwise. Then the map's drag state is reset (right_click_menu_scroll).
void main_screen_right_click_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t sx, int32_t sy);

// The unit the cycle selects next (0x004dbd70, C3X's
// Main_Screen_Form_find_next_unit_for_cycling): from the cursor on, round
// the list once, the first of the screen player's units that can move
// (unit_can_move), or none, completed_unit_cycle set where it went round.
// Outside a network game, where the unit is not on the screen, the map's
// messages are waited out and, unless the debug bits say not to, the
// animator waits 300 ms. Of a unit that escorts others, the one at the end
// of its escort chain.
Unit main_screen_next_unit(rc::Cpu& c, MainScreen self);

// The list of the screen player's units that cycle built anew (0x004dbfc0,
// C3X's Main_Screen_Form_assemble_selectable_units): from the
// middle of the tiles shown, the nearest unit not yet listed, then the one
// nearest to it, and so on; units that can bombard first, measured by
// map_distance_x, the others by the x difference wrapped by hand.
void main_screen_assemble_units(rc::Cpu& c, MainScreen self);
// A civilization destroyed (0x004dce90), as the screen's player hears of
// it: a popup for its killer, else a summary (civ3/ui/main_screen.cpp).
void main_screen_civ_destroyed(rc::Cpu& c, MainScreen self, int32_t dead, int32_t killer);

// Another player's wonder begun, as the travelers report it (civ3/game/city_wonders.cpp).
void main_screen_wonder_started(rc::Cpu& c, MainScreen self, int32_t player, int32_t building);

// `unit` selected (0x004dba70, C3X's
// Main_Screen_Form_set_selected_unit), or none; nothing for the selected
// one, or one that moves with others in a network game. The selection's
// fields reset, a mode's target redone, the units' control refreshed and
// the map centred on it where it is off the screen. The cycle's cursor then
// goes to the unit's node, or with `regroup` the unit's id moves ahead of
// the first unit on its tile.
void main_screen_select_unit(rc::Cpu& c, MainScreen self, Unit unit, uint32_t regroup);
// The person's turn on the screen, its units selected and their turns
// played until the turn no longer waits for its end or the game quits, then
// its units' orders carried out (0x004dfb90).
void main_screen_end_human_turn(rc::Cpu& c, MainScreen self);

// Whether the screen player abandons `city` for a unit of `type` that takes
// its last citizen (0x004da120): the script's ABANDONBASE
// popup with the city's and the type's names, shown on the stack; its
// choice.
int32_t main_screen_confirm_population_unit(rc::Cpu& c, MainScreen self, int32_t type, City city);

// The debug key's popup (Shift+F1 with the debug bits' 4; 0x004e3680):
// the unit to create, of a type the scenario has, with its
// buttons All (a toggle [guess]), Player (main_screen_choose_player) and
// Experience (a popup of the four levels), shown again after each; then the
// create-unit mode (12) at the tile under the mouse. On the stack, with its
// inline destructor, or its called one where it was cancelled.
void main_screen_debug_key(rc::Cpu& c, MainScreen self);
// Its Player button's popup (0x004e3370): the nouns of the players in the
// game from `first` on, `chosen` the default where it is one; the player
// picked, or -1.
int32_t main_screen_choose_player(rc::Cpu& c, MainScreen self, int32_t chosen, int32_t first);
// The clean map's preferences' popup (Ctrl-N, 0x004ec5a0).
void main_screen_clean_map_popup(rc::Cpu& c, MainScreen self);
// The clean map turned on or off; and the game menu's load.
void main_screen_toggle_clean_map(rc::Cpu& c, MainScreen self);
void main_screen_load_game(rc::Cpu& c, MainScreen self);
// The popup of the cities the screen's player knows of (L, 0x004ecbd0); the
// one picked is centred on.
void main_screen_cities_popup(rc::Cpu& c, MainScreen self);
// The popup of the cities `u` can go to (main_screen_go_to_city's,
// 0x004eb9c0); the one picked is its go-to's end, or an air unit's base.
void main_screen_go_to_city_popup(rc::Cpu& c, MainScreen self, Unit u);

// A key the main screen takes (0x004e05f0, C3X's
// Main_Screen_Form_handle_key_down): `ch` its character, `key` its virtual
// key with the modifiers' bits 0x10000 (Shift, whose letters are upper
// case) and 0x20000 (Ctrl: Ctrl+S saves, Ctrl+Q retires). 1.
int32_t main_screen_key_down(rc::Cpu& c, MainScreen self, int32_t ch, int32_t key);

// What the mode does at the tile (`x`, `y`) that it was clicked on
// (0x004e6db0, C3X's Main_Screen_Form_perform_action_on_tile):
// a command of the selected unit, or in a network game the message that
// asks the host for it, by `mode`; without a unit, the debug key's unit
// created (12) or the city's 0x1d8 (20) or 0x4bdf10 (21) [guess: its rally
// point]. The units' control refreshed after each that did something.
void main_screen_perform_action(rc::Cpu& c, MainScreen self, int32_t mode, int32_t x, int32_t y);

// The menu of the tile (`x`, `y`) that was right-clicked at (`sx`, `sy`)
// on the screen (0x004e8850, C3X's
// Main_Screen_Form_open_right_click_menu), opened on the menu bar's context
// menu, and what its item chosen does: Terrain Info; where the units there
// show, the units, ordered, with Wake All, Fortify All and Wake Transported
// for more than one of the player's; for a city of the player's (or with the
// debug bits' 8), its items; and the Civilopedia's entries of the units'
// types. A unit of the player's chosen with Shift held is selected and the
// menu opened again.
void main_screen_open_right_click_menu(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t sx, int32_t sy);

// The info box of the tile at (`sx`, `sy`) on the screen for `player`
// (0x005aa820, C3X's open_tile_info, on the form tile_info):
// art\TileInfo.pcx as its picture, a window of 256 by 173 beside the tile
// (kept on the screen), its close button; where the player has explored
// the tile or the debug bits show everything, the tile drawn with its
// yields (food and commerce, then shields), its terrain (or landmark) and
// the resource the player sees; else the label 0x548 [guess: unexplored];
// with the debug bits' 4, the tile's place. Then it runs as a modal window.
void open_tile_info(rc::Cpu& c, Form self, int32_t sx, int32_t sy, int32_t player);

// What the unit command `command` does for `unit`, or for none the
// selected unit (0x004daa70, C3X's
// Main_Screen_Form_issue_command): nothing in a network game for a unit
// whose 0x248 names one or that a battle holds (0); nothing where the unit
// cannot carry it out (0); else by the command's word, an order, a special
// action, a worker's job, an air mission or an automatic order, carried out
// at once or its mode for a tile entered. 1 but for a command of a word it
// does not know (0).
uint8_t main_screen_issue_command(rc::Cpu& c, MainScreen self, uint32_t command, Unit unit);

// The upgrade of all the screen player's units of `type` that can upgrade
// (0x004de8b0, C3X's Main_Screen_Form_upgrade_all_units): the
// game's popup's NO_UNITS_TO_UPGRADE_ALL where none can, its
// NO_GOLD_TO_UPGRADE_ALL where they cost more than the treasury, else the
// script's UPGRADE_ALL (the type, how many and the cost) on a popup on the
// stack, whose first choice upgrades each, the selected one selected again
// outside a network game.
void main_screen_upgrade_all_units(rc::Cpu& c, MainScreen self, int32_t type);

// The message log's (civ3/ui/message_log.cpp): a message at a place, the
// jump to the places, and its progress window stepped and opened.
void message_log_add(rc::Cpu& c, MainGui self, gaddr<const char> text, int32_t x, int32_t y);
// (0x00554050) A chat's line of a network game (the game poll's kind chat):
// `text` in the next slot as it is, its player and time, and the interface
// refreshed; unlike message_log_add it compares nothing and has no place.
void message_log_add_chat(rc::Cpu& c, MainGui self, gaddr<const char> text, int32_t player);
void message_log_jump(rc::Cpu& c, MainGui self);
void message_log_progress(rc::Cpu& c, MainGui self, uint32_t step, gaddr<const char> text);
void message_log_begin_progress(rc::Cpu& c, MainGui self, uint32_t steps, int32_t where, DrawingFont font);
// A button of the main screen's interface pressed (0x005577f0,
// C3X's Main_GUI_handle_button_press): below 0x2a a command
// button, whose command is issued (in a network game sent for the commands
// that need no tile); above, the interface's own (MainGui::first_button
// on): the map's navigator, the diplomacy, espionage [guess], palace,
// victory, spaceship screens, 0x558700 [guess: the game's menu], the
// menu, the Civilopedia, the advisors, the navigator's cities and units
// and their modes, and the group's moves.
void main_gui_button_press(rc::Cpu& c, MainGui self, int32_t button);

// The group's moves' buttons back to their own pictures.
void main_gui_reset_group_buttons(rc::Cpu& c, MainGui self);
// Its boxes placed on the screen (0x00557720), and its progress window
// opened (0x005584f0).
void main_gui_place_boxes(rc::Cpu& c, MainGui self);
void main_gui_close(rc::Cpu& c, MainGui self, uint8_t whole);
void main_gui_left_up(rc::Cpu& c, MainGui gui, int32_t x, int32_t y);
void main_gui_draw_messages(rc::Cpu& c, MainGui gui);
MainGui main_gui_construct(rc::Cpu& c, MainGui gui);
void main_gui_start(rc::Cpu& c, MainGui gui);
void main_gui_make_menu_buttons(rc::Cpu& c, MainGui gui);
void main_gui_make_navigator_buttons(rc::Cpu& c, MainGui gui);
void main_gui_lay_out_players_panel(rc::Cpu& c, MainGui gui);
void main_gui_click_players_panel(rc::Cpu& c, MainGui gui, int32_t x, int32_t y);
void main_gui_click_map(rc::Cpu& c, MainGui gui, int32_t x, int32_t y);
void main_gui_left_down(rc::Cpu& c, MainGui gui, int32_t x, int32_t y);
void main_gui_mouse_move(rc::Cpu& c, MainGui gui, int32_t x, int32_t y);
void main_gui_draw_navigator(rc::Cpu& c, MainGui gui, Surface surface, int32_t x, int32_t y, uint32_t mode, uint8_t redraw);
void main_gui_clear_panel(rc::Cpu& c, MainGui gui);
void main_gui_paint(rc::Cpu& c, MainGui gui);
void main_gui_open_menu_buttons(rc::Cpu& c, MainGui gui);
void main_gui_left_released(rc::Cpu& c, MainGui gui, int32_t x, int32_t y);
MainGui main_gui_delete(rc::Cpu& c, MainGui gui, uint32_t flags);
MainGui main_gui_delete_from_surface(rc::Cpu& c, Surface surface, uint32_t flags);
// Its command buttons made for its layout (0x005518c0), all 42 reset
// (0x00551890), and toggling the command bar layout (0x0047a880).
void main_gui_reset_commands(rc::Cpu& c, MainGui self);
void main_gui_create_command_buttons(rc::Cpu& c, MainGui self);
void units_control_toggle(rc::Cpu& c, MainGui self, int32_t mode);
void main_gui_open_progress(rc::Cpu& c, MainGui self, int32_t steps, UiRect rect, DrawingFont font);
// The command buttons set up for the selected unit (0x00550bb0,
// C3X's Main_GUI_set_up_unit_command_buttons): all 42 closed,
// then those of its type's commands that it can carry out now, in three
// rows of 14, each centred: the orders at the bottom, the special actions,
// workers' actions and air missions above, and with the preferences' bit
// 0x10000000 the automatic orders at the top; each with its command, text,
// pictures and tooltip, opened.
void main_gui_set_up_command_buttons(rc::Cpu& c, MainGui self);
// The command of a word of a unit type's actions and a bit index in it.
uint32_t main_gui_command_at(rc::Cpu& c, MainGui self, uint32_t w, int32_t k);
// The tooltip of a command button, in temp_str.
gaddr<char> main_gui_command_tooltip(rc::Cpu& c, MainGui self, int32_t slot);

// A click at (`x`, `y`) in the unit's status panel (0x00555f80,
// C3X's Main_GUI_handle_click_in_status_panel): in its upper
// half, on the selected unit's picture or one of the units it carries,
// that one woken and selected where it has moves left and is in no army;
// in its lower half, the box of the turn's end (drawn pressed) ends the
// turn where the turn waits for it or in a network game, and a click
// elsewhere centres the map on the selected unit.
void main_gui_click_status_panel(rc::Cpu& c, MainGui self, int32_t x, int32_t y);
// The screen player's password changed (Ctrl+P), in a hotseat or email game.
void player_change_password(rc::Cpu& c, Player self);
// The selected unit's picture on its status panel, `unit` drawn still or
// the selected unit's icon.
void main_gui_draw_unit_picture(rc::Cpu& c, MainGui self, Unit unit);
// The selected unit and the units it carries in a row on its status panel.
void main_gui_draw_passengers(rc::Cpu& c, MainGui self);
// A unit's strengths and moves as its status panel shows them, into `text`.
void main_gui_unit_strengths(rc::Cpu& c, MainGui self, gaddr<char> text, Unit unit);
// Its screens' buttons and the navigator's opened where the game has them.
void main_gui_open_buttons(rc::Cpu& c, MainGui self);
void main_gui_draw_unit_box(rc::Cpu& c, MainGui self);
// Its multiplayer players' panel (0x00552340): the notice's advisor, the
// panel with the screen player's row or a row of each player in the game,
// the turn's progress bar and the game's clock.
void main_gui_draw_players_panel(rc::Cpu& c, MainGui self);

// The city site's border of the selected unit, once since the map was
// last drawn anew (civ3/ui/main_screen_city_site.cpp).
void main_screen_draw_city_site(rc::Cpu& c, MainScreen self);
// Where the tile (x, y) is drawn on the screen (0x004e3b10,
// C3X's Main_Screen_Form_tile_to_screen_coords), into `sx` and `sy`: half a
// tile of the zoom a step from the first tile shown (the short way round
// on a map that wraps), less the middle tile's place within its half tile.
void main_screen_tile_to_point(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, gaddr<int32_t> sx,
                               gaddr<int32_t> sy);

// The unit the screen shows on the tile (x, y) (0x004e3e90,
// C3X's Main_Screen_Form_find_visible_unit), but `except`, or none: one
// that moves or fights [guess] or is animated so, or the screen player's
// selected one that is not automated, at once; else of the units its
// player sees (or all by the debug bits' 8) outside armies and transports,
// the best defender (fighter::prefer_defender by its defence, fortification
// bonus and hit points) of each class, the sea's first on water and the
// land's first on land.
Unit main_screen_unit_at(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, Unit except);

// The screen's shake (0x004f0660): a call moves the map's
// picture by `rand() % 4 - 2` in x and in y, the next moves it back, on the
// main screen's surface and the window's [guess] (StretchBlt).
void screen_shake(rc::Cpu& c);

// The cities' boxes on the map (0x004e5580, C3X's
// Main_Screen_Form_draw_city_hud), on `surface` (the screen's own for
// none), unless the advisors are shown: of each city whose tile the
// screen's player has explored (all by the debug bits' 8) and that is on
// the screen (or in the map's first column), its name (with the civ's
// adjective by the preferences' 0x200000) and, for the player's own or
// with the debug bits' 8, the turns it takes to grow and its production
// with the turns it takes; a box of its owner's colour with its size
// (shadowed by the preferences' 0x2000000), coloured by its growth, and
// framed for the governor's settings, its icon (city_has_hud_icon), and
// its harbour's, airport's and, for the screen's player, barracks' icons.
void main_screen_draw_city_hud(rc::Cpu& c, MainScreen self, Surface surface);

// The unit id `id` in a new node of the list after `after`, where that
// has a next node, else at the end. The list's count.
int32_t unit_id_list_insert_after(rc::Cpu& c, UnitIdList list, int32_t id, UnitIdNode after);
// A node of `id` before the node `before`, or at the front where it is none
// or the first (0x004edd40); gives the count.
int32_t unit_id_list_insert(rc::Cpu& c, UnitIdList list, int32_t id, UnitIdNode before);

// A goody hut's outcome told to the screen's player (0x004dcaf0,
// civ3/ui/main_screen_hut.cpp, cdecl with the screen first): by
// hut_outcome's `kind`, gold, maps, a city, nothing, settlers, mercenaries,
// a tech (`value` its name, `extra` its index) or barbarians, each with the
// hut's barbarian tribe.
void main_screen_hut_message(rc::Cpu& c, MainScreen self, int32_t player, int32_t x, int32_t y, int32_t tribe, int32_t kind,
                             Word value, int32_t extra);
// The main screen's tiles to redraw (civ3/ui/main_screen_tiles.cpp): the
// bounds of the tiles changed extended to (x, y); the tile at (x, y) added
// last to its list to redraw (map_list).
void main_screen_extend_dirty(rc::Cpu& c, MainScreen self, int32_t x, int32_t y);
void main_screen_redraw_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y);
// The list's insert (MSVC's vector::insert(position, n, value) of its
// 4-byte places): n copies of *value before `position`, the list grown to
// its size plus the larger of its size and n where it has no room, the old
// places' destructor (-1 words) run before their block is deleted.
void place_vector_insert(rc::Cpu& c, MapRedrawList vector, gaddr<Point16> position, uint32_t n, gaddr<uint32_t> value);

// The screen's player's popup that `city` needs `building` to grow
// (0x004dd530, civ3/game/city_growth.cpp).
void main_screen_needs_improvement(rc::Cpu& c, MainScreen self, City city, int32_t building);

// The mode of a command that takes a tile (MainScreen::mode) and its cursor
// (0x004d8620): the cursor sprite of the mode, with its hot spot at (x, y),
// or the arrow for mode 0. Mode 5's cursor is shown over the mode before it,
// which MainScreen::mode_5 says and which keeps its own.
void main_screen_mode_cursor(rc::Cpu& c, MainScreen self, int32_t mode, int32_t x, int32_t y);
// A mode entered (0x004d8790), with its cursor, `target` [guess: the range
// of its target, or -1] and the target of the tile under the mouse where it
// is off the map (main_screen_tile_from_point's 1); or one of a range
// around (x, y) (0x004d8690), which the map shows.
void main_screen_set_mode(rc::Cpu& c, MainScreen self, int32_t mode, int32_t target);
void main_screen_set_mode_range(rc::Cpu& c, MainScreen self, int32_t mode, int32_t range, int32_t x, int32_t y);

// What main_screen_issue_command hands its commands to
// (civ3/ui/main_screen_orders.cpp), each for `u` where it can carry it out
// (units::can_perform_command): boarding a transport the player picks;
// the workers' barricade, airfield, outpost, radar tower and irrigation,
// their automation and joining a city; the air missions' modes, the
// interception and the rebase; the sentry; the bombardment's mode; a road
// or railroad to a tile, the automatic jobs and air missions; the go-to of
// a city; the unit's name.
void main_screen_load(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_build_barricade(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_build_airfield(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_build_outpost(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_build_radar_tower(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_irrigate(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_automate(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_join_city(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_bombing(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_recon(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_precision_strike(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_intercept(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_rebase(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_sentry_wait(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_auto_bombard(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_road_to_tile(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_railroad_to_tile(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_auto_trade_routes(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_auto_irrigate(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_auto_clear_forest(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_auto_clear_swamp(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_auto_clear_pollution(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_auto_city_actions(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_auto_save_city_tiles(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_auto_save_tiles(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_auto_air_bombard(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_auto_precision_strike(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_go_to_city(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_rename_unit(rc::Cpu& c, MainScreen self, Unit u);
// The automation of a worker of its nearest city's jobs (0x004e2f70): of a
// type of the AI's strategy bit 12 [guess: a worker], for a city of its
// owner on its landmass; `save_tiles` its status bit 0x10.
void main_screen_auto_city_jobs(rc::Cpu& c, MainScreen self, Unit u, uint8_t save_tiles);

// The commands that ask first or show what they did
// (civ3/ui/main_screen_confirm.cpp): the fortification (its animation, or in a
// network game the queue's), the screen player's confirmations of a disband,
// a sacrifice and an upgrade (whether to go on), and the selected unit's
// founding of a city with the name the player gives it, which must be no
// other city's.
void main_screen_fortify(rc::Cpu& c, MainScreen self, Unit u);
uint8_t main_screen_confirm_disband(rc::Cpu& c, MainScreen self, Unit u);
uint8_t main_screen_confirm_sacrifice(rc::Cpu& c, MainScreen self, Unit u);
uint8_t main_screen_confirm_upgrade(rc::Cpu& c, MainScreen self, Unit u);
void main_screen_found_city(rc::Cpu& c, MainScreen self);

// The view of the map (civ3/ui/main_screen_view.cpp): whether the tile (x, y)
// of the diagonal grid (or the unit's) is shown, `margin` tiles inside the
// tiles shown; the tile under the point (sx, sy) of the map into `tile_x`
// and `tile_y`, and 1 where it is off the map (0 on it, 0x004e3d69); the
// tile shown, the map centred on it where it was not (1 then); the map
// centred on a tile, but under a network game's city screen unless
// `always`; and a scroll's step at the scroll speed and zoom.
uint8_t main_screen_tile_on_screen(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t margin_x, int32_t margin_y);
uint8_t main_screen_unit_on_screen(rc::Cpu& c, MainScreen self, Unit u, int32_t margin_x, int32_t margin_y);
uint8_t main_screen_tile_from_point(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy, gaddr<int32_t> tile_x,
                                    gaddr<int32_t> tile_y);
uint8_t main_screen_show_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y);
void main_screen_center_on(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t unread, int32_t force, uint8_t always);
void main_screen_tile_size(rc::Cpu& c, MainScreen self, gaddr<int32_t> width, gaddr<int32_t> height);
// The view's top left at the pixel (px, py) of the map, its scroll
// (0x004df700, which stores them at 0x004df721 and 0x004df727), kept on it
// but under the city screen; the tiles shown set and the map redrawn where
// it moved, or with `force`. Its third argument is not read.
void main_screen_scroll_to(rc::Cpu& c, MainScreen self, int32_t px, int32_t py, int32_t unused, uint8_t force);
// The mode ended (0x004df510): the arrow, the target of the tile under the
// mouse where it is off the map (main_screen_tile_from_point's 1) and the
// range taken off the map; whether the mode's target is the tile (x, y) for
// the selected unit, in goto_shown (0x004dc2a0, 0 without a mode or unit);
// and the cursor of that, with the target's marker drawn on the tile under
// the mouse (0x004dc480).
void main_screen_mode_reset(rc::Cpu& c, MainScreen self);
uint8_t main_screen_mode_target(rc::Cpu& c, MainScreen self, int32_t x, int32_t y);
void main_screen_mode_path(rc::Cpu& c, MainScreen self);
// The turn's helpers: the turn skipped of each of `player`'s units; whether
// a person plays `player` and its scenario's leader still sits out this turn
// (biq::Leader::skip_first_turn); the units' 0x24c and the cycle's list
// cleared; the preferences screen run (preferences_run) and the interface
// refreshed; the input's timer reset; the main screen destroyed.
void main_screen_skip_units(rc::Cpu& c, MainScreen self, int32_t player);
uint8_t main_screen_player_sits_out(rc::Cpu& c, MainScreen self, int32_t player);
void main_screen_reset_units(rc::Cpu& c, MainScreen self);
void main_screen_preferences(rc::Cpu& c, MainScreen self);
void input_pause(rc::Cpu& c);
// The map scrolled at its edges under the pointer (0x004de430), and the
// input timer's tick (0x004de5c0), which input_resume sets it to call.
void main_screen_edge_scroll(rc::Cpu& c, MainScreen self);
void input_tick(rc::Cpu& c);
// (0x004dd740) A network game's tick of the main screen, as the game poll's
// animations run it: input_tick's blink of the selected unit where the turn
// waits with no unit selected and no modal window open, without input_tick's
// tests of the game and with the screen's own interface and animator; then
// the sound stopped and the animations run.
void main_screen_mp_tick(rc::Cpu& c, MainScreen self);
// The input timer started again; the main screen left for the menu; and the
// map view to be drawn anew.
void input_resume(rc::Cpu& c);
uint32_t main_screen_leave(rc::Cpu& c, MainScreen self);
void request_redraw(rc::Cpu& c);
void main_screen_destroy(rc::Cpu& c);

// What the clicks and keys have the units do (civ3/ui/main_screen_actions.cpp):
// a step of `u` in `direction` (map_neighbor_index's), the screen player
// asked to confirm a war, and told why it was not taken (0 for no
// direction, else 1); the bombardment or precision strike (mode 0x21) a
// mode's click orders at (x, y); the road, railroad or colony to a tile of
// its landmass (modes 0x11 to 0x13); the debug key's new unit at (x, y); the
// group's move or go-to toward (x, y), with the units of its tile and class
// (of its type with `like`), and its air units' rebase; the map redrawn
// where the tiles shown hold (x, y), and where the screen player has
// explored that tile.
uint8_t main_screen_move_unit(rc::Cpu& c, MainScreen self, Unit u, int32_t direction, uint32_t no_ask);
void main_screen_unit_action(rc::Cpu& c, MainScreen self, Unit u, int32_t x, int32_t y, int32_t mode);
void main_screen_unit_target(rc::Cpu& c, MainScreen self, Unit u, int32_t x, int32_t y, int32_t mode);
uint8_t main_screen_create_unit(rc::Cpu& c, MainScreen self, int32_t x, int32_t y);
void main_screen_join(rc::Cpu& c, MainScreen self, Unit u, int32_t x, int32_t y, uint8_t like);
void main_screen_join_air(rc::Cpu& c, MainScreen self, Unit u, int32_t x, int32_t y, uint8_t like);
void main_screen_draw_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, int32_t unused_a, int32_t unused_b);
void main_screen_redraw_explored_tile(rc::Cpu& c, MainScreen self, int32_t x, int32_t y);

// Its small methods and slots (civ3/ui/main_screen_slots.cpp): its deleting
// destructor (0x004df330) and the right-click menu's (0x004d7ad0); the
// mouse wheel's scroll of the map by `delta`, across with Shift
// (0x004de3a0); the mode ended, giving the mode it was, 5 for mode 5's
// cursor (0x004df5d0); the map's zoom toggled and kept, its middle kept
// (0x004e2370); a key routed on, with Tab speaking to the network game's
// players (0x004e05b0); an ambient sound played and its next set
// (0x004d7ec0) by its timer (0x004ee790); the menu's drag item's direction
// flipped (0x004d7ba0), and its hook asked where a scroll goes against it
// (0x004d7cf0); and the destructors at exit of two game popups that nothing
// shows.
MainScreen main_screen_delete(rc::Cpu& c, MainScreen self, uint32_t flags);
ContextMenu right_click_menu_delete(rc::Cpu& c, ContextMenu self, uint32_t flags);
// The tile menu's actions (civ3/ui/main_screen_tile_menu.cpp): the units
// loaded on the tile of the unit of id `transport` woken (0x004ea400), the
// tile's units with orders woken (0x004ea590) or its idle ones fortified
// (0x004ea710), of the unit of id `of`; and the city of id `id` abandoned
// by player `by` (0x004ea8e0).
void main_screen_wake_transported(rc::Cpu& c, MainScreen self, int32_t transport);
void main_screen_wake_all(rc::Cpu& c, MainScreen self, int32_t of);
void main_screen_fortify_all(rc::Cpu& c, MainScreen self, int32_t of);
void main_screen_abandon_city(rc::Cpu& c, MainScreen self, int32_t id, int32_t by);
// An action on the city box's icon `icon` by the mouse's `button`
// (0x004eaab0): the right button's Civilopedia page, the left's espionage
// screen; and the city's menu of its espionage icons (0x004c18f0), which
// acts on the one the screen's player chooses.
void main_screen_box_action(rc::Cpu& c, MainScreen self, City city, int32_t icon, int32_t button);
void city_espionage_menu(rc::Cpu& c, City self);

// The screen's mouse (civ3/ui/main_screen_mouse.cpp), its window's slots at
// (sx, sy) on the screen: the left button's release anywhere (0x7c, 0x004eb090),
// the left's press (0x78, 0x004eb630) and release (0x74, 0x004eb1d0), the
// right's release (0x80, 0x004eb480), the move (0x6c, 0x004eb710) and the
// left's double click (0x98, 0x004eada0); the timers' callbacks of a held
// press (0x004ee6b0) and of a click's wait for a double click
// (0x004ee590), with the screen and the packed tile; and whether `self`
// has explored the tile (x, y) (0x004eded0).
void main_screen_left_released(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy);
// The part of a city's box under a point on the screen, and its city
// (0x004eab10): -1 and none for no box.
int32_t main_screen_city_box_at(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy, gaddr<gaddr<City>> city);
void main_screen_left_down(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy);
void main_screen_left_up(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy);
void main_screen_right_up(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy);
void main_screen_mouse_move(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy);
void main_screen_left_double_click(rc::Cpu& c, MainScreen self, int32_t sx, int32_t sy);
uint32_t main_screen_hold_timer(rc::Cpu& c, MainScreen screen, uint32_t packed);
uint32_t main_screen_click_timer(rc::Cpu& c, MainScreen screen, uint32_t packed);
uint32_t player_has_explored_tile(rc::Cpu& c, Player self, uint32_t x, int32_t y);

// A dragged go-to (civ3/ui/main_screen_goto.cpp): its path from the
// selected unit's tile to (to_x, to_y) drawn on the turn window's surface,
// returning its cost, or -1 for none (0x004e4290); the marker at the point
// (x, y) (0x004e45e0); and both with the go-to's turns to the drag's tile
// (0x004e46c0).
int32_t main_screen_draw_goto_path(rc::Cpu& c, MainScreen self, int32_t to_x, int32_t to_y);
void main_screen_draw_goto_marker(rc::Cpu& c, MainScreen self, int32_t x, int32_t y);
void main_screen_goto_path(rc::Cpu& c, MainScreen self);
// The colonies' labels drawn on `surface`, the map's, as the map renderer
// draws it (civ3/ui/main_screen_colonies.cpp, 0x004e48d0).
void main_screen_draw_colony_labels(rc::Cpu& c, MainScreen self, Surface surface);

// The parts' deleting destructors (civ3/ui/main_screen_slots.cpp): the
// right-click menu's surface part's (0x004edea0), the main screen's surface
// part's (0x004edeb0) and DataIO part's (0x004edec0); the DataIO part's
// record size (0x004eb960); and the screen's paint slot (0x004ee7a0), which
// asks the animator to draw the map anew.
ContextMenu right_click_menu_part_delete(rc::Cpu& c, Surface part, uint32_t flags);
MainScreen main_screen_part_delete(rc::Cpu& c, Surface part, uint32_t flags);
MainScreen main_screen_dataio_delete(rc::Cpu& c, DataIO part, uint32_t flags);
uint32_t main_screen_record_size(rc::Cpu& c, DataIO dataio);
void main_screen_paint(rc::Cpu& c, MainScreen self);
void main_screen_wheel(rc::Cpu& c, MainScreen self, int32_t delta, int32_t unused_a, int32_t unused_b);
int32_t main_screen_end_mode(rc::Cpu& c, MainScreen self);
void main_screen_toggle_zoom(rc::Cpu& c, MainScreen self);
void main_screen_route_key(rc::Cpu& c, MainScreen self, int32_t key, int32_t down);
void main_screen_ambient_sound(rc::Cpu& c, MainScreen self);
void main_screen_timer_tick(rc::Cpu& c, MainScreen screen);
void right_click_menu_flip_scroll(rc::Cpu& c, ContextMenu self);
void right_click_menu_wheel(rc::Cpu& c, ContextMenu self, int32_t delta, int32_t unused_a, int32_t unused_b);
void unused_game_popup_a_destroy(rc::Cpu& c);
void unused_game_popup_b_destroy(rc::Cpu& c);

// The keys that cycle and the like (civ3/ui/main_screen_cycle_keys.cpp): the
// next (or with `back` the previous) of the screen player's cities, any or
// (filter 1) in disorder, from the one the key went to last or the nearest
// to the middle of the screen, the map centred on it; the next of the
// player's units that can move, any or (filter 1) of the selected one's
// type, selected; the group's move of `u` (with Ctrl, `ctrl`: J or X), its
// command's result; the quit's popup (Esc), and the mobilization's (M).
void main_screen_zoom_key(rc::Cpu& c, MainScreen self, uint32_t back, int32_t filter);
void main_screen_bracket_key(rc::Cpu& c, MainScreen self, uint32_t back, int32_t filter);
uint8_t main_screen_group_move(rc::Cpu& c, MainScreen self, Unit u, uint8_t ctrl);
void main_screen_cancel(rc::Cpu& c, MainScreen self);
void main_screen_m_key(rc::Cpu& c, MainScreen self);

// At a game's start and in its turns (civ3/ui/main_screen_start.cpp): the
// intro movie, with the preferences' PlayIntro, but where a network game is
// to be joined; the debug mode's show-all toggled, the screen player's
// score and civilization's names marked; the fonts and the map's messages
// set up for the turns; whether the screen player sees the tile (x, y) or
// owns `u` (watches_unit_at); and whether it does not see `u` (in a city, a transport, or out
// of sight), but in the debug mode and in contact bit 6 [guess].
void main_screen_new_game(rc::Cpu& c, MainScreen self);
void main_screen_debug_start(rc::Cpu& c, MainScreen self);
void main_screen_start_turns(rc::Cpu& c, MainScreen self);
uint8_t main_screen_watches_unit_at(rc::Cpu& c, MainScreen self, int32_t x, int32_t y, Unit u);
uint8_t main_screen_hides_unit(rc::Cpu& c, MainScreen self, Unit u);

// A worker's job to a tile (civ3/ui/main_screen_jobs.cpp, 0x004e2c30): the
// mode of a road (0x11), a railroad (0x12) or a colony that either leads to
// (0x13), where `u`'s type and its owner's techs and resources allow it,
// with its cursor and the target under the mouse where it is off the map;
// and the production menu of `city` at (sx, sy), its choice the city's
// production (in a network game sent).
void main_screen_job_to_tile(rc::Cpu& c, MainScreen self, Unit u, int32_t mode);
void main_screen_production_menu(rc::Cpu& c, MainScreen self, City city, int32_t sx, int32_t sy);

// The reports of a city or unit (civ3/ui/main_screen_reports.cpp): the
// screen player's city in disorder, its report's popup, whose choices
// restore order or open the city (with `deferred` after the turn's update),
// in a network game asked of the host; another player's unit double-clicked
// on a tile the player sees, the popup that offers to talk to its player
// (but with `no_ask`) and the talk; and the name of `u` the player gives, as
// a rename or a new great leader's (`leader`).
void main_screen_disorder_report(rc::Cpu& c, MainScreen self, City city, uint8_t deferred);
void main_screen_other_unit(rc::Cpu& c, MainScreen self, Unit u, uint8_t no_ask);
void main_screen_name_unit(rc::Cpu& c, MainScreen self, Unit u, uint8_t leader);

// The right-click menu's units (civ3/ui/menu_unit_items.cpp): whether `u` is a
// great military leader (0x005b66a0); an item made of a unit (0x004e7ae0) or
// copied (0x004e7b90); and their order in the menu (0x004e7bc0, cdecl, of two
// units, and 0x004e7e00, of two items, an item without a unit first): great
// leaders first, units by their outermost containers that differ, then by
// class, name, experience, units carried and id.
uint32_t unit_is_military_leader(rc::Cpu& c, Unit u);
void menu_unit_item_construct(rc::Cpu& c, MenuUnitItem self, Unit u);
MenuUnitItem menu_unit_item_assign(rc::Cpu& c, MenuUnitItem self, MenuUnitItem from);
uint8_t menu_units_before(rc::Cpu& c, Unit first, Unit second);
uint8_t menu_unit_item_before(rc::Cpu& c, MenuUnitItem self, MenuUnitItem other);
// The list's methods (civ3/ui/menu_unit_items.cpp): its constructor, which
// makes room for 0x400 empty items (0x004e8760); its atexit destructor
// (0x004e86f0); the erase of [from, to) (0x004edb80), which gives `from`;
// and its resize to n items, new ones copies of `value` (0x004ed3b0).
MenuUnitItems menu_unit_items_construct(rc::Cpu& c, MenuUnitItems self);
uint32_t menu_unit_items_destroy(rc::Cpu& c);
gaddr<MenuUnitItem> menu_unit_items_erase(rc::Cpu& c, MenuUnitItems self, gaddr<MenuUnitItem> from, gaddr<MenuUnitItem> to);
void menu_unit_items_resize(rc::Cpu& c, MenuUnitItems self, uint32_t n, MenuUnitItem value);
// An item's line in the menu, written into the temporary string
// (0x004e7e30).
void menu_unit_item_write_text(rc::Cpu& c, MenuUnitItem self);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::main_screen_choose_player, main_screen_choose_player);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_clean_map_popup, main_screen_clean_map_popup);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_toggle_clean_map, main_screen_toggle_clean_map);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_load_game, main_screen_load_game);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_cities_popup, main_screen_cities_popup);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_go_to_city_popup, main_screen_go_to_city_popup);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_map_message, main_screen_map_message);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_wonder_started, main_screen_wonder_started);
CIV3_NATIVE(cdecl, civ3::ui::main_screen_hut_message, main_screen_hut_message);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_extend_dirty, main_screen_extend_dirty);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_redraw_tile, main_screen_redraw_tile);
CIV3_NATIVE(thiscall, civ3::ui::place_vector_insert, place_vector_insert);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_right_click_tile, main_screen_right_click_tile);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_next_unit, main_screen_next_unit);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_assemble_units, main_screen_assemble_units);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_civ_destroyed, main_screen_civ_destroyed);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_select_unit, main_screen_select_unit);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_end_human_turn, main_screen_end_human_turn);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_confirm_population_unit, main_screen_confirm_population_unit);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_key_down, main_screen_key_down);
CIV3_NATIVE(thiscall, civ3::ui::player_change_password, player_change_password);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_debug_key, main_screen_debug_key);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_perform_action, main_screen_perform_action);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_open_right_click_menu, main_screen_open_right_click_menu);
CIV3_NATIVE(thiscall, civ3::ui::open_tile_info, open_tile_info);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_tile_to_point, main_screen_tile_to_point);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_draw_city_site, main_screen_draw_city_site);
CIV3_NATIVE(cdecl, civ3::ui::screen_shake, screen_shake);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_unit_at, main_screen_unit_at);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_draw_city_hud, main_screen_draw_city_hud);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_issue_command, main_screen_issue_command);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_upgrade_all_units, main_screen_upgrade_all_units);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_button_press, main_gui_button_press);
CIV3_NATIVE(thiscall, civ3::ui::message_log_add, message_log_add);
CIV3_NATIVE(thiscall, civ3::ui::message_log_add_chat, message_log_add_chat);
CIV3_NATIVE(thiscall, civ3::ui::message_log_jump, message_log_jump);
CIV3_NATIVE(thiscall, civ3::ui::message_log_progress, message_log_progress);
CIV3_NATIVE(thiscall, civ3::ui::message_log_begin_progress, message_log_begin_progress);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_set_up_command_buttons, main_gui_set_up_command_buttons);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_reset_group_buttons, main_gui_reset_group_buttons);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_place_boxes, main_gui_place_boxes);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_reset_commands, main_gui_reset_commands);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_create_command_buttons, main_gui_create_command_buttons);
CIV3_NATIVE(thiscall, civ3::ui::units_control_toggle, units_control_toggle);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_open_progress, main_gui_open_progress);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_click_status_panel, main_gui_click_status_panel);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_command_at, main_gui_command_at);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_command_tooltip, main_gui_command_tooltip);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_draw_unit_picture, main_gui_draw_unit_picture);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_draw_passengers, main_gui_draw_passengers);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_unit_strengths, main_gui_unit_strengths);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_open_buttons, main_gui_open_buttons);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_draw_unit_box, main_gui_draw_unit_box);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_draw_players_panel, main_gui_draw_players_panel);
CIV3_NATIVE(thiscall, civ3::ui::unit_id_list_insert_after, unit_id_list_insert_after);
CIV3_NATIVE(thiscall, civ3::ui::unit_id_list_insert, unit_id_list_insert);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_needs_improvement, main_screen_needs_improvement);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_mode_cursor, main_screen_mode_cursor);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_set_mode, main_screen_set_mode);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_set_mode_range, main_screen_set_mode_range);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_load, main_screen_load);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_build_barricade, main_screen_build_barricade);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_build_airfield, main_screen_build_airfield);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_build_outpost, main_screen_build_outpost);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_build_radar_tower, main_screen_build_radar_tower);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_irrigate, main_screen_irrigate);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_automate, main_screen_automate);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_join_city, main_screen_join_city);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_bombing, main_screen_bombing);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_recon, main_screen_recon);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_precision_strike, main_screen_precision_strike);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_intercept, main_screen_intercept);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_rebase, main_screen_rebase);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_sentry_wait, main_screen_sentry_wait);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_bombard, main_screen_auto_bombard);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_road_to_tile, main_screen_road_to_tile);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_railroad_to_tile, main_screen_railroad_to_tile);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_trade_routes, main_screen_auto_trade_routes);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_irrigate, main_screen_auto_irrigate);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_clear_forest, main_screen_auto_clear_forest);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_clear_swamp, main_screen_auto_clear_swamp);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_clear_pollution, main_screen_auto_clear_pollution);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_city_actions, main_screen_auto_city_actions);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_save_city_tiles, main_screen_auto_save_city_tiles);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_save_tiles, main_screen_auto_save_tiles);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_air_bombard, main_screen_auto_air_bombard);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_precision_strike, main_screen_auto_precision_strike);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_go_to_city, main_screen_go_to_city);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_rename_unit, main_screen_rename_unit);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_auto_city_jobs, main_screen_auto_city_jobs);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_fortify, main_screen_fortify);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_confirm_disband, main_screen_confirm_disband);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_confirm_sacrifice, main_screen_confirm_sacrifice);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_confirm_upgrade, main_screen_confirm_upgrade);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_found_city, main_screen_found_city);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_tile_on_screen, main_screen_tile_on_screen);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_unit_on_screen, main_screen_unit_on_screen);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_tile_from_point, main_screen_tile_from_point);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_show_tile, main_screen_show_tile);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_center_on, main_screen_center_on);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_tile_size, main_screen_tile_size);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_skip_units, main_screen_skip_units);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_player_sits_out, main_screen_player_sits_out);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_reset_units, main_screen_reset_units);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_preferences, main_screen_preferences);
CIV3_NATIVE(cdecl, civ3::ui::input_pause, input_pause);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_edge_scroll, main_screen_edge_scroll);
CIV3_NATIVE(cdecl, civ3::ui::input_tick, input_tick);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_mp_tick, main_screen_mp_tick);
CIV3_NATIVE(cdecl, civ3::ui::input_resume, input_resume);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_leave, main_screen_leave);
CIV3_NATIVE(cdecl, civ3::ui::request_redraw, request_redraw);
CIV3_NATIVE(cdecl, civ3::ui::main_screen_destroy, main_screen_destroy);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_scroll_to, main_screen_scroll_to);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_mode_reset, main_screen_mode_reset);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_mode_target, main_screen_mode_target);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_mode_path, main_screen_mode_path);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_move_unit, main_screen_move_unit);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_unit_action, main_screen_unit_action);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_unit_target, main_screen_unit_target);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_create_unit, main_screen_create_unit);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_join, main_screen_join);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_join_air, main_screen_join_air);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_draw_tile, main_screen_draw_tile);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_redraw_explored_tile, main_screen_redraw_explored_tile);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_delete, main_screen_delete);
CIV3_NATIVE(thiscall, civ3::ui::right_click_menu_delete, right_click_menu_delete);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_wake_transported, main_screen_wake_transported);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_wake_all, main_screen_wake_all);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_fortify_all, main_screen_fortify_all);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_abandon_city, main_screen_abandon_city);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_box_action, main_screen_box_action);
CIV3_NATIVE(thiscall, civ3::ui::city_espionage_menu, city_espionage_menu);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_left_released, main_screen_left_released);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_city_box_at, main_screen_city_box_at);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_left_down, main_screen_left_down);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_left_up, main_screen_left_up);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_right_up, main_screen_right_up);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_mouse_move, main_screen_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_left_double_click, main_screen_left_double_click);
CIV3_NATIVE(cdecl, civ3::ui::main_screen_hold_timer, main_screen_hold_timer);
CIV3_NATIVE(cdecl, civ3::ui::main_screen_click_timer, main_screen_click_timer);
CIV3_NATIVE(thiscall, civ3::ui::player_has_explored_tile, player_has_explored_tile);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_draw_goto_path, main_screen_draw_goto_path);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_draw_goto_marker, main_screen_draw_goto_marker);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_goto_path, main_screen_goto_path);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_draw_colony_labels, main_screen_draw_colony_labels);
CIV3_NATIVE(thiscall, civ3::ui::right_click_menu_part_delete, right_click_menu_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_part_delete, main_screen_part_delete);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_dataio_delete, main_screen_dataio_delete);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_record_size, main_screen_record_size);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_paint, main_screen_paint);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_wheel, main_screen_wheel);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_end_mode, main_screen_end_mode);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_toggle_zoom, main_screen_toggle_zoom);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_route_key, main_screen_route_key);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_ambient_sound, main_screen_ambient_sound);
CIV3_NATIVE(cdecl, civ3::ui::main_screen_timer_tick, main_screen_timer_tick);
CIV3_NATIVE(thiscall, civ3::ui::right_click_menu_flip_scroll, right_click_menu_flip_scroll);
CIV3_NATIVE(thiscall, civ3::ui::right_click_menu_wheel, right_click_menu_wheel);
CIV3_NATIVE(cdecl, civ3::ui::unused_game_popup_a_destroy, unused_game_popup_a_destroy);
CIV3_NATIVE(cdecl, civ3::ui::unused_game_popup_b_destroy, unused_game_popup_b_destroy);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_zoom_key, main_screen_zoom_key);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_bracket_key, main_screen_bracket_key);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_group_move, main_screen_group_move);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_cancel, main_screen_cancel);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_m_key, main_screen_m_key);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_new_game, main_screen_new_game);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_debug_start, main_screen_debug_start);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_start_turns, main_screen_start_turns);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_watches_unit_at, main_screen_watches_unit_at);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_hides_unit, main_screen_hides_unit);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_job_to_tile, main_screen_job_to_tile);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_production_menu, main_screen_production_menu);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_disorder_report, main_screen_disorder_report);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_other_unit, main_screen_other_unit);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_name_unit, main_screen_name_unit);
CIV3_NATIVE(thiscall, civ3::ui::unit_is_military_leader, unit_is_military_leader);
CIV3_NATIVE(thiscall, civ3::ui::menu_unit_item_construct, menu_unit_item_construct);
CIV3_NATIVE(thiscall, civ3::ui::menu_unit_item_assign, menu_unit_item_assign);
CIV3_NATIVE(cdecl, civ3::ui::menu_units_before, menu_units_before);
CIV3_NATIVE(thiscall, civ3::ui::menu_unit_item_before, menu_unit_item_before);
CIV3_NATIVE(thiscall, civ3::ui::menu_unit_item_write_text, menu_unit_item_write_text);
CIV3_NATIVE(thiscall, civ3::ui::map_message_construct, map_message_construct);
CIV3_NATIVE(thiscall, civ3::ui::map_message_show, map_message_show);
CIV3_NATIVE(thiscall, civ3::ui::map_message_draw, map_message_draw);
CIV3_NATIVE(thiscall, civ3::ui::map_message_rect, map_message_rect);
CIV3_NATIVE(cdecl, civ3::ui::map_message_first_second, map_message_first_second);
CIV3_NATIVE(cdecl, civ3::ui::map_message_time_restart, map_message_time_restart);
CIV3_NATIVE(thiscall, civ3::ui::menu_unit_items_construct, menu_unit_items_construct);
CIV3_NATIVE(cdecl, civ3::ui::menu_unit_items_destroy, menu_unit_items_destroy);
CIV3_NATIVE(thiscall, civ3::ui::menu_unit_items_erase, menu_unit_items_erase);
CIV3_NATIVE(thiscall, civ3::ui::menu_unit_items_resize, menu_unit_items_resize);

CIV3_NATIVE(thiscall, civ3::ui::main_gui_show_notice, main_gui_show_notice);
CIV3_NATIVE(thiscall, civ3::ui::unit_id_list_append, unit_id_list_append);
CIV3_NATIVE(thiscall, civ3::ui::unit_id_node_delete, unit_id_node_delete);
CIV3_NATIVE(thiscall, civ3::ui::unit_id_list_delete, unit_id_list_delete);

CIV3_NATIVE(thiscall, civ3::ui::main_gui_close, main_gui_close);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_delete_from_surface, main_gui_delete_from_surface);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_delete, main_gui_delete);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_left_released, main_gui_left_released);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_open_menu_buttons, main_gui_open_menu_buttons);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_paint, main_gui_paint);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_clear_panel, main_gui_clear_panel);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_draw_navigator, main_gui_draw_navigator);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_mouse_move, main_gui_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_left_down, main_gui_left_down);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_click_map, main_gui_click_map);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_click_players_panel, main_gui_click_players_panel);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_lay_out_players_panel, main_gui_lay_out_players_panel);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_make_navigator_buttons, main_gui_make_navigator_buttons);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_make_menu_buttons, main_gui_make_menu_buttons);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_start, main_gui_start);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_construct, main_gui_construct);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_draw_messages, main_gui_draw_messages);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_left_up, main_gui_left_up);

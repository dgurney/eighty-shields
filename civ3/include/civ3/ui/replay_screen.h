// The replay screen (globals::replay_screen, 0x00c885c8; vtables
// replay_screen_vtable and replay_screen_part_vtable, and its picker's
// replay_picker_vtable), which the end of a game shows: the replay log
// (civ3/include/civ3/game/replay.h) played turn by turn on a map view, its
// events listed, the histograph of the measure its picker chooses, the
// date, and buttons that rewind, step back, stop, play and step on
// (civ3/ui/replay_screen.cpp, replay_screen_draw.cpp, replay_draw.cpp and
// replay_map_view.cpp).
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/game/replay.h"
#include "civ3/guest/native.h"
#include "civ3/guest/override.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/map_view.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct ReplayScreenLayout {
	static constexpr bool partial = true;

	embed<Form> form;                  // 0x0000
	embed<Sprite> background;          // 0x0574, Art\Replay\replay_background.pcx
	// The buttons' pictures, Art\Replay\replay_nav.pcx's: by button
	// (ReplayScreen::Button's order of the pictures, buttons_at) its three
	// states, plain, under the mouse and on (playing's), a sprite each.
	embed<Sprite> buttons[15];         // 0x05a0
	embed<Sprite> progress;            // 0x0834, Art\Replay\replay_progressbar.pcx
	uint8_t picker[0x3d1c - 0x860];    // 0x0860, a Picker of the histograph's measures, vtable replay_picker_vtable
	// The turn shown, a turn of the replay log, or none until the screen
	// next finds the log's first (replay_first_turn_caught_up).
	gaddr<ReplayTurn> turn;            // 0x3d1c
	embed<ListBox> events;             // 0x3d20, the entries shown so far, a row each
	embed<Button> exit;                // 0x43f8
	embed<CheckBox> locate;            // 0x4acc, "Show event location": its row 0 checked pops the REPLAY_WIN popup up at each entry
	// The buttons' rectangles (Button), right and bottom included, and the
	// map view's.
	embed<UiRect> rects[6];            // 0x5160
	int32_t left;                      // 0x51c0, its place on the screen: centred at 1024 by 768
	int32_t top;                       // 0x51c4
	int32_t hovered;                   // 0x51c8, the Button under the mouse, or -1
	int32_t tipped;                    // 0x51cc, the Button whose tip was last shown, or -1
	uint32_t stepped_at;               // 0x51d0, timeGetTime of play's last step
	int32_t rows;                      // 0x51d4, the events' rows listed
	uint32_t popup_at;                 // 0x51d8, timeGetTime as the popup opened
	uint8_t popup_open;                // 0x51dc, the REPLAY_WIN popup shows, for a second
	uint8_t drawn;                     // 0x51dd, the turn shown is drawn on the view
	uint8_t closing;                   // 0x51de, Escape, Return or Exit pressed: the tick closes it
	uint8_t playing;                   // 0x51df, play steps a turn each half second
	gaddr<Window> popup_form;          // 0x51e0, get_popup_form's
	embed<MapView> view;               // 0x51e4, laid out at 426 by 202 (0x0058cbd1)
};
static_assert(offsetof(ReplayScreenLayout, background) == 0x0574);
static_assert(offsetof(ReplayScreenLayout, buttons) == 0x05a0);
static_assert(offsetof(ReplayScreenLayout, progress) == 0x0834);
static_assert(offsetof(ReplayScreenLayout, picker) == 0x0860);
static_assert(offsetof(ReplayScreenLayout, turn) == 0x3d1c);
static_assert(offsetof(ReplayScreenLayout, events) == 0x3d20);
static_assert(offsetof(ReplayScreenLayout, exit) == 0x43f8);
static_assert(offsetof(ReplayScreenLayout, locate) == 0x4acc);
static_assert(offsetof(ReplayScreenLayout, rects) == 0x5160);
static_assert(offsetof(ReplayScreenLayout, left) == 0x51c0);
static_assert(offsetof(ReplayScreenLayout, hovered) == 0x51c8);
static_assert(offsetof(ReplayScreenLayout, stepped_at) == 0x51d0);
static_assert(offsetof(ReplayScreenLayout, rows) == 0x51d4);
static_assert(offsetof(ReplayScreenLayout, popup_at) == 0x51d8);
static_assert(offsetof(ReplayScreenLayout, popup_open) == 0x51dc);
static_assert(offsetof(ReplayScreenLayout, playing) == 0x51df);
static_assert(offsetof(ReplayScreenLayout, popup_form) == 0x51e0);
static_assert(offsetof(ReplayScreenLayout, view) == 0x51e4);
static_assert(sizeof(ReplayScreenLayout) == 0x51e4 + sizeof(MapViewLayout));

struct ReplayScreen : View<ReplayScreen, ReplayScreenLayout> {
	using View::View;
	CIV3_FIELDS(form, background, buttons, progress, picker, turn, events, exit, locate, rects, left, top, hovered, tipped,
	            stepped_at, rows, popup_at, popup_open, drawn, closing, playing, popup_form, view)

	Picker the_picker() const { return civ3::cast<Picker>(picker()); }

	// The buttons, by their rectangles' order and as hovered and tipped
	// count them (from 1): back one turn, stop, play, forward one turn,
	// the map view's place (no button) and rewind.
	enum Button : int32_t {
		none = -1,
		back = 1,
		stop = 2,
		play = 3,
		forward = 4,
		rewind = 5,
	};
	// The rectangles' indices.
	static constexpr uint32_t back_rect = 0, stop_rect = 1, play_rect = 2, forward_rect = 3, map_rect = 4, rewind_rect = 5;
	// A button's pictures (buttons' first of its three): back's, stop's,
	// play's, forward's and rewind's.
	static constexpr uint32_t back_pictures = 0, stop_pictures = 3, play_pictures = 6, forward_pictures = 9,
	                          rewind_pictures = 12;
};

CIV3_GLOBAL(the_replay_screen, replay_screen, ReplayScreen);

namespace ui {

// (0x0058c630) Its destructor, its members' in the reverse of the
// constructor's order; (0x0058c610) and its deleting destructor (the
// window vtable's slot 0), and the surface part's (0x0058ff40, its slot 0xc).
void replay_screen_destruct(rc::Cpu& c, ReplayScreen self);
ReplayScreen replay_screen_delete(rc::Cpu& c, ReplayScreen self, uint32_t flags);
ReplayScreen replay_screen_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);
// (0x0058c7d0) The screen shown at the end of a game: set up, its
// buttons' rectangles, opened and run.
void replay_screen_show(rc::Cpu& c, ReplayScreen self);
// (0x0058c8f0) Its set-up: its window centred, its pictures read, its map
// view laid out, the log's first turn, the histograph's measures in its
// picker, its event list, check box and Exit button made.
void replay_screen_set_up(rc::Cpu& c, ReplayScreen self);
// Its slots: the mouse's move over its buttons (0x6c, their tips), a
// release of the left button (0x74), a key (0x8c, Escape and Return close
// it), a control's command (0xd4, Exit closes it), its timer (0x118: play
// steps on, and a close asked for closes it) and its drawing (0x58).
void replay_screen_mouse_move(rc::Cpu& c, ReplayScreen self, int32_t x, int32_t y);
void replay_screen_left_up(rc::Cpu& c, ReplayScreen self, int32_t x, int32_t y);
uint32_t replay_screen_key(rc::Cpu& c, ReplayScreen self, int32_t character, int32_t key);
void replay_screen_command(rc::Cpu& c, ReplayScreen self, int32_t id);
uint32_t replay_screen_tick(rc::Cpu& c, ReplayScreen self);
void replay_screen_draw(rc::Cpu& c, ReplayScreen self);
// (0x0058e530) Its picker's choice (the picker vtable's slot 8): the
// histograph's measure kept where one is chosen, and the screen redrawn.
void replay_picker_choose(rc::Cpu& c, Picker self);
// (0x0058e560) An entry of the replay log drawn (replay_draw_turn) or
// undrawn (replay_undraw_turn), with its turn: listed or its row taken off
// (`remove`), and where the location check box is checked the REPLAY_WIN
// popup at its tile for a second, the screen drawn under it meanwhile.
void replay_screen_show_entry(rc::Cpu& c, ReplayScreen self, ReplayEntry entry, int32_t turn, uint8_t remove);
// (0x0058e900) An entry's row: its text (of its kind, with its date) added
// to the events, or the last row taken off; the last row selected and
// scrolled to.
void replay_screen_list_entry(rc::Cpu& c, ReplayScreen self, ReplayEntry entry, int32_t turn, uint8_t remove);
// (0x0058fa50) While its popup shows: after a second it closes, and the
// screen is drawn again.
void replay_screen_popup_tick(rc::Cpu& c, ReplayScreen self);
// (0x0058e3c0) The shown turn's date added to the text buffer (temp_str).
void replay_screen_add_date(rc::Cpu& c, ReplayScreen self);

// The replay's marks on its map view's tile (tx, ty) (civ3/ui/replay_map_view.cpp),
// which replay_draw_turn and replay_undraw_turn give the tiles of the log's
// entries: (0x00579320) its territory painted in `colour`, three parts to one
// the terrain's, on its land; (0x005795a0) its territory cleared, its land
// halfway to grey; (0x00579a40) a razed city's mark, grey, whatever `colour`.
void replay_paint_tile_territory(rc::Cpu& c, MapView self, int32_t tx, int32_t ty, uint32_t colour);
void replay_clear_tile_territory(rc::Cpu& c, MapView self, int32_t tx, int32_t ty);
void replay_mark_razed_city(rc::Cpu& c, MapView self, int32_t tx, int32_t ty, uint32_t colour);

// (0x0058b900) The turn at the log's cursor drawn on `view` (the screen's
// map view), entry by entry, each handed to the screen with the turn's
// number (civ3/ui/replay_draw.cpp).
void replay_draw_turn(rc::Cpu& c, Replay self, MapView view);
// (0x0058bcf0) The turn at the log's cursor undone on `view`: each entry's
// mark taken back (a founded city's greyed, a razed or taken city's marked
// again, a territory's change painted in its old owner's colour or
// cleared), the view's dirty tiles drawn, and unless `quiet` each entry's
// row taken off the screen's list (replay_screen_show_entry).
void replay_undraw_turn(rc::Cpu& c, Replay self, MapView view, uint8_t quiet);

} // namespace ui

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::replay_screen_destruct, replay_screen_destruct);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_delete, replay_screen_delete);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_surface_delete, replay_screen_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_show, replay_screen_show);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_set_up, replay_screen_set_up);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_mouse_move, replay_screen_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_left_up, replay_screen_left_up);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_key, replay_screen_key);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_command, replay_screen_command);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_tick, replay_screen_tick);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_draw, replay_screen_draw);
CIV3_NATIVE(thiscall, civ3::ui::replay_picker_choose, replay_picker_choose);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_show_entry, replay_screen_show_entry);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_list_entry, replay_screen_list_entry);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_popup_tick, replay_screen_popup_tick);
CIV3_NATIVE(thiscall, civ3::ui::replay_screen_add_date, replay_screen_add_date);
CIV3_NATIVE(thiscall, civ3::ui::replay_paint_tile_territory, replay_paint_tile_territory);
CIV3_NATIVE(thiscall, civ3::ui::replay_clear_tile_territory, replay_clear_tile_territory);
CIV3_NATIVE(thiscall, civ3::ui::replay_mark_razed_city, replay_mark_razed_city);
CIV3_NATIVE(thiscall, civ3::ui::replay_draw_turn, replay_draw_turn);
CIV3_NATIVE(thiscall, civ3::ui::replay_undraw_turn, replay_undraw_turn);

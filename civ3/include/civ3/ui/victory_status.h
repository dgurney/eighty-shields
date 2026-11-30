// The victory status screen (F8, globals::victory_status): its first page,
// the victory conditions the game allows and how far the screen's player and
// its leading rival have come towards each (civ3/ui/victory_status_draw.cpp),
// and its other four, the histograph of each civilization's power, score,
// culture or victory points over the history's turns
// (civ3/ui/histograph.cpp); its slots, its set-up and its show
// (civ3/ui/victory_status.cpp). The replay's screen draws its graph with
// the same object (histograph_draw_graph, 0x0058e2c4).
#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/engine/flc.h"
#include "civ3/game/player.h"
#include "civ3/game/score.h"
#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/guest/view.h"

namespace civ3 {

// Its pickers (victory_status_picker_construct, vtable
// victory_status_picker_vtable): a picker with the screen it is in and which
// of the two it is. Only the first, the pages', is ever made (the set-up's
// picker_create); the second's fields keep the static object's zeros.
struct VictoryStatusPicker : Picker {
	Vtable class_vtable() const override;
	uint32_t open_choices() override;
	void choice_changed() override;
	struct VictoryStatus* screen; // 0x34bc, the screen, which the set-up gives the first
	int32_t which;                     // 0x34c0, 0 for the pages' (the set-up's), 1 for the axis's
	CIV3_FIELDS(screen, which)
};

// The screen (0x8a18 bytes, constructor victory_status_construct).
struct VictoryStatus : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t input_wheel(int32_t, int32_t, int32_t) override;
	uint32_t invoke_button(int32_t) override;
	uint32_t press_key(uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	uint32_t key_down(uint32_t, int32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	// Its fonts (the set-up's font_get): of 24 points, of 14 bold [guess:
	// style 1], of 14 of style 5, of 12, and the graph's, of 10 (8 for the
	// replay's screen, whose set-up asks for the small one).
	DrawingFont* title_font;     // 0x0574
	DrawingFont* label_font;     // 0x0578
	DrawingFont* heading_font;   // 0x057c
	DrawingFont* text_font;      // 0x0580
	DrawingFont* graph_font;     // 0x0584
	// The backgrounds: of the first page (art\histograph-win5_final.pcx) and
	// of the histograph's (art\histograph-top5_final.pcx).
	Sprite status_art;          // 0x0588
	Sprite histograph_art;      // 0x05b4
	int32_t axis;                      // 0x05e0, VictoryStatus::Axis of range_from and range_to
	int32_t page;                      // 0x05e4, VictoryStatus::Page
	// What the graph spans, the history's first turn to its last as the
	// show sets them, as turns or years by the axis.
	int32_t range_from;                // 0x05e8
	int32_t range_to;                  // 0x05ec
	uint32_t key_after;                // 0x05f0, a function key that closed it, which the show posts again, or 0
	int32_t scroll;                    // 0x05f4, the first civilization of the histograph's ranking shown
	ScrollBar scroll_bar;       // 0x05f8, of the ranking, made where it lists more than 16
	Button close_button;        // 0x19b8, id 0x1f
	// The score page's real scores (game_turn_score's, braced) in place of
	// the averaged ones, while Shift is held: the key T turns it on and off.
	uint8_t turn_scores;               // 0x208c
	// Every civilization shown, not only those the screen's player has met:
	// set by the show once the game has ended.
	uint8_t game_over;                 // 0x208d
	uint8_t pad0[2];
	VictoryStatusPicker pickers[2]; // 0x2090
	CIV3_FIELDS(title_font, label_font, heading_font, text_font, graph_font, status_art, histograph_art, axis,
	            page, range_from, range_to, key_after, scroll, scroll_bar, close_button, turn_scores, game_over,
	            pickers)

	// The pages, the picker's ids of its choices: the victory conditions,
	// then the histograph of the history's arrays (HistoryTurn's
	// unknown_28, scores, cultures and victory_points).
	enum Page : int32_t { status = 0, power = 1, score = 2, culture = 3, victory_points = 4 };
	enum Axis : int32_t { turns = 0, years = 1 };
	static constexpr int32_t close_id = 0x1f;
	// The rows of the ranking shown at once, past which the scroll bar is made.
	static constexpr int32_t ranking_rows = 16;
};

// An entry of the histograph's ranking, in the drawings' frames, which qsort
// sorts there: a civilization's index and its value, -1 (its value a NaN's
// bits) until it is set.
struct HistographRank {
	int32_t player;
	Float<float> value;
	CIV3_FIELDS(player, value)
};
static_assert(offsetof(HistographRank, value) == 4);
static_assert(sizeof(HistographRank) == 8);

namespace ui {

// Its set-up (0x005426c0): the two backgrounds loaded, the fonts (the
// graph's small where `small`, as the replay's screen asks), the first page,
// the pages' picker, the close button, and the scroll bar where more than
// 16 civilizations are listed.
void victory_status_set_up(VictoryStatus* self, bool small);
// The screen shown (0x00545eb0), from the main screen's F8, the game's end
// and the network's keys: the network's right-click menu dismissed, the set
// up, the history's cities ranked, the graph spanning the history, the
// modal run; a function key that closed it posted again for the main screen.
void victory_status_show(VictoryStatus* self);
void victory_status_reset(VictoryStatus* self);

// Its destructor and its deleting destructors (slot 0, and slot 3 of the
// surface part's vtable, whose `this` is the part's).
void victory_status_destruct(VictoryStatus* self);
VictoryStatus* victory_status_delete(VictoryStatus* self, uint8_t flags);
VictoryStatus* victory_status_delete_from_surface(Surface* part, uint8_t flags);

// Its slots: a button pressed (0xd4: the close button closes it), a key
// down (0x8c: Return and Escape close it, as do the function keys but F8,
// which it keeps for the main screen; M turns the graph's axis, S the page,
// T the real scores), a key's raw press (0x90: the function keys but F8
// again), the scroll bar dragged (0xe8) and the mouse's wheel (0x64).
void victory_status_command(VictoryStatus* self, int32_t id);
uint32_t victory_status_key_down(VictoryStatus* self, int32_t character, int32_t key);
uint32_t victory_status_raw_key(VictoryStatus* self, int32_t key);
void victory_status_scroll_dragged(VictoryStatus* self, int32_t id, int32_t position);
void victory_status_wheel(VictoryStatus* self, int32_t delta, int32_t x, int32_t y);
// Its pickers' slots: opened (0), which closes the other, and a choice
// taken (8): the pages' sets the page, the axis's the axis.
void victory_status_picker_open(VictoryStatusPicker* self);
void victory_status_picker_chosen(VictoryStatusPicker* self);

// Its drawing (slot 0x58): the first page, the victory conditions (which the
// original's tail jump reaches, 0x00544250), else the histograph, its
// legend of the civilizations shown and its side.
void victory_status_draw(VictoryStatus* self);
// Its domination and culture rows (0x00543350, 0x00543aa0): drawn from the
// row at `*y`, which they move past their rows; `line` is the text font's
// height, (left, top) the background's place.
void victory_status_draw_domination(VictoryStatus* self, int32_t* y, int32_t line, int32_t left, int32_t top);
void victory_status_draw_culture(VictoryStatus* self, int32_t* y, int32_t line, int32_t left, int32_t top);
// Of a value of each player (`values`, 37 of them: the players, then from 32
// the alliances), the entry the screen's player's counts in (`mine`: its
// own, or its alliance's, whose values the members' are added to where
// `alliances` and the scenario's alliances win together) and its leading
// rival's (`best`: the largest above 0 of the others it has met, or -1).
void victory_status_leaders(VictoryStatus* self, int32_t* values, int32_t* mine, int32_t* best, bool alliances);

// The histograph's side for the victory points' page (0x00546000) and the
// other pages' (0x00546cb0): the screen's player's parts of the page's
// value, then the ranking of the civilizations shown.
void histograph_draw_points_side(VictoryStatus* self);
void histograph_draw_side(VictoryStatus* self);
// The ranking's order (qsort's comparator): of (civilization, value) pairs,
// the larger value first.
int32_t histograph_compare(HistographRank* a, HistographRank* b);
// The graph (0x005479f0), which the replay's screen shares: the history's
// turns from `from` to `to` (turns or years by the axis), `rows` rows of a
// pixel down from (x, y) on `surface`, `width` wide, each row the shares of
// the page's value of the civilizations shown (the replay's: `plain`, all,
// without the dates and the axis's numbers, at the surface's origin).
void histograph_draw_graph(VictoryStatus* self, int32_t from, int32_t to, Surface* surface, int32_t x, int32_t y, int32_t width, int32_t rows, bool plain);
// A row of it (0x00547fb0): the shares of `turn`'s values by `weight`, and
// of the next turn's by `next_weight` where `next_key` is not `turn`'s own
// (the weights are floats, passed as their bits).
void histograph_draw_row(VictoryStatus* self, int32_t x, int32_t y, int32_t width, HistoryTurn* turn, int32_t next_key, uint32_t weight, uint32_t next_weight, Surface* surface, bool plain);

} // namespace ui

namespace players {
// The player's units with the king's ability (UnitType::king), which a
// regicide game counts (thiscall on the player).
int32_t count_kings(Player* p);
} // namespace players

} // namespace civ3


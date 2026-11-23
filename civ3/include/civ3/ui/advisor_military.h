// The military advisor's screen (F3): an advisor's form with its unit lists
// by city and by type, its maintenance, its leaders' panel and its menus.
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/unit.h"
#include "civ3/guest/native.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/view.h"

namespace civ3::ui {

// A row of the list by type: MSVC 6's vector<int> of its units' ids, then
// its count of them, its unit type and whether it is listed.
struct UnitRowLayout {
	uint8_t allocator;                 // 0x00, an empty class's byte, which nothing reads
	uint8_t pad1[3];
	gaddr<int32_t> first;              // 0x04
	gaddr<int32_t> last;               // 0x08
	gaddr<int32_t> end;                // 0x0c
	int32_t count;                     // 0x10, the ids used of the vector's
	int32_t type;                      // 0x14, -1 for none
	uint8_t listed;                    // 0x18
	uint8_t pad19[3];
};
static_assert(offsetof(UnitRowLayout, first) == 0x04);
static_assert(offsetof(UnitRowLayout, count) == 0x10);
static_assert(offsetof(UnitRowLayout, type) == 0x14);
static_assert(offsetof(UnitRowLayout, listed) == 0x18);
static_assert(sizeof(UnitRowLayout) == 0x1c);

struct UnitRow : View<UnitRow, UnitRowLayout> {
	using View::View;
	CIV3_FIELDS(allocator, first, last, end, count, type, listed)
	static constexpr uint32_t size = sizeof(UnitRowLayout);
	static constexpr uint32_t count_at = offsetof(UnitRowLayout, count), type_at = offsetof(UnitRowLayout, type),
	                          listed_at = offsetof(UnitRowLayout, listed);
};

// The rows of the list by type (the screen's 0x5b8 for its player's, 0x5d4
// for the other's): MSVC 6's vector<UnitRow>, then whether they are made,
// how many are, and the player they list.
struct UnitRowsLayout {
	uint8_t allocator;                 // 0x00
	uint8_t pad1[3];
	gaddr<UnitRowLayout> first;        // 0x04
	gaddr<UnitRowLayout> last;         // 0x08
	gaddr<UnitRowLayout> end;          // 0x0c
	uint8_t listed;                    // 0x10
	uint8_t pad11[3];
	int32_t row_count;                 // 0x14
	int32_t player;                    // 0x18, -1 for none
};
static_assert(offsetof(UnitRowsLayout, listed) == 0x10);
static_assert(offsetof(UnitRowsLayout, row_count) == 0x14);
static_assert(offsetof(UnitRowsLayout, player) == 0x18);
static_assert(sizeof(UnitRowsLayout) == 0x1c);

struct UnitRows : View<UnitRows, UnitRowsLayout> {
	using View::View;
	CIV3_FIELDS(allocator, first, last, end, listed, row_count, player)
};

// The rows' operations, MSVC 6's vector<UnitRow>'s (0x00576db0 to
// 0x005778e0): a row made and emptied; a row copied into new memory (none
// at null) and assigned; the table's count, a range of it destroyed, copied
// into new rows, filled with copies of a row, assigned a row and copied
// backward; and the table's erase, insert, resize and free. The reset
// empties it and makes as many rows as the scenario has unit types.
UnitRow unit_row_make(rc::Cpu& c, UnitRow self);
void unit_row_reset(rc::Cpu& c, UnitRow self);
void unit_row_copy(rc::Cpu& c, uint32_t to, uint32_t from);
uint32_t unit_row_assign(rc::Cpu& c, UnitRow self, uint32_t other);
int32_t unit_rows_size(rc::Cpu& c, uint32_t self);
void unit_rows_destroy(rc::Cpu& c, uint32_t self, uint32_t first, uint32_t last);
uint32_t unit_rows_copy(rc::Cpu& c, uint32_t self, uint32_t first, uint32_t last, uint32_t to);
void unit_rows_fill_n(rc::Cpu& c, uint32_t self, uint32_t to, uint32_t n, uint32_t value);
void unit_rows_fill(rc::Cpu& c, uint32_t first, uint32_t last, uint32_t value);
uint32_t unit_rows_copy_backward(rc::Cpu& c, uint32_t first, uint32_t last, uint32_t to);
uint32_t unit_rows_erase(rc::Cpu& c, uint32_t self, uint32_t first, uint32_t last);
void unit_rows_insert(rc::Cpu& c, uint32_t self, uint32_t at, uint32_t n, uint32_t value);
void unit_rows_resize(rc::Cpu& c, uint32_t self, uint32_t n, uint32_t value);
void unit_rows_free(rc::Cpu& c, uint32_t self);
void unit_rows_reset(rc::Cpu& c, UnitRows self);

// The player the screen shows (its 0x35c4), or -1.
int32_t military_advisor_shown_player(rc::Cpu& c, uint32_t self);

// The text of a script's snippet made an advisor's word (0x0042b580), but
// for advisor 6, which has none.
void advisor_say_snippet(rc::Cpu& c, AdvisorWords self, int32_t advisor, uint32_t snippet);

// Where the screen's panels lie: the six rows of the cities' and of the
// types' four columns, and their two scroll bars' places.
void military_advisor_lay_out_rows(rc::Cpu& c, uint32_t self);

// Whether `unit` is the player's but of another civilization: taken, so
// that it shows among the captured [guess].
bool military_unit_captured(rc::Cpu& c, uint32_t self, int32_t player, Unit unit);

// `text` drawn in `rect` with `font`, unless it is null.
void military_draw_text_in(rc::Cpu& c, uint32_t surface, uint32_t font, uint32_t text, uint32_t rect);

// A table of rows emptied.
void unit_rows_clear(rc::Cpu& c, uint32_t rows);

// Which advisor it is: 2, the military one.
int32_t military_advisor_kind(rc::Cpu& c, uint32_t self);

// Whether the screen wants closing when asked [guess].
bool military_advisor_closing(rc::Cpu& c, uint32_t self);

// Its constructor: the advisors' base, its tables of rows, as many as the
// unit types, its buttons, region map, sprites and scroll bars, and its
// vtables.
uint32_t military_advisor_construct(rc::Cpu& c, uint32_t self);
void military_advisor_destruct(rc::Cpu& c, uint32_t self);

// The destructor that frees it, from the form and from its surface.
uint32_t military_advisor_delete(rc::Cpu& c, uint32_t self, int32_t flags);
uint32_t military_advisor_surface_delete(rc::Cpu& c, uint32_t surface, int32_t flags);

// The screen's panels: the upkeep's three lines (0x0056e830); the tabs of
// the two lists, coloured by which is chosen and which the pointer is on
// (0x0056ec30); the title and the two players' headings, with whether the
// other is at war (0x0056f0a0); and the leaders' panel, with the first of
// the player's leaders by its picture and name (0x0056f6b0).
void military_advisor_draw_maintenance(rc::Cpu& c, uint32_t self);
void military_advisor_draw_tabs(rc::Cpu& c, uint32_t self);
void military_advisor_draw_titles(rc::Cpu& c, uint32_t self);
void military_advisor_draw_leaders(rc::Cpu& c, uint32_t self);

// A scroll bar's step (0x0056f970): `id` says which list's row or page and
// which way; the last bar goes on to the window it is in.
void military_advisor_scrolled(rc::Cpu& c, uint32_t self, int32_t id);

// The map at the top of the screen, with lines through the tile (x, y) when
// it has one (0x00570010).
void military_advisor_draw_map(rc::Cpu& c, uint32_t self, bool redraw, int32_t x, int32_t y);

// A scroll bar's new position (0x005748f0 as it is dragged, 0x00574ae0 as
// it stops): `id` says which list's page, which panel's row or which panel,
// and a page's change starts each row's list again.
void military_advisor_scroll_tracked(rc::Cpu& c, uint32_t self, int32_t id, uint32_t position);
void military_advisor_scroll_set(rc::Cpu& c, uint32_t self, int32_t id, uint32_t position);

// The bottom panels' headings (0x00574ce0) and their rows (0x00575000): the
// units the player has taken from other civilizations and lost to them, and
// the same of the player it shows.
void military_advisor_draw_panel_headings(rc::Cpu& c, uint32_t self);
void military_advisor_draw_taken_units(rc::Cpu& c, uint32_t self);

// A type's row of the list by type (0x00572fd0): its name, the player's
// units of it from the row's scroll, and their count. The list by type
// (0x00572990), made anew from the units when it is not the player's, each
// type of no family (its record's 0xa0 is -1) that has one of its own.
void military_advisor_draw_type_row(rc::Cpu& c, uint32_t self, int32_t i, int32_t row_on_page, int32_t player);
void military_advisor_list_by_type(rc::Cpu& c, uint32_t self, int32_t player);
// The four lists' scroll bars (0x005741c0): each shown, with a range past
// its page's six rows, where the list has rows off its page and its view is
// the one chosen; else hidden.
void military_advisor_arrange(rc::Cpu& c, uint32_t self);

// What is under the pointer (0x005701c0): the unit, else the city, in the
// out arguments. On the leaders' panel the leader chosen or the player's
// first; on the bottom panels (0x00575ae0) a unit taken or lost
// (0x00575ca0, 0x00575e20), of the player and of the one shown, where the
// player may see them (0x00576610); on a list's row (0x00570680) the unit at
// its column, or past them the city that builds one, of the city's row
// (0x00570780) or the type's (0x00570a70).
void military_advisor_hit(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, uint32_t out_unit, uint32_t out_city);
void military_advisor_panels_hit(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, uint32_t out);
void military_advisor_taken_unit(rc::Cpu& c, uint32_t self, uint32_t out, int32_t column, int32_t player);
void military_advisor_lost_unit(rc::Cpu& c, uint32_t self, uint32_t out, int32_t column, int32_t player);
bool military_advisor_sees(rc::Cpu& c, uint32_t self, int32_t player);
void military_advisor_row_hit(rc::Cpu& c, uint32_t self, uint32_t rect, int32_t x, int32_t y, int32_t row, int32_t list,
                              uint32_t out_unit, uint32_t out_city);
void military_advisor_city_row_hit(rc::Cpu& c, uint32_t self, int32_t player, int32_t page, int32_t row, int32_t column,
                                   uint32_t out_unit, uint32_t out_city);
void military_advisor_type_row_hit(rc::Cpu& c, uint32_t self, int32_t player, int32_t page, int32_t row, int32_t column,
                                   uint32_t out_unit, uint32_t out_city);

// The pointer's input: its wheel over a list's page, a row or a bottom panel
// (0x00575fa0); its moving, which lights the tabs and notes what it is on
// (0x0056fbc0); its right button, which opens the unit's menu or the city's
// production (0x005710d0); and its left, which chooses a tab or the player
// shown, or goes to a leader, a unit or a city (0x00571d00).
void military_advisor_wheel(rc::Cpu& c, uint32_t self, int32_t delta, int32_t x, int32_t y);
void military_advisor_mouse_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);
void military_advisor_right_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);
void military_advisor_left_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y);

// The menu of the players to show (0x00570e20), and a unit's (0x005711c0):
// its stats, and to wake and centre on it, fortify, disband, upgrade or read
// of it, each of which the rules decide; those change the lists, which start
// anew.
void military_advisor_choose_player(rc::Cpu& c, uint32_t self);
void military_advisor_unit_menu(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, uint32_t unit);

// The screen's parts made and its state cleared (0x0056da90, its form's slot
// 0x184).
void military_advisor_reset(rc::Cpu& c, uint32_t self);

// The screen's whole draw (0x005736d0, its form's slot 0x58).
void military_advisor_draw(rc::Cpu& c, uint32_t self);

// A city's row in a list (0x00572340), and the rows of a player's cities
// from the list's scroll (0x00572190).
void military_advisor_draw_city_row(rc::Cpu& c, uint32_t self, City city, int32_t row, bool, uint32_t unused);
void military_advisor_draw_cities(rc::Cpu& c, uint32_t self, int32_t player);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::unit_row_make, unit_row_make);
CIV3_NATIVE(thiscall, civ3::ui::unit_row_reset, unit_row_reset);
CIV3_NATIVE(cdecl, civ3::ui::unit_row_copy, unit_row_copy);
CIV3_NATIVE(thiscall, civ3::ui::unit_row_assign, unit_row_assign);
CIV3_NATIVE(thiscall, civ3::ui::unit_rows_size, unit_rows_size);
CIV3_NATIVE(thiscall, civ3::ui::unit_rows_destroy, unit_rows_destroy);
CIV3_NATIVE(thiscall, civ3::ui::unit_rows_copy, unit_rows_copy);
CIV3_NATIVE(thiscall, civ3::ui::unit_rows_fill_n, unit_rows_fill_n);
CIV3_NATIVE(cdecl, civ3::ui::unit_rows_fill, unit_rows_fill);
CIV3_NATIVE(cdecl, civ3::ui::unit_rows_copy_backward, unit_rows_copy_backward);
CIV3_NATIVE(thiscall, civ3::ui::unit_rows_erase, unit_rows_erase);
CIV3_NATIVE(thiscall, civ3::ui::unit_rows_insert, unit_rows_insert);
CIV3_NATIVE(thiscall, civ3::ui::unit_rows_resize, unit_rows_resize);
CIV3_NATIVE(thiscall, civ3::ui::unit_rows_free, unit_rows_free);
CIV3_NATIVE(thiscall, civ3::ui::unit_rows_reset, unit_rows_reset);
CIV3_NATIVE(thiscall, civ3::ui::advisor_say_snippet, advisor_say_snippet);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_lay_out_rows, military_advisor_lay_out_rows);
CIV3_NATIVE(thiscall, civ3::ui::military_unit_captured, military_unit_captured);
CIV3_NATIVE(thiscall, civ3::ui::military_draw_text_in, military_draw_text_in);
CIV3_NATIVE(thiscall, civ3::ui::unit_rows_clear, unit_rows_clear);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_construct, military_advisor_construct);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_destruct, military_advisor_destruct);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_arrange, military_advisor_arrange);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_hit, military_advisor_hit);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_panels_hit, military_advisor_panels_hit);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_taken_unit, military_advisor_taken_unit);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_lost_unit, military_advisor_lost_unit);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_sees, military_advisor_sees);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_row_hit, military_advisor_row_hit);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_city_row_hit, military_advisor_city_row_hit);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_type_row_hit, military_advisor_type_row_hit);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_kind, military_advisor_kind);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_closing, military_advisor_closing);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_delete, military_advisor_delete);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_surface_delete, military_advisor_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_draw_maintenance, military_advisor_draw_maintenance);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_draw_tabs, military_advisor_draw_tabs);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_draw_titles, military_advisor_draw_titles);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_draw_leaders, military_advisor_draw_leaders);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_scrolled, military_advisor_scrolled);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_draw_map, military_advisor_draw_map);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_draw_city_row, military_advisor_draw_city_row);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_draw_cities, military_advisor_draw_cities);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_scroll_tracked, military_advisor_scroll_tracked);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_scroll_set, military_advisor_scroll_set);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_draw_panel_headings, military_advisor_draw_panel_headings);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_draw_taken_units, military_advisor_draw_taken_units);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_draw_type_row, military_advisor_draw_type_row);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_list_by_type, military_advisor_list_by_type);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_wheel, military_advisor_wheel);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_mouse_move, military_advisor_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_right_click, military_advisor_right_click);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_left_click, military_advisor_left_click);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_choose_player, military_advisor_choose_player);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_unit_menu, military_advisor_unit_menu);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_reset, military_advisor_reset);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_draw, military_advisor_draw);
CIV3_NATIVE(thiscall, civ3::ui::military_advisor_shown_player, military_advisor_shown_player);

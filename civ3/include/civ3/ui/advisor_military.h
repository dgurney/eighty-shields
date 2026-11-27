// Military advisor screen (F3).
#pragma once

#include "civ3/ui/advisor_base.h"

#include "civ3/game/city.h"
#include "civ3/game/unit.h"
#include "civ3/guest/native.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/map_view.h"
#include "civ3/guest/view.h"

namespace civ3 {
struct Advisor;
}

namespace civ3::ui {

// Unit type row backed by an MSVC 6 vector<int> of unit ids.
struct UnitRowLayout {
	uint8_t allocator;                 // 0x00
	uint8_t pad1[3];
	gaddr<int32_t> first;              // 0x04
	gaddr<int32_t> last;               // 0x08
	gaddr<int32_t> end;                // 0x0c
	int32_t count;                     // 0x10
	int32_t type;                      // 0x14, -1 for none
	uint8_t listed;                    // 0x18
	uint8_t pad19[3];
};
struct UnitRow : View<UnitRow, UnitRowLayout> {
	using View::View;
	CIV3_FIELDS(allocator, first, last, end, count, type, listed)
	static constexpr uint32_t size = sizeof(UnitRowLayout);
	static constexpr uint32_t count_at = offsetof(UnitRowLayout, count), type_at = offsetof(UnitRowLayout, type),
	                          listed_at = offsetof(UnitRowLayout, listed);
};

// MSVC 6 vector<UnitRow> plus list state.
struct UnitRowsLayout {
	uint8_t allocator;                 // 0x00
	uint8_t pad1[3];
	gaddr<UnitRow> first;        // 0x04
	gaddr<UnitRow> last;         // 0x08
	gaddr<UnitRow> end;          // 0x0c
	uint8_t listed;                    // 0x10
	uint8_t pad11[3];
	int32_t row_count;                 // 0x14
	int32_t player;                    // 0x18, -1 for none
};
struct UnitRows : View<UnitRows, UnitRowsLayout> {
	using View::View;
	CIV3_FIELDS(allocator, first, last, end, listed, row_count, player)
};

// The screen's two type lists and the state shared by input and drawing.
struct MilitaryAdvisorLayout {
	static constexpr bool partial = true;

	embed<Advisor> advisor;
	embed<UnitRows> our_rows;          // 0x05b8
	embed<UnitRows> shown_rows;        // 0x05d4
	gaddr<Unit> first_leader;          // 0x05f0
	int32_t leader_count;              // 0x05f4
	char section_labels[38][0x104];    // 0x05f8, MILITARY_ADVISOR
	char button_text[8][0x104];        // 0x2c90, MILITARY_ADVISOR_BUTTONS
	uint8_t unknown_34b0;
	uint8_t before_hovered_unit[0x35b4 - 0x34b1];
	gaddr<Unit> hovered_unit;          // 0x35b4
	gaddr<Unit> sounded_unit;
	gaddr<struct City> hovered_city;   // 0x35bc
	gaddr<struct City> sounded_city;
	int32_t shown_player;              // 0x35c4, -1 before choosing another
	int32_t first_type_row[2];         // 0x35c8
	int32_t type_row_count[2];         // 0x35d0
	int32_t first_city_row[2];         // 0x35d8
	int32_t city_row_count[2];         // 0x35e0
	int32_t screen_left;               // 0x35e8
	int32_t screen_top;                // 0x35ec
	uint8_t chooser_pointed_at;        // 0x35f0
	uint8_t chooser_highlighted;       // 0x35f1
	uint8_t our_cities;                // 0x35f2, list by city
	uint8_t shown_cities;              // 0x35f3
	int32_t pointed_tab;               // 0x35f4
	int32_t highlighted_tab;           // 0x35f8
	gaddr<DrawingFont> caption_font; // 0x35fc
	gaddr<MapView> map_view;          // 0x3600
	embed<Button> close_button;        // 0x3604
	int32_t row_columns[4][6];        // 0x3cd8, scroll position for each of the four six-row lists
	int32_t panel_columns[4];         // 0x3d38, ours taken/lost, then shown taken/lost
	embed<Button> our_city_buttons[6];
	int32_t our_city_scrolls[6][2];   // 0x6640, each row's x and y
	embed<Button> shown_city_buttons[6];
	int32_t shown_city_scrolls[6][2]; // 0x8f68
	embed<Button> our_type_buttons[6];
	int32_t our_type_scrolls[6][2];   // 0xb890
	embed<Button> shown_type_buttons[6];
	int32_t shown_type_scrolls[6][2]; // 0xe1b8
	embed<Button> our_list_buttons[2];
	embed<UiRect> left_list_edge;     // 0xef90
	embed<Button> shown_list_buttons[2];
	embed<UiRect> right_list_edge;    // 0xfd48
	embed<UiRect> our_hit_rows[6];  // 0xfd58
	embed<UiRect> our_city_names[6];   // 0xfdb8
	embed<UiRect> our_unit_rows[6];    // 0xfe18
	embed<UiRect> shown_hit_rows[6]; // 0xfe78
	embed<UiRect> shown_city_names[6]; // 0xfed8
	embed<UiRect> shown_unit_rows[6];  // 0xff38
	embed<UiRect> tabs[4];           // 0xff98, each side's two list tabs
	embed<UiRect> our_heading;         // 0xffd8
	embed<UiRect> shown_heading;       // 0xffe8
	embed<UiRect> chooser_box;      // 0xfff8
	embed<UiRect> unknown_10008;
	embed<UiRect> leaders_panel;       // 0x10018
	embed<UiRect> capture_panels[4];   // 0x10028, in panel_columns order
	embed<UiRect> leader_controls[4]; // 0x10068
	embed<RegionMap> hit_regions;   // 0x100a8
	embed<Sprite> sprites_before_navigation[2]; // 0x10108, constructed with navigation
	embed<Sprite> navigation[3];        // 0x10160, arrows cut from militaryNAV.pcx
	embed<ScrollBar> page_bars[4];   // 0x101e4, the vertical page controls
	embed<ScrollBar> row_bars[2][6]; // 0x150e4
	embed<ScrollBar> capture_bars[4];  // 0x23de4, in panel_columns order
	int32_t panel_row_limits[4];          // 0x28ce4, corresponding to page_bars
	int32_t row_ranges[2][6];        // 0x28cf4
	int32_t capture_ranges[4];        // 0x28d24
	uint8_t map_cursor;                // 0x28d34
	uint8_t closing;                   // 0x28d35, returned by military_advisor_closing
	uint8_t pad4[2];
	int32_t unknown_28d38;             // 0x28d38, set to 4 while the player menu is open
};
struct MilitaryAdvisor : View<MilitaryAdvisor, MilitaryAdvisorLayout> {
	using View::View;
	Form form() const { return advisor().form(); }
	CIV3_FIELDS(advisor, our_rows, shown_rows, first_leader, leader_count, section_labels, button_text, unknown_34b0, hovered_unit, sounded_unit, hovered_city, sounded_city, shown_player,
	            first_type_row, type_row_count, first_city_row, city_row_count, screen_left, screen_top,
	            chooser_pointed_at, chooser_highlighted, our_cities, shown_cities, pointed_tab, highlighted_tab,
	            caption_font, map_view, close_button, row_columns, panel_columns, our_city_buttons, our_city_scrolls, shown_city_buttons, shown_city_scrolls, our_type_buttons, our_type_scrolls, shown_type_buttons, shown_type_scrolls,
	            our_list_buttons, left_list_edge, shown_list_buttons, right_list_edge, our_hit_rows, shown_hit_rows, our_city_names, our_unit_rows, shown_city_names, shown_unit_rows,
	            tabs, our_heading, shown_heading, chooser_box, unknown_10008, leaders_panel, capture_panels, leader_controls, hit_regions, sprites_before_navigation, navigation, page_bars, row_bars, capture_bars, panel_row_limits, row_ranges, capture_ranges, map_cursor, closing, unknown_28d38)

	Array<Text<0x104>, 37> labels() const { return civ3::cast<Array<Text<0x104>, 37>>(section_labels()[1]); }
	Array<Text<0x104>, 5> capture_text() const { return civ3::cast<Array<Text<0x104>, 5>>(section_labels()[33]); }
};

CIV3_GLOBAL(the_military_advisor, military_advisor, MilitaryAdvisor);

// MSVC 6 vector<UnitRow> operations (0x00576db0 - 0x005778e0).
UnitRow unit_row_make(UnitRow self);
void unit_row_reset(UnitRow self);
void unit_row_copy(UnitRow to, UnitRow from);
UnitRow unit_row_assign(UnitRow self, UnitRow other);
int32_t unit_rows_size(UnitRows self);
void unit_rows_destroy(UnitRows self, gaddr<UnitRow> first, gaddr<UnitRow> last);
gaddr<UnitRow> unit_rows_copy(UnitRows self, gaddr<UnitRow> first, gaddr<UnitRow> last, gaddr<UnitRow> to);
void unit_rows_fill_n(UnitRows self, gaddr<UnitRow> to, uint32_t n, UnitRow value);
void unit_rows_fill(gaddr<UnitRow> first, gaddr<UnitRow> last, UnitRow value);
gaddr<UnitRow> unit_rows_copy_backward(gaddr<UnitRow> first, gaddr<UnitRow> last, gaddr<UnitRow> to);
gaddr<UnitRow> unit_rows_erase(UnitRows self, gaddr<UnitRow> first, gaddr<UnitRow> last);
void unit_rows_insert(UnitRows self, gaddr<UnitRow> at, uint32_t n, UnitRow value);
void unit_rows_resize(UnitRows self, uint32_t n, UnitRow value);
void unit_rows_free(UnitRows self);
void unit_rows_reset(UnitRows self);

int32_t military_advisor_shown_player(MilitaryAdvisor self);
// 0x0042b580
void advisor_say_snippet(AdvisorWords self, int32_t advisor, gaddr<const char> snippet);
void military_advisor_lay_out_rows(MilitaryAdvisor self);
bool military_unit_captured(MilitaryAdvisor self, int32_t player, Unit unit);
void military_draw_text_in(Surface surface, DrawingFont font, gaddr<const char> text, Clip rect);
void unit_rows_clear(UnitRows rows);
int32_t military_advisor_kind(MilitaryAdvisor self);
bool military_advisor_closing(MilitaryAdvisor self);
MilitaryAdvisor military_advisor_construct(MilitaryAdvisor self);
void military_advisor_destruct(MilitaryAdvisor self);
MilitaryAdvisor military_advisor_delete(MilitaryAdvisor self, int32_t flags);
MilitaryAdvisor military_advisor_surface_delete(Surface surface, int32_t flags);

// 0x0056e830, 0x0056ec30, 0x0056f0a0, 0x0056f6b0
void military_advisor_draw_maintenance(MilitaryAdvisor self);
void military_advisor_draw_tabs(MilitaryAdvisor self);
void military_advisor_draw_titles(MilitaryAdvisor self);
void military_advisor_draw_leaders(MilitaryAdvisor self);

// 0x0056f970
void military_advisor_scrolled(MilitaryAdvisor self, int32_t id);
// 0x00570010
void military_advisor_draw_map(Form self, bool redraw, int32_t x, int32_t y);
// 0x005748f0, 0x00574ae0
void military_advisor_scroll_tracked(MilitaryAdvisor self, int32_t id, uint32_t position);
void military_advisor_scroll_set(MilitaryAdvisor self, int32_t id, uint32_t position);
// 0x00574ce0, 0x00575000
void military_advisor_draw_panel_headings(MilitaryAdvisor self);
void military_advisor_draw_taken_units(MilitaryAdvisor self);
// 0x00572fd0, 0x00572990, 0x005741c0
void military_advisor_draw_type_row(MilitaryAdvisor self, int32_t i, int32_t row_on_page, int32_t player);
void military_advisor_list_by_type(MilitaryAdvisor self, int32_t player);
void military_advisor_arrange(MilitaryAdvisor self);

// Hit testing (0x005701c0, 0x00575ae0, 0x00575ca0, 0x00575e20, 0x00576610, 0x00570680, 0x00570780, 0x00570a70).
void military_advisor_hit(MilitaryAdvisor self, int32_t x, int32_t y, gaddr<gaddr<Unit>> out_unit,
                          gaddr<gaddr<City>> out_city);
void military_advisor_panels_hit(MilitaryAdvisor self, int32_t x, int32_t y, gaddr<gaddr<Unit>> out);
void military_advisor_taken_unit(MilitaryAdvisor self, gaddr<gaddr<Unit>> out, int32_t column, int32_t player);
void military_advisor_lost_unit(MilitaryAdvisor self, gaddr<gaddr<Unit>> out, int32_t column, int32_t player);
bool military_advisor_sees(MilitaryAdvisor self, int32_t player);
void military_advisor_row_hit(MilitaryAdvisor self, UiRect rect, int32_t x, int32_t y, int32_t row, int32_t list, gaddr<gaddr<Unit>> out_unit, gaddr<gaddr<City>> out_city);
void military_advisor_city_row_hit(MilitaryAdvisor self, int32_t player, int32_t page, int32_t row, int32_t column, gaddr<gaddr<Unit>> out_unit, gaddr<gaddr<City>> out_city);
void military_advisor_type_row_hit(MilitaryAdvisor self, int32_t player, int32_t page, int32_t row, int32_t column, gaddr<gaddr<Unit>> out_unit, gaddr<gaddr<City>> out_city);

// Input handlers (0x00575fa0, 0x0056fbc0, 0x005710d0, 0x00571d00).
void military_advisor_wheel(MilitaryAdvisor self, int32_t delta, int32_t x, int32_t y);
void military_advisor_mouse_move(Advisor self, int32_t x, int32_t y);
void military_advisor_right_click(MilitaryAdvisor self, int32_t x, int32_t y);
void military_advisor_left_click(MilitaryAdvisor self, int32_t x, int32_t y);

// Context menus (0x00570e20, 0x005711c0).
void military_advisor_choose_player(MilitaryAdvisor self);
void military_advisor_unit_menu(MilitaryAdvisor self, int32_t x, int32_t y, Unit unit);

// 0x0056da90
void military_advisor_reset(MilitaryAdvisor self);
// 0x005736d0
void military_advisor_draw(MilitaryAdvisor self);
// 0x00572340, 0x00572190
void military_advisor_draw_city_row(MilitaryAdvisor self, City city, int32_t row, bool, uint32_t unused);
void military_advisor_draw_cities(MilitaryAdvisor self, int32_t player);

} // namespace civ3::ui


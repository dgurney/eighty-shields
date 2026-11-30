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
#include <span>

namespace civ3 {
struct Advisor;
}

namespace civ3::ui {

// Unit type row backed by an MSVC 6 vector<int> of unit ids.
struct UnitRow {
	uint8_t allocator;                 // 0x00
	uint8_t pad1[3];
	int32_t* first;              // 0x04
	int32_t* last;               // 0x08
	int32_t* end;                // 0x0c
	int32_t count;                     // 0x10
	int32_t type;                      // 0x14, -1 for none
	uint8_t listed;                    // 0x18
	uint8_t pad19[3];
	CIV3_FIELDS(allocator, first, last, end, count, type, listed)
	static const uint32_t size;
	static const uint32_t count_at, type_at, listed_at;
};
inline constexpr uint32_t UnitRow::size = sizeof(UnitRow);
inline constexpr uint32_t UnitRow::count_at = offsetof(UnitRow, count);
inline constexpr uint32_t UnitRow::type_at = offsetof(UnitRow, type);
inline constexpr uint32_t UnitRow::listed_at = offsetof(UnitRow, listed);

// MSVC 6 vector<UnitRow> plus list state.
struct UnitRows {
	uint8_t allocator;                 // 0x00
	uint8_t pad1[3];
	UnitRow* first;        // 0x04
	UnitRow* last;         // 0x08
	UnitRow* end;          // 0x0c
	uint8_t listed;                    // 0x10
	uint8_t pad11[3];
	int32_t row_count;                 // 0x14
	int32_t player;                    // 0x18, -1 for none
	CIV3_FIELDS(allocator, first, last, end, listed, row_count, player)
};

// The screen's two type lists and the state shared by input and drawing.
struct MilitaryAdvisor : Advisor {
	static constexpr bool partial = true;
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	uint32_t attach_window(Window*) override;
	void delete_instance(uint32_t) override;
	uint32_t is_running_modal() override;
	uint32_t input_wheel(int32_t, int32_t, int32_t) override;
	void advisor_screen_made() override;
	uint32_t invoke_button(int32_t) override;
	void mouse_move(uint32_t, uint32_t) override;
	uint32_t left_button_up(int32_t, int32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	void paint() override;
	void reset() override;
	uint32_t frame_extent() override;
	void right_up(uint32_t, uint32_t) override;
	void delete_owned(uint32_t) override;
	int32_t kind() override;
	uint8_t may_close() override;
	uint8_t show_self() override;

	UnitRows our_rows;          // 0x05b8
	UnitRows shown_rows;        // 0x05d4
	Unit* first_leader;          // 0x05f0
	int32_t leader_count;              // 0x05f4
	FixedString<0x104> section_labels[38]; // 0x05f8, MILITARY_ADVISOR
	FixedString<0x104> button_text[8]; // 0x2c90, MILITARY_ADVISOR_BUTTONS
	uint8_t unknown_34b0;
	uint8_t before_hovered_unit[0x35b4 - 0x34b1];
	Unit* hovered_unit;          // 0x35b4
	Unit* sounded_unit;
	struct City* hovered_city;   // 0x35bc
	struct City* sounded_city;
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
	DrawingFont* caption_font; // 0x35fc
	MapView* map_view;          // 0x3600
	Button close_button;        // 0x3604
	int32_t row_columns[4][6];        // 0x3cd8, scroll position for each of the four six-row lists
	int32_t panel_columns[4];         // 0x3d38, ours taken/lost, then shown taken/lost
	Button our_city_buttons[6];
	int32_t our_city_scrolls[6][2];   // 0x6640, each row's x and y
	Button shown_city_buttons[6];
	int32_t shown_city_scrolls[6][2]; // 0x8f68
	Button our_type_buttons[6];
	int32_t our_type_scrolls[6][2];   // 0xb890
	Button shown_type_buttons[6];
	int32_t shown_type_scrolls[6][2]; // 0xe1b8
	Button our_list_buttons[2];
	UiRect left_list_edge;     // 0xef90
	Button shown_list_buttons[2];
	UiRect right_list_edge;    // 0xfd48
	UiRect our_hit_rows[6];  // 0xfd58
	UiRect our_city_names[6];   // 0xfdb8
	UiRect our_unit_rows[6];    // 0xfe18
	UiRect shown_hit_rows[6]; // 0xfe78
	UiRect shown_city_names[6]; // 0xfed8
	UiRect shown_unit_rows[6];  // 0xff38
	UiRect tabs[4];           // 0xff98, each side's two list tabs
	UiRect our_heading;         // 0xffd8
	UiRect shown_heading;       // 0xffe8
	UiRect chooser_box;      // 0xfff8
	UiRect unknown_10008;
	UiRect leaders_panel;       // 0x10018
	UiRect capture_panels[4];   // 0x10028, in panel_columns order
	UiRect leader_controls[4]; // 0x10068
	RegionMap hit_regions;   // 0x100a8
	Sprite sprites_before_navigation[2]; // 0x10108, constructed with navigation
	Sprite navigation[3];        // 0x10160, arrows cut from militaryNAV.pcx
	ScrollBar page_bars[4];   // 0x101e4, the vertical page controls
	ScrollBar row_bars[2][6]; // 0x150e4
	ScrollBar capture_bars[4];  // 0x23de4, in panel_columns order
	int32_t panel_row_limits[4];          // 0x28ce4, corresponding to page_bars
	int32_t row_ranges[2][6];        // 0x28cf4
	int32_t capture_ranges[4];        // 0x28d24
	uint8_t map_cursor;                // 0x28d34
	uint8_t closing;                   // 0x28d35, returned by military_advisor_closing
	uint8_t pad4[2];
	int32_t unknown_28d38;             // 0x28d38, set to 4 while the player menu is open
	Form* form() { return this; }
	CIV3_FIELDS(our_rows, shown_rows, first_leader, leader_count, section_labels, button_text, unknown_34b0, hovered_unit, sounded_unit, hovered_city, sounded_city, shown_player,
	            first_type_row, type_row_count, first_city_row, city_row_count, screen_left, screen_top,
	            chooser_pointed_at, chooser_highlighted, our_cities, shown_cities, pointed_tab, highlighted_tab,
	            caption_font, map_view, close_button, row_columns, panel_columns, our_city_buttons, our_city_scrolls, shown_city_buttons, shown_city_scrolls, our_type_buttons, our_type_scrolls, shown_type_buttons, shown_type_scrolls,
	            our_list_buttons, left_list_edge, shown_list_buttons, right_list_edge, our_hit_rows, shown_hit_rows, our_city_names, our_unit_rows, shown_city_names, shown_unit_rows,
	            tabs, our_heading, shown_heading, chooser_box, unknown_10008, leaders_panel, capture_panels, leader_controls, hit_regions, sprites_before_navigation, navigation, page_bars, row_bars, capture_bars, panel_row_limits, row_ranges, capture_ranges, map_cursor, closing, unknown_28d38)

	std::span<FixedString<0x104>, 37> labels() { return std::span<FixedString<0x104>, 37>(&section_labels[1], 37); }
	std::span<FixedString<0x104>, 5> capture_text() { return std::span<FixedString<0x104>, 5>(&section_labels[33], 5); }
};

// MSVC 6 vector<UnitRow> operations (0x00576db0 - 0x005778e0).
UnitRow* unit_row_make(UnitRow* self);
void unit_row_reset(UnitRow* self);
void unit_row_copy(UnitRow* to, UnitRow* from);
UnitRow* unit_row_assign(UnitRow* self, UnitRow* other);
int32_t unit_rows_size(UnitRows* self);
void unit_rows_destroy(UnitRows* self, UnitRow* first, UnitRow* last);
UnitRow* unit_rows_copy(UnitRows* self, UnitRow* first, UnitRow* last, UnitRow* to);
void unit_rows_fill_n(UnitRows* self, UnitRow* to, uint32_t n, UnitRow* value);
void unit_rows_fill(UnitRow* first, UnitRow* last, UnitRow* value);
UnitRow* unit_rows_copy_backward(UnitRow* first, UnitRow* last, UnitRow* to);
UnitRow* unit_rows_erase(UnitRows* self, UnitRow* first, UnitRow* last);
void unit_rows_insert(UnitRows* self, UnitRow* at, uint32_t n, UnitRow* value);
void unit_rows_resize(UnitRows* self, uint32_t n, UnitRow* value);
void unit_rows_free(UnitRows* self);
void unit_rows_reset(UnitRows* self);

int32_t military_advisor_shown_player(MilitaryAdvisor* self);
// 0x0042b580
void advisor_say_snippet(AdvisorWords* self, int32_t advisor, const char* snippet);
void military_advisor_lay_out_rows(MilitaryAdvisor* self);
bool military_unit_captured(MilitaryAdvisor* self, int32_t player, Unit* unit);
void military_draw_text_in(Surface* surface, DrawingFont* font, const char* text, Clip* rect);
void unit_rows_clear(UnitRows* rows);
int32_t military_advisor_kind(MilitaryAdvisor* self);
bool military_advisor_closing(MilitaryAdvisor* self);
MilitaryAdvisor* military_advisor_construct(MilitaryAdvisor* self);
void military_advisor_destruct(MilitaryAdvisor* self);
MilitaryAdvisor* military_advisor_delete(MilitaryAdvisor* self, int32_t flags);
MilitaryAdvisor* military_advisor_surface_delete(Surface* surface, int32_t flags);

// 0x0056e830, 0x0056ec30, 0x0056f0a0, 0x0056f6b0
void military_advisor_draw_maintenance(MilitaryAdvisor* self);
void military_advisor_draw_tabs(MilitaryAdvisor* self);
void military_advisor_draw_titles(MilitaryAdvisor* self);
void military_advisor_draw_leaders(MilitaryAdvisor* self);

// 0x0056f970
void military_advisor_scrolled(MilitaryAdvisor* self, int32_t id);
// 0x00570010
void military_advisor_draw_map(Form* self, bool redraw, int32_t x, int32_t y);
// 0x005748f0, 0x00574ae0
void military_advisor_scroll_tracked(MilitaryAdvisor* self, int32_t id, uint32_t position);
void military_advisor_scroll_set(MilitaryAdvisor* self, int32_t id, uint32_t position);
// 0x00574ce0, 0x00575000
void military_advisor_draw_panel_headings(MilitaryAdvisor* self);
void military_advisor_draw_taken_units(MilitaryAdvisor* self);
// 0x00572fd0, 0x00572990, 0x005741c0
void military_advisor_draw_type_row(MilitaryAdvisor* self, int32_t i, int32_t row_on_page, int32_t player);
void military_advisor_list_by_type(MilitaryAdvisor* self, int32_t player);
void military_advisor_arrange(MilitaryAdvisor* self);

// Hit testing (0x005701c0, 0x00575ae0, 0x00575ca0, 0x00575e20, 0x00576610, 0x00570680, 0x00570780, 0x00570a70).
void military_advisor_hit(MilitaryAdvisor* self, int32_t x, int32_t y, Unit** out_unit,
                          City** out_city);
void military_advisor_panels_hit(MilitaryAdvisor* self, int32_t x, int32_t y, Unit** out);
void military_advisor_taken_unit(MilitaryAdvisor* self, Unit** out, int32_t column, int32_t player);
void military_advisor_lost_unit(MilitaryAdvisor* self, Unit** out, int32_t column, int32_t player);
bool military_advisor_sees(MilitaryAdvisor* self, int32_t player);
void military_advisor_row_hit(MilitaryAdvisor* self, UiRect* rect, int32_t x, int32_t y, int32_t row, int32_t list, Unit** out_unit, City** out_city);
void military_advisor_city_row_hit(MilitaryAdvisor* self, int32_t player, int32_t page, int32_t row, int32_t column, Unit** out_unit, City** out_city);
void military_advisor_type_row_hit(MilitaryAdvisor* self, int32_t player, int32_t page, int32_t row, int32_t column, Unit** out_unit, City** out_city);

// Input handlers (0x00575fa0, 0x0056fbc0, 0x005710d0, 0x00571d00).
void military_advisor_wheel(MilitaryAdvisor* self, int32_t delta, int32_t x, int32_t y);
void military_advisor_mouse_move(Advisor* self, int32_t x, int32_t y);
void military_advisor_right_click(MilitaryAdvisor* self, int32_t x, int32_t y);
void military_advisor_left_click(MilitaryAdvisor* self, int32_t x, int32_t y);

// Context menus (0x00570e20, 0x005711c0).
void military_advisor_choose_player(MilitaryAdvisor* self);
void military_advisor_unit_menu(MilitaryAdvisor* self, int32_t x, int32_t y, Unit* unit);

// 0x0056da90
void military_advisor_reset(MilitaryAdvisor* self);
// 0x005736d0
void military_advisor_draw(MilitaryAdvisor* self);
// 0x00572340, 0x00572190
void military_advisor_draw_city_row(MilitaryAdvisor* self, City* city, int32_t row, bool, uint32_t unused);
void military_advisor_draw_cities(MilitaryAdvisor* self, int32_t player);

} // namespace civ3::ui


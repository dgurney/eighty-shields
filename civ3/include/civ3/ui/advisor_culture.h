// Cultural advisor screen (F5).
#pragma once

#include "civ3/ui/advisor_base.h"

#include "civ3/game/game.h"
#include "civ3/guest/native.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/controls.h"

namespace civ3 {
struct MapView;
}

namespace civ3 {
struct City;
struct Culture;
}

namespace civ3::ui {

struct CultureAdvisor : Advisor {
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
	uint32_t left_double_click(int32_t, int32_t) override;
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

	FixedString<0x104> labels[30];     // 0x05b8
	FixedString<0x104> button_text[4]; // 0x2430, CULTURE_ADVISOR_BUTTONS
	uint8_t unknown_2840;              // 0x2840, cleared on initialization
	uint8_t pad1[0x2944 - 0x2841];
	DrawingFont* row_font;       // 0x2944
	int32_t first_city;                // 0x2948, first row shown
	int32_t city_count;                // 0x294c
	int32_t city_ids[512];             // 0x2950, in the selected sort order
	int32_t selected_row;              // 0x3150
	int32_t building_count;            // 0x3154
	int32_t first_building;            // 0x3158
	int32_t shown_buildings[7];        // 0x315c
	int32_t previous_first_city;       // 0x3178
	int32_t previous_first_building;   // 0x317c
	int32_t hovered_row;               // 0x3180
	int32_t sounded_row;               // 0x3184
	int32_t ascending[7];              // 0x3188
	int32_t sorted_ascending[7];       // 0x31a4
	int32_t column;                    // 0x31c0
	int32_t sorted_column;             // 0x31c4
	uint8_t cursor_set;                // 0x31c8
	uint8_t keeps_art;                 // 0x31c9
	uint8_t pad2[0x31cc - 0x31ca];
	Button unused_buttons[4];
	Button view_button;         // 0x4d1c
	Button close_button;        // 0x53f0
	int32_t map_frame[8];              // 0x5ac4
	UiRect row_boxes[8];         // 0x5ae4
	UiRect building_boxes[7];    // 0x5b64
	RegionMap regions;           // 0x5bd4
	Sprite* arrow;               // 0x5c34
	Sprite* meter;               // 0x5c38
	Sprite* view_icons;          // 0x5c3c
	MapView* map;                 // 0x5c40
	ScrollBar rows_bar;         // 0x5c44
	ScrollBar buildings_bar;    // 0x7004
	Form* form() { return this; }
	CIV3_FIELDS(labels, button_text, unknown_2840, row_font, first_city, city_count, city_ids, selected_row, building_count,
	            first_building, shown_buildings, previous_first_city, previous_first_building, hovered_row, sounded_row,
	            ascending, sorted_ascending, column, sorted_column, cursor_set, keeps_art, unused_buttons, view_button, close_button,
	            map_frame, row_boxes, building_boxes, regions, arrow, meter, view_icons, map, rows_bar, buildings_bar)
	Sprite* city_view_sprites() const { return static_cast<Sprite*>(view_icons); }

	void init();
	void command(int32_t id);
	void draw_titles();
	void draw_cities();
	void draw_row(City* city, int32_t row);
	void draw_total();
	void draw_buildings();
	void draw_map(bool redraw, int32_t x, int32_t y);
	void left_up(int32_t x, int32_t y);
	void scrolled(int32_t which, int32_t position);
	void select_city(City* city);
	void wheel(int32_t delta, int32_t x, int32_t y);
	void double_click(int32_t x, int32_t y);
	void list_cities();
	void header_click(int32_t x, int32_t y, bool shift);
	void sort();
	// The words' tests (AdvisorWords::culture_advice).
	bool opinion_advice();
	bool wonder_advice();
	bool improvement_advice();
	void destruct();
	// The screen made ready for a new game.
	void reset_for_game();
};

bool culture_date_after(Date* self, Date* other);
// 0x004fc4c0
bool date_before(Date* self, Date* other);

// Splits a city's per-turn culture into wonders, buildings, and other income; any output may be null.
void culture_city_points(Culture* self, City* city, int32_t* wonders, int32_t* buildings, int32_t* rest);

char* culture_compare_text(void* self, int32_t mine, int32_t theirs);
Form* culture_advisor_construct(Form* self);

} // namespace civ3::ui


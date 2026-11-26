// The cultural advisor's screen (F5): the list of the player's cities with
// their culture, sorted by a column, and the chosen city's map and buildings.
#pragma once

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

struct CultureAdvisorLayout {
	static constexpr bool partial = true;

	embed<Form> form;
	uint8_t advisor_members[0x5b4 - 0x574];
	int32_t hovered_region;
	char labels[30][0x104];            // 0x05b8
	char button_text[4][0x104];        // 0x2430, CULTURE_ADVISOR_BUTTONS
	uint8_t unknown_2840;              // 0x2840, cleared on initialization
	uint8_t pad1[0x2944 - 0x2841];
	gaddr<DrawingFont> row_font;       // 0x2944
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
	embed<Button> unused_buttons[4];
	embed<Button> view_button;         // 0x4d1c
	embed<Button> close_button;        // 0x53f0
	int32_t map_frame[8];              // 0x5ac4
	embed<UiRect> row_boxes[8];         // 0x5ae4
	embed<UiRect> building_boxes[7];    // 0x5b64
	embed<RegionMap> regions;           // 0x5bd4
	gaddr<Sprite> arrow;               // 0x5c34
	gaddr<Sprite> meter;               // 0x5c38
	gaddr<Sprite> view_icons;          // 0x5c3c
	gaddr<MapView> map;                 // 0x5c40
	embed<ScrollBar> rows_bar;         // 0x5c44
	embed<ScrollBar> buildings_bar;    // 0x7004
};
static_assert(offsetof(CultureAdvisorLayout, hovered_region) == 0x5b4);
static_assert(offsetof(CultureAdvisorLayout, labels) == 0x5b8);
static_assert(offsetof(CultureAdvisorLayout, unknown_2840) == 0x2840);
static_assert(offsetof(CultureAdvisorLayout, row_font) == 0x2944);
static_assert(offsetof(CultureAdvisorLayout, city_ids) == 0x2950);
static_assert(offsetof(CultureAdvisorLayout, selected_row) == 0x3150);
static_assert(offsetof(CultureAdvisorLayout, shown_buildings) == 0x315c);
static_assert(offsetof(CultureAdvisorLayout, ascending) == 0x3188);
static_assert(offsetof(CultureAdvisorLayout, column) == 0x31c0);
static_assert(offsetof(CultureAdvisorLayout, cursor_set) == 0x31c8);
static_assert(offsetof(CultureAdvisorLayout, view_button) == 0x4d1c);
static_assert(offsetof(CultureAdvisorLayout, close_button) == 0x53f0);
static_assert(offsetof(CultureAdvisorLayout, map_frame) == 0x5ac4);
static_assert(offsetof(CultureAdvisorLayout, row_boxes) == 0x5ae4);
static_assert(offsetof(CultureAdvisorLayout, building_boxes) == 0x5b64);
static_assert(offsetof(CultureAdvisorLayout, regions) == 0x5bd4);
static_assert(offsetof(CultureAdvisorLayout, rows_bar) == 0x5c44);
static_assert(offsetof(CultureAdvisorLayout, buildings_bar) == 0x7004);

struct CultureAdvisor : View<CultureAdvisor, CultureAdvisorLayout> {
	using View::View;
	CIV3_FIELDS(form, hovered_region, labels, button_text, unknown_2840, row_font, first_city, city_count, city_ids, selected_row, building_count,
	            first_building, shown_buildings, previous_first_city, previous_first_building, hovered_row, sounded_row,
	            ascending, sorted_ascending, column, sorted_column, cursor_set, keeps_art, unused_buttons, view_button, close_button,
	            map_frame, row_boxes, building_boxes, regions, arrow, meter, view_icons, map, rows_bar, buildings_bar)
	Array<Sprite, 3> city_view_sprites() const { return at_address<Array<Sprite, 3>>(view_icons().get()); }
};

CIV3_GLOBAL(the_culture_advisor, culture_advisor, CultureAdvisor);

// A date whose calendar (0x5c, 0 by years, 1 by months, 2 by weeks [guess])
// falls after another's by that calendar's fields; its parts that are 0 count as 1.
bool culture_date_after(rc::Cpu& c, Date self, Date other);
// Whether it falls before another's (0x004fc4c0): by years an earlier
// year, by months an earlier year or month of the same year, and by weeks
// the same year.
bool date_before(rc::Cpu& c, Date self, Date other);

// A city's culture a turn as `this` (the player's) sees it: what its wonders
// earn, what its other buildings earn, and the rest of its income. Each output
// but `rest` is a total the buildings add to; any may be null.
void culture_city_points(rc::Cpu& c, Culture self, City city, gaddr<int32_t> wonders, gaddr<int32_t> buildings,
                         gaddr<int32_t> rest);

// The screen's fields, after its window's constructor. Its layout, its
// fonts, its close button with its tooltip, and its two scroll bars, hidden.
void culture_advisor_init(rc::Cpu& c, Form self);

// The button with this id pressed (slot 0xd4): 0x17 closes through the parent's
// slot, 0 goes to the chosen city's aerial view.
void culture_advisor_command(rc::Cpu& c, Form self, int32_t id);

void culture_advisor_paint(rc::Cpu& c, Form self);
void culture_advisor_draw_titles(rc::Cpu& c, Form self);
void culture_advisor_draw_cities(rc::Cpu& c, Form self);
void culture_advisor_draw_row(rc::Cpu& c, Form self, City city, int32_t row);
void culture_advisor_draw_total(rc::Cpu& c, Form self);
void culture_advisor_draw_buildings(rc::Cpu& c, Form self);
void culture_advisor_draw_map(rc::Cpu& c, Form self, bool redraw, int32_t x, int32_t y);

void culture_advisor_left_up(rc::Cpu& c, Form self, int32_t x, int32_t y);
void culture_advisor_scrolled(rc::Cpu& c, Form self, int32_t which, int32_t position);
void culture_advisor_select_city(rc::Cpu& c, Form self, City city);
void culture_advisor_right_up(rc::Cpu& c, Form self, int32_t x, int32_t y);
bool culture_advisor_release(rc::Cpu& c, Form self);
void culture_advisor_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y);
void culture_advisor_wheel(rc::Cpu& c, Form self, int32_t delta, int32_t x, int32_t y);
void culture_advisor_double_click(rc::Cpu& c, Form self, int32_t x, int32_t y);
void culture_advisor_list_cities(rc::Cpu& c, Form self);
void culture_advisor_header_click(rc::Cpu& c, Form self, int32_t x, int32_t y, bool shift);
void culture_advisor_sort(rc::Cpu& c, Form self);

// Which advisor it is (slot 0x170), and whether it keeps its art (0x31c9).
int32_t culture_advisor_kind(rc::Cpu& c, Form self);
uint8_t culture_advisor_keeps_art(rc::Cpu& c, Form self);
// How a culture compares with another's (its text), and the parameters of
// the cultural advisor's words (CULTURALADVICEOPINION, WONDER,
// IMPROVEMENT); whether each has something to speak of.
gaddr<char> culture_compare_text(rc::Cpu& c, gaddr<void> self, int32_t mine, int32_t theirs);
bool culture_advisor_opinion_advice(rc::Cpu& c, CultureAdvisor self);
bool culture_advisor_wonder_advice(rc::Cpu& c, CultureAdvisor self);
bool culture_advisor_improvement_advice(rc::Cpu& c, CultureAdvisor self);
// Its constructor and destructor (the global culture_advisor's).
Form culture_advisor_construct(rc::Cpu& c, Form self);
void culture_advisor_destruct(rc::Cpu& c, Form self);
// Its scalar deleting destructor, and the same from its surface's place.
Form culture_advisor_delete(rc::Cpu& c, Form self, int32_t flags);
Form culture_advisor_delete_from_surface(rc::Cpu& c, Surface surface, int32_t flags);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::culture_date_after, culture_date_after);
CIV3_NATIVE(thiscall, civ3::ui::date_before, date_before);
CIV3_NATIVE(thiscall, civ3::ui::culture_city_points, culture_city_points);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_init, culture_advisor_init);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_command, culture_advisor_command);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_paint, culture_advisor_paint);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_draw_titles, culture_advisor_draw_titles);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_draw_cities, culture_advisor_draw_cities);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_draw_row, culture_advisor_draw_row);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_draw_total, culture_advisor_draw_total);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_draw_buildings, culture_advisor_draw_buildings);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_draw_map, culture_advisor_draw_map);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_left_up, culture_advisor_left_up);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_scrolled, culture_advisor_scrolled);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_select_city, culture_advisor_select_city);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_right_up, culture_advisor_right_up);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_release, culture_advisor_release);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_mouse_move, culture_advisor_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_wheel, culture_advisor_wheel);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_double_click, culture_advisor_double_click);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_list_cities, culture_advisor_list_cities);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_header_click, culture_advisor_header_click);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_sort, culture_advisor_sort);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_kind, culture_advisor_kind);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_keeps_art, culture_advisor_keeps_art);
CIV3_NATIVE(thiscall, civ3::ui::culture_compare_text, culture_compare_text);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_opinion_advice, culture_advisor_opinion_advice);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_wonder_advice, culture_advisor_wonder_advice);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_improvement_advice, culture_advisor_improvement_advice);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_construct, culture_advisor_construct);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_destruct, culture_advisor_destruct);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_delete, culture_advisor_delete);
CIV3_NATIVE(thiscall, civ3::ui::culture_advisor_delete_from_surface, culture_advisor_delete_from_surface);

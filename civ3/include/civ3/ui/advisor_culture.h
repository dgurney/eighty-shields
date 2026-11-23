// The cultural advisor's screen (F5): the list of the player's cities with
// their culture, sorted by a column, and the chosen city's map and buildings.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::ui {

// A date whose calendar (0x5c, 0 by years, 1 by months, 2 by weeks [guess])
// falls after another's by that calendar's fields; its parts that are 0 count as 1.
bool culture_date_after(rc::Cpu& c, uint32_t self, uint32_t other);
// Whether it falls before another's (0x004fc4c0): by years an earlier
// year, by months an earlier year or month of the same year, and by weeks
// the same year.
bool date_before(rc::Cpu& c, uint32_t self, uint32_t other);

// A city's culture a turn as `this` (the player's) sees it: what its wonders
// earn, what its other buildings earn, and the rest of its income. Each output
// but `rest` is a total the buildings add to; any may be null.
void culture_city_points(rc::Cpu& c, uint32_t self, uint32_t city, gaddr<int32_t> wonders, gaddr<int32_t> buildings,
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
void culture_advisor_draw_row(rc::Cpu& c, Form self, uint32_t city, int32_t row);
void culture_advisor_draw_total(rc::Cpu& c, Form self);
void culture_advisor_draw_buildings(rc::Cpu& c, Form self);
void culture_advisor_draw_map(rc::Cpu& c, Form self, bool redraw, int32_t x, int32_t y);

void culture_advisor_left_up(rc::Cpu& c, Form self, int32_t x, int32_t y);
void culture_advisor_scrolled(rc::Cpu& c, Form self, int32_t which, int32_t position);
void culture_advisor_select_city(rc::Cpu& c, Form self, uint32_t city);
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
uint32_t culture_compare_text(rc::Cpu& c, uint32_t self, int32_t mine, int32_t theirs);
bool culture_advisor_opinion_advice(rc::Cpu& c, uint32_t self);
bool culture_advisor_wonder_advice(rc::Cpu& c, uint32_t self);
bool culture_advisor_improvement_advice(rc::Cpu& c, uint32_t self);
// Its constructor and destructor (the global culture_advisor's).
Form culture_advisor_construct(rc::Cpu& c, Form self);
void culture_advisor_destruct(rc::Cpu& c, Form self);
// Its scalar deleting destructor, and the same from its surface's place.
uint32_t culture_advisor_delete(rc::Cpu& c, Form self, int32_t flags);
uint32_t culture_advisor_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags);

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

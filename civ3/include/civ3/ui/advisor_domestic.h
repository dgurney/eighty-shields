// The domestic advisor's screen (F1): the list of the player's cities by a
// column, what they make and what the sliders of science and luxury take of it.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::game {

// What the income panel asks of a player. A palace-like small wonder's gold,
// at most 50 [guess]; what the others pay it; what its cities' luxury costs
// [guess]; and all it pays a turn.
int32_t player_small_wonder_income(rc::Cpu& c, uint32_t player);
int32_t player_tribute_income(rc::Cpu& c, uint32_t player);
int32_t player_cities_luxury_upkeep(rc::Cpu& c, uint32_t player);
int32_t player_total_costs(rc::Cpu& c, uint32_t player);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::player_small_wonder_income, player_small_wonder_income);
CIV3_NATIVE(thiscall, civ3::game::player_tribute_income, player_tribute_income);
CIV3_NATIVE(thiscall, civ3::game::player_cities_luxury_upkeep, player_cities_luxury_upkeep);
CIV3_NATIVE(thiscall, civ3::game::player_total_costs, player_total_costs);

namespace civ3::ui {

namespace domestic {
// Its list's fields, by their places in the form: the first row shown, the
// rows' count (16 bits each) and the cities' ids by row (16 bits each).
inline constexpr uint32_t top_at = 0x401c, count_at = 0x401e, ids_at = 0x4080;
} // namespace domestic

// The screen's fields, after its window's constructor: its layout, its regions
// and its scroll bar, then its arrangement (domestic_advisor_arrange).
void domestic_advisor_init(rc::Cpu& c, Form self);
// A key (slot 0x8c): up and down scroll a row. Whether it was one of those.
int32_t domestic_advisor_key(rc::Cpu& c, Form self, uint32_t character, int32_t key);
void domestic_advisor_paint(rc::Cpu& c, Form self);
// The screen's player's cities listed (0x0051f280): their ids, and the top
// kept within them (below 0 with fewer than the rows, as the original has it).
void domestic_advisor_list_cities(rc::Cpu& c, Form self);
// The science (0x00522080) or luxury (0x00522260) rate moved by `delta`
// tenths, within the government's cap and the ten; in a network game the
// change is sent instead.
void domestic_advisor_set_science(rc::Cpu& c, Form self, int32_t delta);
void domestic_advisor_set_luxury(rc::Cpu& c, Form self, int32_t delta);
// The sliders' four arrows and the close button made at their boxes, all
// hidden (0x00522890).
void domestic_advisor_arrange(rc::Cpu& c, Form self);
// The government's panel (0x00520c60): its label, button and name, the
// mobilization's where the player knows a tech of its flag, and the
// cities' scroll bar, shown where they do not fit.
void domestic_advisor_draw_government(rc::Cpu& c, Form self);
// The list's headers and its rows: each city's name, its yields, upkeep and citizens, what it builds.
void domestic_advisor_draw_cities(rc::Cpu& c, Form self);
// The income panel: what comes in and goes out, the balance and the research.
void domestic_advisor_draw_income(rc::Cpu& c, Form self);
void domestic_advisor_draw_title(rc::Cpu& c, Form self);
void domestic_advisor_draw_icons(rc::Cpu& c, Form self);
void domestic_advisor_draw_sliders(rc::Cpu& c, Form self);
void domestic_advisor_left_up(rc::Cpu& c, Form self, int32_t x, int32_t y);
void domestic_advisor_right_up(rc::Cpu& c, Form self, int32_t x, int32_t y);
void domestic_advisor_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y);
// The tip of the column under the mouse, shown once: its index, or 8 for none.
int32_t domestic_advisor_column_tip(rc::Cpu& c, Form self, int32_t x, int32_t y);
// A slider's button pressed (slot 0x78) and let go (slot 0x7c).
void domestic_advisor_press(rc::Cpu& c, Form self, int32_t x, int32_t y);
void domestic_advisor_release_drag(rc::Cpu& c, Form self, int32_t x, int32_t y);
void domestic_advisor_scrolled(rc::Cpu& c, Form self, int32_t which, int32_t position);
// The Civilopedia's page on a column or a button.
void domestic_advisor_help_at(rc::Cpu& c, Form self, int32_t x, int32_t y);
void domestic_advisor_header_click(rc::Cpu& c, Form self, int32_t x, int32_t y, bool shift);
void domestic_advisor_sort(rc::Cpu& c, Form self);
bool domestic_advisor_release(rc::Cpu& c, Form self);
void domestic_advisor_wheel(rc::Cpu& c, Form self, int32_t delta, int32_t x, int32_t y);
// The button with this id pressed (slot 0xd4): 0 to 3 the sliders' arrows, 4 closes through the parent's slot.
void domestic_advisor_command(rc::Cpu& c, Form self, int32_t id);
// What a city builds, its icon drawn: a unit's or an improvement's.
void city_draw_order_icon(rc::Cpu& c, uint32_t city, uint32_t surface, int32_t x, int32_t y);
// The parameters of the domestic advisor's words on a city's growth and
// on its mood (DOMESTICADVICECITYSIZE, DOMESTICADVICEHAPPINESS). Whether
// the list has a city to speak of.
bool domestic_advisor_city_advice(rc::Cpu& c, Form self);
bool domestic_advisor_happiness_advice(rc::Cpu& c, Form self);
uint8_t domestic_advisor_keeps_art(rc::Cpu& c, Form self);
// Its constructor and destructor.
Form domestic_advisor_construct(rc::Cpu& c, Form self);
void domestic_advisor_destruct(rc::Cpu& c, Form self);
uint32_t domestic_advisor_delete(rc::Cpu& c, Form self, int32_t flags);
uint32_t domestic_advisor_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_init, domestic_advisor_init);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_key, domestic_advisor_key);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_paint, domestic_advisor_paint);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_draw_cities, domestic_advisor_draw_cities);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_draw_income, domestic_advisor_draw_income);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_draw_title, domestic_advisor_draw_title);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_draw_icons, domestic_advisor_draw_icons);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_draw_sliders, domestic_advisor_draw_sliders);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_left_up, domestic_advisor_left_up);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_right_up, domestic_advisor_right_up);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_mouse_move, domestic_advisor_mouse_move);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_column_tip, domestic_advisor_column_tip);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_press, domestic_advisor_press);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_release_drag, domestic_advisor_release_drag);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_scrolled, domestic_advisor_scrolled);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_help_at, domestic_advisor_help_at);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_header_click, domestic_advisor_header_click);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_sort, domestic_advisor_sort);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_release, domestic_advisor_release);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_wheel, domestic_advisor_wheel);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_command, domestic_advisor_command);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_city_advice, domestic_advisor_city_advice);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_happiness_advice, domestic_advisor_happiness_advice);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_keeps_art, domestic_advisor_keeps_art);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_construct, domestic_advisor_construct);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_destruct, domestic_advisor_destruct);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_delete, domestic_advisor_delete);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_delete_from_surface, domestic_advisor_delete_from_surface);
CIV3_NATIVE(thiscall, civ3::ui::city_draw_order_icon, city_draw_order_icon);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_list_cities, domestic_advisor_list_cities);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_set_science, domestic_advisor_set_science);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_set_luxury, domestic_advisor_set_luxury);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_arrange, domestic_advisor_arrange);
CIV3_NATIVE(thiscall, civ3::ui::domestic_advisor_draw_government, domestic_advisor_draw_government);

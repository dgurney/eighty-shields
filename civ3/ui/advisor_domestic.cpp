// The domestic advisor's screen (civ3/include/civ3/ui/advisor_domestic.h).

#include "civ3/ui/advisor_domestic.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/city_draw.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisor_text.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/regions.h"

#include <array>
#include <cstring>
#include <string>

CIV3_HAND_WRITTEN(advisor_click);
CIV3_HAND_WRITTEN(advisor_mouse_move);
CIV3_HAND_WRITTEN(advisor_draw);
CIV3_HAND_WRITTEN(advisors_hover_tabs);
CIV3_HAND_WRITTEN(city_citizen_menu);
CIV3_HAND_WRITTEN(citizen_set_tip);
CIV3_HAND_WRITTEN(city_cycle_specialist_type);
CIV3_HAND_WRITTEN(city_zoom_to);
CIV3_HAND_WRITTEN(civilopedia_open);
CIV3_HAND_WRITTEN(date_before);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(scroll_bar_set_position);
CIV3_HAND_WRITTEN(scroll_bar_set_range);
CIV3_HAND_WRITTEN(button_set_tooltip);
CIV3_RECOMPILED(mp_send_rate_change);
CIV3_HAND_WRITTEN(player_gnp);
CIV3_HAND_WRITTEN(player_total_income);
CIV3_HAND_WRITTEN(player_research_name);
CIV3_HAND_WRITTEN(player_research_turns_text);
CIV3_HAND_WRITTEN(player_cities_gold);
CIV3_HAND_WRITTEN(player_cities_science);
CIV3_HAND_WRITTEN(player_cities_corruption);
CIV3_HAND_WRITTEN(player_units_maintenance);
CIV3_HAND_WRITTEN(player_gold_paid);
CIV3_HAND_WRITTEN(player_compute_income);
CIV3_RECOMPILED(_stricmp);
CIV3_HAND_WRITTEN(player_count_wonders_with_small_flag);
CIV3_HAND_WRITTEN(government_unit_support);
CIV3_HAND_WRITTEN(player_maintenance_free_units);
CIV3_HAND_WRITTEN(player_free_unit_count);
CIV3_HAND_WRITTEN(player_improvements_maintenance);
CIV3_HAND_WRITTEN(main_screen_production_menu);
CIV3_HAND_WRITTEN(main_screen_confirm_revolution);
CIV3_HAND_WRITTEN(main_screen_m_key);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(scroll_bar_defaults_small);
CIV3_HAND_WRITTEN(text_spread);
CIV3_HAND_WRITTEN(city_order_turns);
CIV3_HAND_WRITTEN(surface_draw_text_right_with_font);
CIV3_HAND_WRITTEN(surface_draw_text_right_width_with_font);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at_with_font);
CIV3_HAND_WRITTEN(city_can_draft);
CIV3_HAND_WRITTEN(city_citizens_in_mood);
CIV3_HAND_WRITTEN(city_net_commerce);
CIV3_HAND_WRITTEN(feedback_stop);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(player_knows_tech_with_flags);
CIV3_HAND_WRITTEN(region_map_add);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(surface_copy_same_area);
CIV3_HAND_WRITTEN(surface_draw_text_area_with_font);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(window_refresh);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(window_shown);

namespace civ3::ui {

namespace {

using namespace advisor_text;

// The screen's fields, by their places in the form.
constexpr uint32_t parent_at = 0x130, surface_at = 0x274;
constexpr uint32_t opened_at = 0x5ac, quiet_at = 0x57c, labels_at = 0x5b8, line = 0x104;
constexpr uint32_t row_boxes_at = 0x3d94, order_boxes_at = 0x3e24;
constexpr uint32_t tip_rect_at = 0x3efc, tip_row_at = 0x3ef8, tip_citizen_at = 0x3f0c;
using domestic::top_at, domestic::count_at, domestic::ids_at;
constexpr uint32_t regions_at = 0x4020;
constexpr uint32_t science_box_at = 0x4480, luxury_box_at = 0x4490, government_box_at = 0x44a0, mobilize_box_at = 0x44b0;
constexpr uint32_t dragging_at = 0x44d8, tips_at = 0x44da, tips_rest_at = 0x44de;
constexpr uint32_t ascending_at = 0x44e4, sorted_ascending_at = 0x4520, column_at = 0x455c, sorted_column_at = 0x4560;
constexpr uint32_t cursor_set_at = 0x4564, hovered_at = 0x4568, order_hover_at = 0x456c;
constexpr uint32_t bar_at = 0x45a8, bar_position_at = 0x4b34;
constexpr uint32_t button_art_at = 0x459c, pressed_art_at = 0x45a4;
constexpr uint32_t science_track_at = 0x59a8, luxury_track_at = 0x59b8, plus_art_at = 0x59cc, minus_art_at = 0x59c8;
constexpr uint32_t panel_shown_at = 0x7bf4, panel_at = 0x7bf8, hover_row_at = 0x7bfc, heard_row_at = 0x7c00, keeps_art_at = 0x7c04;
// The window's slots.
constexpr uint32_t slot_hide = 0x8, slot_refresh = Window::refresh, slot_command = 0xd4;
constexpr uint32_t rows = 9;
constexpr uint32_t player_size = 0x20e4;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
uint32_t rd(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }
int32_t rds(const rc::Cpu& c, uint32_t at) { return s32(rc::rd32(c.mem, at)); }
int32_t field(const rc::Cpu& c, Form self, uint32_t at) { return rds(c, self.addr + at); }
void set_field(rc::Cpu& c, Form self, uint32_t at, int32_t v) { rc::wr32(c.mem, self.addr + at, u32(v)); }
int32_t field16(const rc::Cpu& c, Form self, uint32_t at) { return static_cast<int16_t>(rc::rd16(c.mem, self.addr + at)); }
uint32_t surface_of(Form self) { return self.addr + surface_at; }
void refresh(rc::Cpu& c, Form self) { call_virtual(c, self.addr, slot_refresh); }

// The id a row holds, the list's top counted in.
int32_t row_id(const rc::Cpu& c, Form self, int32_t row) {
	return field16(c, self, ids_at + 2 * u32(field16(c, self, top_at) + row));
}

bool in_box(const rc::Cpu& c, Form self, uint32_t at, int32_t x, int32_t y) {
	return x >= field(c, self, at) && x <= field(c, self, at + 8) && y <= field(c, self, at + 12) && y >= field(c, self, at + 4);
}

// What the mouse is over: the region's id, -1 where it is over none.
int32_t region_id_at(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	// The id, which the map fills through a pointer to it; the call goes below it.
	constexpr uint32_t depth = 4;
	const uint32_t id = c.esp - depth;
	const int32_t found = direct_at<region_map_at>(c, depth, RegionMap(c, self.addr + regions_at), x, y, gaddr<uint32_t>(id), gaddr<uint32_t>(0u));
	return found == -1 ? -1 : rds(c, id);
}

uint32_t player_of(const rc::Cpu& c, uint32_t table) { return table + rd(c, globals::screen_player) * player_size; }

uint32_t the_player(const rc::Cpu& c) { return player_of(c, globals::players); }

bool may_mobilize(rc::Cpu& c) {
	return static_cast<uint8_t>(call_method(c, civ3_player_knows_tech_with_flags, the_player(c), {0x20}));
}

// The citizen a city's list holds at `index`, or 0.
uint32_t citizen_at(const rc::Cpu& c, uint32_t city, int32_t index) {
	const uint32_t list = rd(c, city + 0xe0);
	if (!list || index > rds(c, city + 0xec)) return 0;
	const uint32_t item = rd(c, list + 8 * u32(index) + 4);
	return item ? item - 0x1c : 0;
}

void sound_if_on(rc::Cpu& c, uint32_t name) {
	if (call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {name});
}

void stop_if_on(rc::Cpu& c) {
	if (call(c, civ3_feedback_on)) call(c, civ3_feedback_stop, {globals::str_mousescroll});
}

// A column's header chosen: it sorts by it, or its order turns over if it already does.
void choose_column(rc::Cpu& c, Form self, int32_t column) {
	if (field(c, self, column_at) == column) {
		const uint32_t at = self.addr + ascending_at + 4 * u32(column);
		rc::wr32(c.mem, at, rd(c, at) == 0);
	} else {
		set_field(c, self, column_at, column);
		call(c, civ3_play_sound_effect, {0x1a});
	}
	refresh(c, self);
}

// A slider's rate at a place on its track, by the pixels a step takes.
int32_t rate_at(int32_t x, int32_t pixels) {
	const int32_t rate = (x - 0x23b) / pixels;
	return rate < 0 ? 0 : rate > 10 ? 10 : rate;
}

// The government's or mobilization's button pressed: its picture, its name and what it does.
void press_button(rc::Cpu& c, Form self, uint32_t box, uint32_t text) {
	const int32_t left = field(c, self, box), top = field(c, self, box + 4);
	call_method(c, civ3_sprite_draw, rd(c, self.addr + pressed_art_at), {surface_of(self), u32(left), u32(top), 0});
	temp_clear(c);
	if (text) temp_append_at(c, text);
	draw_temp_at(c, surface_of(self), font(c, 0xc), left + 7, top + 8);
}

void set_city_cursor(rc::Cpu& c, Form self) {
	if ((rd(c, globals::game + 0x20) & 0x80000) && !rc::rd8(c.mem, self.addr + cursor_set_at)) {
		call_method(c, civ3_window_set_cursor_image, self.addr,
		            {globals::city_cursor, rd(c, globals::city_cursor_x), rd(c, globals::city_cursor_y)});
		rc::wr8(c.mem, self.addr + cursor_set_at, 1);
	}
}

// Over the left of a button's box, where its help is.
bool over_left_of(const rc::Cpu& c, Form self, uint32_t box, int32_t x, int32_t y) {
	const int32_t left = field(c, self, box), top = field(c, self, box + 4);
	return x > left - 0x5a && x < left - 0xa && y > top && y < top + 0x16;
}

// The mouse left the row it was on: its word said anew.
void say_again(rc::Cpu& c, Form self) {
	rc::wr32(c.mem, self.addr + opened_at, call_import(c, imports::timeGetTime));
	rc::wr8(c.mem, self.addr + quiet_at, 0);
	direct<advisor_advice>(c, AdvisorWords(c, globals::advisor_words), 0);
}

void hover_refresh(rc::Cpu& c, Form self) {
	if (field16(c, self, ids_at + 2 * rd(c, self.addr + hover_row_at))) call(c, civ3_play_sound_effect, {0xf});
	refresh(c, self);
	call_method(c, civ3_window_refresh, self.addr);
	rc::wr32(c.mem, self.addr + heard_row_at, rd(c, self.addr + hover_row_at));
}

// The tip's rectangle at a place, its citizen's or a column's.
uint32_t tip_rect(rc::Cpu& c, Form self, int32_t left, int32_t top) {
	const uint32_t rect = self.addr + tip_rect_at;
	rc::wr32(c.mem, rect, u32(left));
	rc::wr32(c.mem, rect + 4, u32(top));
	rc::wr32(c.mem, rect + 8, u32(left + 0x14));
	rc::wr32(c.mem, rect + 12, u32(top + 0xa));
	return rect;
}

} // namespace

void domestic_advisor_init(rc::Cpu& c, Form self) {
	const uint32_t a = self.addr;
	rc::wr8(c.mem, a + 0x3f10, 0);
	rc::wr32(c.mem, a + opened_at, 0);
	rc::wr32(c.mem, a + 0x574, 0);
	rc::wr32(c.mem, a + 0x578, 0);
	rc::wr8(c.mem, a + quiet_at, 0);
	rc::wr8(c.mem, a + keeps_art_at, 0);
	rc::wr8(c.mem, a + cursor_set_at, 0);
	rc::wr32(c.mem, a + hovered_at, 8);
	set_field(c, self, order_hover_at, -1);
	for (uint32_t k = 0; k < 0x37; ++k) rc::wr8(c.mem, a + labels_at + line * k, 0);
	rc::wr16(c.mem, a + top_at, 0);
	rc::wr16(c.mem, a + count_at, 0);
	for (uint32_t k = 0; k < 0x100; ++k) set_field(c, self, ids_at + 4 * k, -1);
	rc::wr32(c.mem, a + 0x3eb4, rd(c, globals::default_tooltip_font));
	for (uint32_t k = 0, y = 0x131; k < rows; ++k, y += 0x2d) {
		const uint32_t row = a + row_boxes_at + 16 * k, order = a + order_boxes_at + 16 * k;
		rc::wr32(c.mem, row, 0x60);
		rc::wr32(c.mem, row + 4, y);
		rc::wr32(c.mem, row + 8, 0xf1);
		rc::wr32(c.mem, row + 12, y + 0x25);
		rc::wr32(c.mem, order, 0x258);
		rc::wr32(c.mem, order + 4, y);
		rc::wr32(c.mem, order + 8, 0x366);
		rc::wr32(c.mem, order + 12, y + 0x25);
		call_method(c, civ3_region_map_add, a + regions_at, {k, 0, 0x60, y, 0x91, 0x25, 0});
	}
	rc::wr32(c.mem, a + tips_at, 0);
	rc::wr32(c.mem, a + tips_rest_at, 0);
	for (uint32_t k = 0; k < 0xf; ++k) {
		rc::wr32(c.mem, a + ascending_at + 4 * k, 1);
		rc::wr32(c.mem, a + sorted_ascending_at + 4 * k, 1);
	}
	rc::wr32(c.mem, a + sorted_ascending_at, 0);
	rc::wr32(c.mem, a + column_at, 9);
	rc::wr32(c.mem, a + sorted_column_at, 9);
	rc::wr32(c.mem, a + ascending_at, 0);
	rc::wr32(c.mem, a + ascending_at + 4 * 9, 0);
	rc::wr32(c.mem, a + sorted_ascending_at + 4 * 9, 0);
	static constexpr std::array<std::array<uint32_t, 4>, 2> buttons = {{{0x28a, 0xb7, 0x31c, 0xd1}, {0x28a, 0xd1, 0x352, 0xe7}}};
	for (uint32_t b = 0; b < 2; ++b)
		for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, a + government_box_at + 16 * b + 4 * k, buttons[b][k]);
	rc::wr8(c.mem, a + panel_shown_at, 0);
	rc::wr8(c.mem, a + panel_shown_at + 1, 0);
	rc::wr32(c.mem, a + panel_at, 0);
	rc::wr32(c.mem, a + plus_art_at, 0);
	rc::wr32(c.mem, a + minus_art_at, 0);
	for (uint32_t k = 0; k < 3; ++k) rc::wr32(c.mem, a + button_art_at + 4 * k, 0);
	set_field(c, self, tip_row_at, -1);
	rc::wr16(c.mem, a + dragging_at, 0);
	set_field(c, self, tip_citizen_at, -1);
	// The sliders' arrows' boxes and their tracks.
	static constexpr std::array<uint32_t, 16> arrows = {0x2df, 0x6f, 0x2eb, 0x7b, 0x233, 0x72, 0x23f, 0x78,
	                                                    0x2df, 0x7e, 0x2eb, 0x8a, 0x233, 0x81, 0x23f, 0x87};
	for (uint32_t k = 0; k < arrows.size(); ++k) rc::wr32(c.mem, a + 0x5968 + 4 * k, arrows[k]);
	static constexpr std::array<uint32_t, 8> tracks = {0x23b, 0x57, 0x2e9, 0x6e, 0x23b, 0x86, 0x2e9, 0x9d};
	for (uint32_t k = 0; k < tracks.size(); ++k) rc::wr32(c.mem, a + science_track_at + 4 * k, tracks[k]);
	call(c, civ3_scroll_bar_defaults_small);
	call_method(c, civ3_scroll_bar_create, a + bar_at, {0x3c0, 0x13c, 0xa, 0x17a, a, 0, 0});
	set_field(c, self, hover_row_at, -1);
	set_field(c, self, heard_row_at, -1);
	call_method(c, civ3_domestic_advisor_arrange, a);
}

int32_t domestic_advisor_key(rc::Cpu& c, Form self, uint32_t, int32_t key) {
	const int32_t top = field16(c, self, top_at);
	if (key == 0x26 || key == 0x68) {
		if (top > 0) {
			rc::wr16(c.mem, self.addr + top_at, static_cast<uint16_t>(top - 1));
			call_method(c, civ3_domestic_advisor_draw_government, self.addr);
			refresh(c, self);
		}
		return 1;
	}
	if (key == 0x28 || key == 0x62) {
		if (top + s32(rows) < field16(c, self, count_at)) {
			rc::wr16(c.mem, self.addr + top_at, static_cast<uint16_t>(top + 1));
			call_method(c, civ3_domestic_advisor_draw_government, self.addr);
			refresh(c, self);
		}
		return 1;
	}
	return 0;
}

void domestic_advisor_paint(rc::Cpu& c, Form self) {
	call_method(c, civ3_domestic_advisor_list_cities, self.addr);
	const uint32_t own = rd(c, surface_of(self) + 4);
	call_method(c, civ3_form_clear, self.addr, {own ? call_virtual(c, own, 0xc0) : 0xff});
	direct<domestic_advisor_draw_title>(c, self);
	direct<domestic_advisor_draw_icons>(c, self);
	if (field16(c, self, count_at) > 0) {
		direct<domestic_advisor_sort>(c, self);
		direct<domestic_advisor_draw_cities>(c, self);
		direct<domestic_advisor_draw_sliders>(c, self);
		direct<domestic_advisor_draw_income>(c, self);
	}
	call_method(c, civ3_advisor_draw, self.addr);
	call_method(c, civ3_domestic_advisor_draw_government, self.addr);
}

void domestic_advisor_left_down(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	call_method(c, civ3_advisor_click, self.addr, {u32(x), u32(y)});
	rc::wr16(c.mem, self.addr + dragging_at, 0);
	if (in_box(c, self, government_box_at, x, y)) {
		const uint32_t government = rd(c, player_of(c, globals::players_government));
		const uint32_t name = rd(c, globals::scenario_governments) + government * 0x1e8 + 0x2c;
		press_button(c, self, government_box_at, name);
		call_method(c, civ3_main_screen_confirm_revolution, globals::main_screen);
	}
	if (in_box(c, self, mobilize_box_at, x, y) && may_mobilize(c)) {
		const uint32_t mobilized = rd(c, player_of(c, globals::players_mobilized));
		press_button(c, self, mobilize_box_at, mobilized == 0 ? self.addr + 0x3984 : mobilized == 1 ? self.addr + 0x3a88 : 0);
		call_method(c, civ3_main_screen_m_key, globals::main_screen);
	}
	const int32_t id = region_id_at(c, self, x, y);
	if (id != -1) {
		const int32_t held = row_id(c, self, id);
		if (held != -1) {
			if (const uint32_t city = city_at(c, held)) {
				call_virtual(c, self.addr, slot_hide);
				call_method(c, civ3_city_zoom_to, city, {0x70});
			}
		}
	} else {
		for (uint32_t row = 0; row < rows; ++row) {
			const uint32_t city = city_at(c, row_id(c, self, s32(row)));
			if (!city) continue;
			const auto index = direct<city_citizen_at>(c, City(c, city), x, y, UiRect(c, self.addr + order_boxes_at + 16 * row));
			if (index == -1) continue;
			const uint32_t citizen = index >= 0 ? citizen_at(c, city, index) : 0;
			call_method(c, civ3_city_cycle_specialist_type, city, {u32(x), u32(y), citizen, self.addr});
		}
	}
	if (in_box(c, self, science_track_at, x, y)) {
		const int32_t now = rds(c, player_of(c, globals::players_science_rate)), rate = rate_at(x, 16);
		if (now != rate) call_method(c, civ3_domestic_advisor_set_science, self.addr, {u32(rate - now)});
		return;
	}
	if (in_box(c, self, luxury_track_at, x, y)) {
		const int32_t now = rds(c, player_of(c, globals::players_luxury_rate)), rate = rate_at(x, 16);
		if (now != rate) call_method(c, civ3_domestic_advisor_set_luxury, self.addr, {u32(rate - now)});
		return;
	}
	const bool shift = (call_import(c, imports::GetAsyncKeyState, {0x10}) >> 8 & 0xff) != 0;
	direct<domestic_advisor_header_click>(c, self, x, y, shift);
}

void domestic_advisor_right_up(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	for (uint32_t row = 0; row < rows; ++row) {
		const uint32_t city = city_at(c, row_id(c, self, s32(row)));
		if (!city) break;
		const uint32_t order = self.addr + order_boxes_at + 16 * row;
		const auto index = direct<city_citizen_at>(c, City(c, city), x, y, UiRect(c, order));
		if (index != -1) {
			const uint32_t citizen = index >= 0 ? citizen_at(c, city, index) : 0;
			call_method(c, civ3_city_citizen_menu, city, {u32(x), u32(y), citizen, 0});
			break;
		}
		if (x > 0x32a && x < 0x39d) {
			const int32_t top = rds(c, order + 4);
			if (top < y && top + 0x23 > y) {
				call_method(c, civ3_main_screen_production_menu, globals::main_screen, {city, u32(x), u32(y)});
				refresh(c, self);
				return;
			}
			continue;
		}
		const int32_t id = region_id_at(c, self, x, y);
		if (id == -1) continue;
		const int32_t held = row_id(c, self, id);
		if (held == -1) continue;
		const uint32_t chosen = city_at(c, held);
		if (!chosen) continue;
		// To the cultural advisor, on that city.
		direct<culture_advisor_select_city>(c, Form(c, globals::culture_advisor), chosen);
		const uint32_t current = globals::advisors + offsetof(AdvisorsFormLayout, current);
		if (rd(c, current) == 4) continue;
		const AdvisorsForm advisors(c, globals::advisors);
		if (!direct<advisors_can_close>(c, advisors)) continue;
		rc::wr32(c.mem, current, 4);
		if (!call_method(c, civ3_window_shown, advisors.addr)) continue;
		call_virtual(c, advisors.addr, slot_refresh);
		direct<advisors_refresh>(c, advisors);
	}
	direct<domestic_advisor_help_at>(c, self, x, y);
}

void domestic_advisor_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	call_method(c, civ3_advisor_mouse_move, self.addr, {u32(x), u32(y)});
	int32_t hovered = direct<domestic_advisor_column_tip>(c, self, x, y);
	if (over_left_of(c, self, government_box_at, x, y)) hovered = 9;
	else if (over_left_of(c, self, mobilize_box_at, x, y) && may_mobilize(c)) hovered = 10;
	bool over = hovered != 8;
	if (over) {
		set_city_cursor(c, self);
		if (field(c, self, hovered_at) != hovered) {
			const uint32_t name = hovered < 8 && field16(c, self, ids_at) != -1 ? globals::str_mouseoverleftright : globals::str_mouseoverright;
			sound_if_on(c, name);
		}
	} else {
		if (rc::rd8(c.mem, self.addr + cursor_set_at)) {
			call_method(c, civ3_window_set_cursor, self.addr, {0x7f00});
			rc::wr8(c.mem, self.addr + cursor_set_at, 0);
		}
		if (call(c, civ3_feedback_on)) {
			if (in_box(c, self, science_track_at, x, y)) hovered = 0xb;
			else if (in_box(c, self, luxury_track_at, x, y)) hovered = 0xc;
			if (hovered != 8 && field(c, self, hovered_at) != hovered) call(c, civ3_feedback_play, {globals::str_mouseoverleft});
		}
	}
	set_field(c, self, hovered_at, hovered);
	// The panel of the button under the mouse.
	const auto panel = [&](int32_t which, bool first, bool second) {
		if (field(c, self, panel_at) == which) return;
		if (which) sound_if_on(c, globals::str_mouseoverleft);
		rc::wr8(c.mem, self.addr + panel_shown_at, first);
		rc::wr8(c.mem, self.addr + panel_shown_at + 1, second);
		refresh(c, self);
	};
	if (in_box(c, self, government_box_at, x, y)) {
		panel(1, true, false);
		set_field(c, self, panel_at, 1);
	} else if (in_box(c, self, mobilize_box_at, x, y) && may_mobilize(c)) {
		panel(2, false, true);
		set_field(c, self, panel_at, 2);
	} else {
		panel(0, false, false);
		set_field(c, self, panel_at, 0);
	}
	// The citizen under the mouse, and its tip.
	for (uint32_t row = 0; !over && row < rows; ++row) {
		const uint32_t order = self.addr + order_boxes_at + 16 * row;
		if (rd(c, self.addr + tip_row_at) != row &&
		    (x < rds(c, order) || x > rds(c, order + 8) || y > rds(c, order + 12) || y < rds(c, order + 4)))
			continue;
		const uint32_t city = city_at(c, row_id(c, self, s32(row)));
		if (!city) continue;
		const auto index = direct<city_citizen_at>(c, City(c, city), x, y, UiRect(c, order));
		if (index < 0) continue;
		const int32_t before = field(c, self, tip_citizen_at);
		over = true;
		rc::wr32(c.mem, self.addr + tip_row_at, row);
		if (index == before) continue;
		const uint32_t rect = tip_rect(c, self, x - 0x23, y);
		call_method(c, civ3_window_invalidate, self.addr, {rect});
		const uint32_t citizen = citizen_at(c, city, index);
		call_method(c, civ3_citizen_set_tip, citizen);
		call_method(c, civ3_window_show_tip, self.addr, {citizen + 0x22, rect});
		set_field(c, self, tip_citizen_at, index);
		if (call(c, civ3_feedback_on) && static_cast<uint8_t>(call_method(c, civ3_city_can_draft, city, {citizen_at(c, city, index)})))
			call(c, civ3_feedback_play, {globals::str_mouseoverright});
	}
	// A slider dragged.
	const auto drag = [&](uint32_t flag, uint32_t track, uint32_t rate_table, rc::HostFn set) {
		if (!rc::rd8(c.mem, self.addr + flag)) return;
		if (in_box(c, self, track, x, y)) {
			const int32_t now = rds(c, player_of(c, rate_table)), rate = rate_at(x, 17);
			if (now != rate) call_method(c, set, self.addr, {u32(rate - now)});
		} else {
			rc::wr8(c.mem, self.addr + flag, 0);
			stop_if_on(c);
		}
	};
	drag(dragging_at, science_track_at, globals::players_science_rate, civ3_domestic_advisor_set_science);
	drag(dragging_at + 1, luxury_track_at, globals::players_luxury_rate, civ3_domestic_advisor_set_luxury);
	if (!over) {
		set_field(c, self, tip_row_at, -1);
		set_field(c, self, tip_citizen_at, -1);
		rc::wr32(c.mem, self.addr + tips_at, 0);
		rc::wr32(c.mem, self.addr + tips_rest_at, 0);
	}
	// The row under the mouse: the advisor speaks again for a new one.
	const int32_t id = region_id_at(c, self, x, y);
	if (id != -1) {
		const int32_t row = field16(c, self, top_at) + id;
		if (row < field16(c, self, count_at)) {
			set_field(c, self, hover_row_at, row);
			if (field(c, self, heard_row_at) != row) {
				say_again(c, self);
				sound_if_on(c, globals::str_mouseoverleftright);
				hover_refresh(c, self);
			}
		} else {
			set_field(c, self, hover_row_at, -1);
			if (field(c, self, heard_row_at) != -1) {
				say_again(c, self);
				hover_refresh(c, self);
			}
		}
	} else {
		set_field(c, self, hover_row_at, -1);
		if (field(c, self, heard_row_at) != -1) {
			set_field(c, self, heard_row_at, -1);
			refresh(c, self);
		}
	}
	// The sound of the production's column.
	if (call(c, civ3_feedback_on)) {
		uint32_t found = rows;
		if (x > 0x32a && x < 0x39d) {
			for (uint32_t row = 0; row < rows; ++row) {
				if (!city_at(c, row_id(c, self, s32(row)))) continue;
				const int32_t top = field(c, self, order_boxes_at + 16 * row + 4);
				if (top < y && top + 0x23 > y) {
					found = row;
					break;
				}
			}
		}
		if (found == rows) {
			set_field(c, self, order_hover_at, -1);
		} else if (rd(c, self.addr + order_hover_at) != found) {
			sound_if_on(c, globals::str_mouseoverright);
			rc::wr32(c.mem, self.addr + order_hover_at, found);
		}
	}
	const bool tab = static_cast<uint8_t>(call_method(c, civ3_advisors_hover_tabs, globals::advisors, {u32(x), u32(y)}));
	if (!tab && !over) call(c, civ3_tooltip_hide);
}

void domestic_advisor_draw_icons(rc::Cpu& c, Form self) {
	struct Icon {
		uint32_t sprite;
		uint32_t x, y;
	};
	const uint32_t i = globals::domestic_icons;
	const std::array<Icon, 11> icons = {{{i + 0x108, 0xea, 0xf5},
	                                     {i + 0xdc, 0xf1, 0xfa},
	                                     {i + 0xb0, 0x114, 0xf5},
	                                     {i + 0x84, 0x11b, 0xfa},
	                                     {i + 0x58, 0x145, 0xf5},
	                                     {i + 0x2c, 0x14c, 0xfa},
	                                     {i + 0x1e4, 0x1b3, 0xf5},
	                                     {globals::happy_icon, 0x1bf, 0xf5},
	                                     {i, 0x1e5, 0xf5},
	                                     {i + 0x3f4, 0x210, 0xf6},
	                                     {globals::domestic_gold_icon, 0x18f, 0xf5}}};
	for (const Icon& icon : icons) call_method(c, civ3_sprite_draw, icon.sprite, {surface_of(self), icon.x, icon.y, 0});
}

int32_t domestic_advisor_column_tip(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	if (y <= 0xfa || y >= 0x122) {
		rc::wr32(c.mem, self.addr + tips_at, 0);
		rc::wr32(c.mem, self.addr + tips_rest_at, 0);
		return 8;
	}
	struct Column {
		int32_t lo, hi;
		int32_t index;
		int32_t back;
		uint32_t text;
	};
	static constexpr std::array<Column, 7> columns = {{{0xf1, 0x117, 0, 0x12, 0x2430},
	                                                   {0x11b, 0x141, 1, 0x14, 0x2534},
	                                                   {0x1b9, 0x1df, 2, 0xa, 0x2638},
	                                                   {0x14c, 0x172, 3, 0xa, 0x273c},
	                                                   {0x18f, 0x1b5, 5, 0xa, 0x2944},
	                                                   {0x1e5, 0x20b, 6, 0xa, 0x2a48},
	                                                   {0x210, 0x236, 7, 0xa, 0x2b4c}}};
	for (const Column& column : columns) {
		if (x <= column.lo || x >= column.hi) continue;
		const uint32_t flag = self.addr + tips_at + u32(column.index);
		if (rc::rd8(c.mem, flag)) return column.index;
		rc::wr32(c.mem, self.addr + tips_at, 0);
		rc::wr32(c.mem, self.addr + tips_rest_at, 0);
		rc::wr8(c.mem, flag, 1);
		const uint32_t rect = tip_rect(c, self, x - column.back, y);
		call_method(c, civ3_window_invalidate, self.addr, {rect});
		call_method(c, civ3_window_show_tip, self.addr, {self.addr + column.text, rect});
		return column.index;
	}
	return 8;
}

void domestic_advisor_press(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	if (in_box(c, self, science_box_at, x, y)) {
		rc::wr8(c.mem, self.addr + dragging_at, 1);
		sound_if_on(c, globals::str_mousescroll);
	}
	if (in_box(c, self, luxury_box_at, x, y)) {
		rc::wr8(c.mem, self.addr + dragging_at + 1, 1);
		sound_if_on(c, globals::str_mousescroll);
	}
}

void domestic_advisor_release_drag(rc::Cpu& c, Form self, int32_t, int32_t) {
	rc::wr16(c.mem, self.addr + dragging_at, 0);
	stop_if_on(c);
}

void domestic_advisor_scrolled(rc::Cpu& c, Form self, int32_t, int32_t position) {
	rc::wr16(c.mem, self.addr + top_at, static_cast<uint16_t>(position));
	refresh(c, self);
}

void domestic_advisor_help_at(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const auto open = [&](uint32_t page) {
		call(c, civ3_tooltip_hide);
		call_method(c, civ3_civilopedia_open, globals::civilopedia, {page, 1});
	};
	if (y > 0xf5 && y < 0x122) {
		if (x > 0xea && x < 0x117) open(globals::str_gcon_food);
		if (x > 0x114 && x < 0x141) open(globals::str_gcon_shields);
		if (x > 0x145 && x < 0x172) open(globals::str_gcon_commerce);
		if (x > 0x18f && x < 0x1b5) open(globals::str_gcon_maintenance);
		if (x > 0x1b9 && x < 0x1df) open(globals::str_gcon_happy_faces);
		if (x > 0x1e5 && x < 0x20b) open(globals::str_gcon_research);
		if (x > 0x210 && x < 0x236) open(globals::str_gcon_treasury);
		return;
	}
	if (over_left_of(c, self, government_box_at, x, y)) return open(globals::str_gcon_governments);
	if (over_left_of(c, self, mobilize_box_at, x, y)) open(globals::str_gcon_mobilization);
}

void domestic_advisor_header_click(rc::Cpu& c, Form self, int32_t x, int32_t y, bool shift) {
	if (y <= 0xf5 || y >= 0x122) return;
	const auto in = [&](int32_t lo, int32_t hi) { return x > lo && x < hi; };
	if (in(0x60, 0xf1)) return choose_column(c, self, shift ? 0 : 9);
	if (in(0xea, 0x117)) return choose_column(c, self, shift ? 0xb : 1);
	if (in(0x114, 0x141)) return choose_column(c, self, shift ? 0xc : 2);
	if (in(0x145, 0x172)) return choose_column(c, self, shift ? 0xd : 3);
	if (in(0x18f, 0x1b5)) return choose_column(c, self, 4);
	if (in(0x1b9, 0x1df)) return choose_column(c, self, shift ? 0xe : 5);
	if (in(0x1e5, 0x20b)) return choose_column(c, self, 6);
	if (in(0x210, 0x236)) return choose_column(c, self, 7);
	if (in(0x290, 0x335)) return choose_column(c, self, 8);
	if (in(0x352, 0x3ca)) return choose_column(c, self, 0xa);
	refresh(c, self);
}

bool domestic_advisor_release(rc::Cpu& c, Form self) {
	if (!rc::rd8(c.mem, self.addr + keeps_art_at)) {
		const auto release = [&](uint32_t at, uint32_t count) {
			const uint32_t art = rd(c, self.addr + at);
			if (!art) return;
			call_virtual(c, art, 0, {count});
			rc::wr32(c.mem, self.addr + at, 0);
		};
		for (uint32_t k = 0; k < 3; ++k) {
			release(plus_art_at, 3);
			release(minus_art_at, 3);
			release(button_art_at + 4 * k, 1);
		}
	}
	return true;
}

void domestic_advisor_wheel(rc::Cpu& c, Form self, int32_t delta, int32_t, int32_t) {
	call(c, civ3_tooltip_hide);
	if (delta > 0) {
		if (field(c, self, bar_position_at) > 0) {
			rc::wr16(c.mem, self.addr + top_at, static_cast<uint16_t>(rc::rd16(c.mem, self.addr + top_at) - 1));
			refresh(c, self);
		}
	} else if (delta < 0 && field(c, self, bar_position_at) < field16(c, self, count_at) - s32(rows)) {
		rc::wr16(c.mem, self.addr + top_at, static_cast<uint16_t>(rc::rd16(c.mem, self.addr + top_at) + 1));
		refresh(c, self);
	}
}

void domestic_advisor_command(rc::Cpu& c, Form self, int32_t id) {
	switch (id) {
	case 0:
	case 1:
		if (field16(c, self, count_at) > 0) call_method(c, civ3_domestic_advisor_set_science, self.addr, {id == 0 ? 1u : ~0u});
		break;
	case 2:
	case 3:
		if (field16(c, self, count_at) > 0) call_method(c, civ3_domestic_advisor_set_luxury, self.addr, {id == 2 ? 1u : ~0u});
		break;
	case 4:
		call_virtual(c, rd(c, self.addr + parent_at), slot_command, {0});
		break;
	default:
		break;
	}
}

// The city a word of the domestic advisor's is on: the row under the
// mouse, else one that rand picks; its city by id, or none.
namespace {
City advice_city(rc::Cpu& c, Form self) {
	const uint16_t count = rc::rd16(c.mem, self.addr + count_at);
	uint32_t row = rc::rd32(c.mem, self.addr + hover_row_at);
	if (row == 0xffffffffu) {
		row = count ? static_cast<uint32_t>(static_cast<int32_t>(call(c, civ3_rand)) % static_cast<int32_t>(count)) : 0;
		row &= 0xffff;
	}
	const int16_t id = static_cast<int16_t>(rc::rd16(c.mem, self.addr + ids_at + 2 * row));
	return find_city(the_city_list(c), id);
}
void param_text(rc::Cpu& c, uint32_t index, uint32_t text) { call(c, civ3_text_param_string, {index, text, ~0u, ~0u}); }
// The screen player's leader's title, as the script's ruler is named.
uint32_t ruler_title(rc::Cpu& c) {
	const Player me = player(c, rc::rd32(c.mem, globals::screen_player));
	const int32_t gov = me.government();
	const int32_t gender = direct<players::leader_gender>(c, me);
	return direct<biq::government::leader_title>(c, globals::leader_titles, gov, gender).addr;
}
} // namespace

// The parameters of DOMESTICADVICECITYSIZE (0x005211f0) on a city of the
// list's: its name, its food (some to spare or too little: the labels' lines
// 0x3164 and 0x3268, with 0x1a08), the ruler's title, and where its store
// would let it grow past its size level, the improvement it needs (0x3b8c an
// aqueduct's kind, 0x3c90 the rest). advice_value 2. A surplus over 1 first
// sets the much-to-spare line 0x3060, with 0x2f5c, and advice_value 0, which
// the original overwrites at once as for any surplus (0x005212c2 to
// 0x005212e6). Whether the list has a city.
bool domestic_advisor_city_advice(rc::Cpu& c, Form self) {
	if (!rc::rd16(c.mem, self.addr + count_at)) return false;
	const City city = advice_city(c, self);
	const uint32_t a = self.addr;
	param_text(c, 0, city.addr + offsetof(CityLayout, name));
	Field<int32_t> value(c.mem, globals::advice_value);
	const int32_t surplus = city.yields()[City::food_surplus];
	if (surplus > 1) {
		param_text(c, 1, a + 0x3060);
		param_text(c, 3, a + 0x2f5c);
		value = 0;
	}
	if (city.yields()[City::food_surplus] > 0) {
		param_text(c, 1, a + 0x3164);
		param_text(c, 3, a + 0x1a08);
	} else {
		param_text(c, 1, a + 0x3268);
		param_text(c, 3, a + 0x1a08);
	}
	value = 2;
	param_text(c, 2, ruler_title(c));
	param_text(c, 4, globals::str_none);
	// The city's size level: 0 or 1 within the second's most, else 2.
	const int32_t size = city.population().size();
	const auto most = Array<Field<int32_t>, 3>(c.mem, globals::scenario_city_level_max_size);
	int32_t level = 2;
	if (size <= most[1]) level = size > most[0] ? 1 : 0;
	const int32_t food = city.food();
	const int32_t factor = direct<players::food_cost_factor>(c, player(c, city.owner()), false);
	if (food >= factor * (level + 1) * 2) {
		const int32_t needed = direct<cities::requires_improvement_to_grow>(c, city);
		if (needed != -1) {
			const auto buildings = Ptr<biq::Building>(c.mem, globals::scenario_buildings);
			param_text(c, 4, a + (buildings[static_cast<uint32_t>(needed)].flags() & biq::Building::allows_city_level_2 ? 0x3b8c : 0x3c90));
		}
	}
	return true;
}

// The parameters of DOMESTICADVICEHAPPINESS (0x00521440): the ruler's
// title, and of a city of the list's (made again where the player's
// cities are other than its rows), its name and its citizens' moods:
// more of mood 0 than of mood 2 (0x3470), fewer (0x3574, advice_value 2),
// as many (0x3678, and advice_value 0 for these and the first). Whether
// the list had a city.
bool domestic_advisor_happiness_advice(rc::Cpu& c, Form self) {
	const uint32_t a = self.addr;
	const int16_t count = static_cast<int16_t>(rc::rd16(c.mem, a + count_at));
	if (!count) return false;
	if (count != player(c, rc::rd32(c.mem, globals::screen_player)).city_count()) {
		call_method(c, civ3_domestic_advisor_list_cities, a);
		direct<domestic_advisor_sort>(c, self);
	}
	param_text(c, 0, ruler_title(c));
	const City city = advice_city(c, self);
	if (!city) return true;
	param_text(c, 1, city.addr + offsetof(CityLayout, name));
	const auto mood = [&](int32_t m) { return direct<cities::citizens_in_mood>(c, city, m); };
	Field<int32_t> value(c.mem, globals::advice_value);
	uint32_t line;
	const int32_t unhappy = mood(2);
	if (mood(0) > unhappy) {
		line = 0x3470;
	} else {
		const int32_t unhappy_again = mood(2);
		if (mood(0) < unhappy_again) {
			param_text(c, 2, a + 0x3574);
			value = 2;
			return true;
		}
		line = 0x3678;
	}
	param_text(c, 2, a + line);
	value = 0;
	return true;
}

uint8_t domestic_advisor_keeps_art(rc::Cpu& c, Form self) { return rc::rd8(c.mem, self.addr + keeps_art_at); }

// The advisors' base, two fonts (0x3eb8 and 0x3ed8), its regions' table
// (0x4020), a sprite (0x4570), its scroll bar (0x45a8) and five buttons,
// and its vtables.
namespace {
constexpr uint32_t domestic_fonts[2] = {0x3eb8, 0x3ed8};
constexpr uint32_t domestic_table_at = 0x4020, domestic_sprite_at = 0x4570, domestic_bar_at = 0x45a8;
constexpr uint32_t domestic_buttons[5] = {0x59d0, 0x60a4, 0x6778, 0x6e4c, 0x7520};
} // namespace
Form domestic_advisor_construct(rc::Cpu& c, Form self) {
	const uint32_t a = self.addr;
	construct_advisor_base(c, a);
	for (const uint32_t at : domestic_fonts) call_method(c, civ3_font_construct, a + at);
	construct_table(c, a + domestic_table_at);
	construct_sprite(c, a + domestic_sprite_at);
	construct_scroll_bar(c, a + domestic_bar_at);
	for (const uint32_t at : domestic_buttons) construct_button(c, a + at);
	set_form_vtables(c, a, globals::domestic_advisor_vtable, globals::domestic_advisor_part_vtable);
	return self;
}
void domestic_advisor_destruct(rc::Cpu& c, Form self) {
	const uint32_t a = self.addr;
	set_form_vtables(c, a, globals::domestic_advisor_vtable, globals::domestic_advisor_part_vtable);
	for (int k = 4; k >= 0; --k) destruct_button_inline(c, a + domestic_buttons[k]);
	destruct_scroll_bar(c, a + domestic_bar_at);
	destruct_sprite(c, a + domestic_sprite_at);
	destruct_table(c, a + domestic_table_at);
	destruct_font(c, a + domestic_fonts[1]);
	destruct_font(c, a + domestic_fonts[0]);
	destruct_advisor_base(c, a);
}

uint32_t domestic_advisor_delete(rc::Cpu& c, Form self, int32_t flags) {
	direct<domestic_advisor_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t domestic_advisor_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<domestic_advisor_delete>(c, Form(c, surface - surface_at), flags);
}

void domestic_advisor_draw_title(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	set_font(c, surface, font(c, 0x18));
	style_black(c, surface);
	temp_clear(c);
	temp_append_at(c, self.addr + 0x1d14);
	call(c, civ3_text_spread, {temp, 0x104, 0x20, 2});
	const uint32_t back = globals::advisor_background;
	const uint32_t width = rd(c, back + 4) ? call_virtual(c, rd(c, back + 4), 0xd8) : 0;
	call_method(c, civ3_surface_copy_same_area, back, {surface, 0, 0x15, width, 0x1a});
	// Its rectangle, which the text's drawing gets a pointer to; the call goes below it.
	constexpr uint32_t depth = 0x10;
	const uint32_t rect = c.esp - depth;
	rc::wr32(c.mem, rect, 0xf7);
	rc::wr32(c.mem, rect + 4, 0x15);
	rc::wr32(c.mem, rect + 8, 0x309);
	rc::wr32(c.mem, rect + 12, 0x2f);
	method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {temp, rect, temp_length(c)});
}

void domestic_advisor_draw_sliders(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	const uint32_t science_icon = globals::domestic_icons, luxury_icon = globals::domestic_icons + 0x1e4;
	const auto box = [&](uint32_t at, uint32_t rate_table, uint32_t icon, int32_t top, int32_t bottom) {
		const int32_t x = rds(c, player_of(c, rate_table)) * 16 + 0x23b;
		set_field(c, self, at, x);
		set_field(c, self, at + 4, top);
		set_field(c, self, at + 8, x + rds(c, icon + 0x18));
		set_field(c, self, at + 12, rds(c, icon + 0x1c) + bottom);
	};
	box(science_box_at, globals::players_science_rate, science_icon, 0x57, 0x57);
	box(luxury_box_at, globals::players_luxury_rate, luxury_icon, 0x83, 0x86);
	temp_clear(c);
	const uint32_t f = font(c, 0xa);
	const auto percent = [&](uint32_t rate_table, uint32_t y) {
		temp_append_int(c, rds(c, player_of(c, rate_table)) * 10);
		temp_append(c, "%");
		call_method(c, civ3_surface_draw_text_area_with_font, surface, {f, temp, 0x2fa, y, 0x19, 0xa, temp_length(c)});
	};
	percent(globals::players_science_rate, 0x5f);
	temp_clear(c);
	percent(globals::players_luxury_rate, 0x8c);
	temp_clear(c);
	call_method(c, civ3_sprite_draw, science_icon, {surface, rd(c, self.addr + science_box_at), rd(c, self.addr + science_box_at + 4) - 6, 0});
	call_method(c, civ3_sprite_draw, luxury_icon, {surface, rd(c, self.addr + luxury_box_at), rd(c, self.addr + luxury_box_at + 4), 0});
}

void domestic_advisor_draw_cities(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	// The line's text (a local of the original's that draws get pointers to) and what the city builds, which
	// the turns' function gets a pointer to, where the original's frame has them; those calls go below them.
	constexpr uint32_t depth = 0x110;
	const uint32_t line = c.esp - 0x108, order = c.esp - 0x110;
	const auto put_line = [&](const std::string& s) { std::memcpy(ptr(c, line), s.c_str(), s.size() + 1); };
	const auto line_at = [&](const std::string& s, uint32_t f, int32_t x, int32_t y) {
		put_line(s);
		method_at(c, depth, civ3_surface_draw_text_at, surface, {f, line, u32(x), u32(y), u32(static_cast<int32_t>(s.size()))});
	};
	const auto line_right = [&](const std::string& s, int32_t x, int32_t y) {
		put_line(s);
		method_at(c, depth, civ3_surface_draw_text_right_width_with_font, surface,
		          {rd(c, self.addr + 0x3eb4), line, u32(x - 0x14), u32(y), 0x14, u32(static_cast<int32_t>(s.size()))});
	};
	const auto line_centered = [&](const std::string& s, int32_t x, int32_t y) {
		put_line(s);
		method_at(c, depth, civ3_surface_draw_text_centered_at_with_font, surface,
		          {rd(c, self.addr + 0x3eb4), line, u32(x), u32(y), u32(static_cast<int32_t>(s.size()))});
	};
	const auto label = [&](uint32_t at) { return std::string(ptr(c, self.addr + at)); };
	const auto number = [](int32_t v) { return std::to_string(v); };
	uint32_t f = font(c, 0xc);
	int32_t k = field16(c, self, top_at);
	temp_clear(c);
	temp_append_at(c, self.addr + 0x1904);
	draw_temp_at(c, surface, f, 0x74, 0x102);
	temp_clear(c);
	temp_append_at(c, self.addr + 0x1800);
	draw_temp_at(c, surface, f, 0x2b8, 0x102);
	temp_clear(c);
	temp_append_at(c, self.addr + 0x14f4);
	draw_temp_at(c, surface, f, 0x37a, 0x102);
	uint32_t row = 0;
	for (;;) {
		const int32_t id = field16(c, self, ids_at + 2 * u32(k));
		if (id == -1 || row >= rows) break;
		// A row of a city that isn't the player's holds the loop here, as the original's: the list's function makes none.
		const uint32_t city = city_at(c, id);
		if (!city || rc::rd8(c.mem, city + 0x28) != rd(c, globals::screen_player)) continue;
		const uint32_t row_box = self.addr + row_boxes_at + 16 * row;
		const int32_t left = rds(c, row_box), y = rds(c, row_box + 4) + 0xf;
		temp_clear(c);
		temp_append_at(c, city + 0x1e0);
		if (temp_length(c) > 0xa) {
			rc::wr8(c.mem, temp + 0xa, 0);
			temp_append(c, "...");
		}
		// The city's name: the row under the mouse's colour, else in disorder's, and bold by its flag.
		if (field(c, self, hover_row_at) == k) {
			style(c, surface, colour(c, 0x8000b2e0, 0x80005960));
		} else {
			f = call(c, civ3_font_get, {0xc, rd(c, city + 0x34) & 1 ? 2u : 0u, 0});
			if (rd(c, city + 0x30) & 1) style(c, surface, colour(c, 0x8000e8e4, 0x80007464));
			else style_black(c, surface);
		}
		draw_temp_at(c, surface, f, left + 0xf, y);
		temp_clear(c);
		f = font(c, 0xc);
		style_black(c, surface);
		int32_t x = left + 0x9f;
		const std::string divider = label(0x1a08);
		line_at(divider, f, x, y);
		style(c, surface, colour(c, 0x8000e8e4, 0x80007464));
		line_right(number(rds(c, city + 0x244)), x, y);
		style(c, surface, colour(c, 0x80007264, 0x80003924));
		line_at(number(rds(c, city + 0x250)), rd(c, self.addr + 0x3eb4), x + 4, y);
		x += 0x2a;
		style_black(c, surface);
		line_at(divider, f, x, y);
		style(c, surface, colour(c, 0x8000e8e4, 0x80007464));
		line_right(number(rds(c, city + 0x248)), x, y);
		style(c, surface, colour(c, 0x80002992, 0x800014d2));
		line_at(number(rds(c, city + 0x254)), rd(c, self.addr + 0x3eb4), x + 4, y);
		x += 0x2a;
		style_black(c, surface);
		line_at(divider, f, x, y);
		style(c, surface, colour(c, 0x8000e8e4, 0x80007464));
		line_right(number(rds(c, city + 0x24c)), x, y);
		style_black(c, surface);
		line_at(number(rds(c, city + 0x258)), rd(c, self.addr + 0x3eb4), x + 4, y);
		x += 0x42;
		// Its upkeep, under a government that charges one.
		style(c, surface, colour(c, 0x8000e8e4, 0x80007464));
		const uint32_t owner = rc::rd8(c.mem, city + 0x28);
		const uint32_t government = rd(c, globals::players_government + owner * player_size);
		const bool charged = rd(c, rd(c, globals::scenario_governments) + government * 0x1e8 + 0x14) != 0;
		line_centered(number(charged ? rds(c, city + 0x2c) : 0), x, y);
		x += 0x32;
		style_black(c, surface);
		line_at(divider, f, x, y);
		const int32_t content = s32(call_method(c, civ3_city_citizens_in_mood, city, {0}));
		style(c, surface, colour(c, 0x80004479, 0x80002239));
		line_right(number(content), x, y);
		line_at(number(s32(call_method(c, civ3_city_citizens_in_mood, city, {1}))), rd(c, self.addr + 0x3eb4), x + 4, y);
		x += 0x2a;
		style(c, surface, colour(c, 0x80009131, 0x80004891));
		line_centered(number(s32(call_method(c, civ3_city_net_commerce, city, {1, 1}))), x, y);
		x += 0x2c;
		style(c, surface, colour(c, 0x800083c0, 0x800041e0));
		line_centered(number(s32(call_method(c, civ3_city_net_commerce, city, {2, 0}))), x, y);
		direct<city_draw_citizens>(c, City(c, city), surface, UiRect(c, self.addr + order_boxes_at + 16 * row), uint8_t{1});
		x += 5 + 0x13b;
		direct<city_draw_order_icon>(c, city, surface, x, rds(c, row_box + 4));
		// What it builds, and in how many turns.
		const uint32_t which = rd(c, city + 0x4c), kind = rd(c, city + 0x50);
		x += 0x22;
		temp_clear(c);
		if (kind == 1) temp_append_at(c, rd(c, globals::scenario_buildings) + which * 0x110 + 0x44);
		else if (kind == 2) temp_append_at(c, rd(c, globals::scenario_unit_types) + which * 0x138 + 8);
		const uint32_t build_font = call(c, civ3_font_get, {0xa, rd(c, city + 0x34) & 0x10 ? 2u : 0u, 0});
		style(c, surface, colour(c, 0x80002992, 0x800014d2));
		set_font(c, surface, font(c, 0xa));
		const int32_t room = 0x3b6 - x;
		fit_cutting(c, 0, temp, surface, room);
		const int32_t top = y - 4;
		draw_temp_at(c, surface, build_font, x, top);
		rc::wr32(c.mem, order, which);
		rc::wr32(c.mem, order + 4, kind);
		const auto turns = [&] { return s32(method_at(c, depth, civ3_city_order_turns, city, {order, 1})); };
		temp_clear(c);
		std::string text = label(0x1b0c) + number(turns());
		temp_append(c, " ");
		text += label(turns() > 1 ? 0x15f8 : 0x16fc);
		text += label(0x1c10);
		put_line(text);
		fit_cutting(c, depth, line, surface, room);
		method_at(c, depth, civ3_surface_draw_text_at, surface,
		          {build_font, line, u32(x), u32(top + 0xa), static_cast<uint32_t>(std::strlen(ptr(c, line)))});
		f = rd(c, self.addr + 0x3eb4);
		++row;
		++k;
	}
}

void domestic_advisor_draw_income(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	const uint32_t player = the_player(c);
	const auto gold_line = [&](uint32_t label, uint32_t f, int32_t y, int32_t value) {
		temp_append_at(c, self.addr + label);
		temp_append(c, " ");
		temp_append_at(c, self.addr + 0x1f1c);
		temp_append_int(c, value);
		call_method(c, civ3_surface_draw_text_right_with_font, surface, {f, temp, 0xce, u32(y), temp_length(c)});
		temp_clear(c);
	};
	const auto height = [&](uint32_t f) { return rds(c, f + 0x10); };
	// What comes in: from cities, taxmen, other civilizations and interest.
	uint32_t f = font(c, 0xc);
	style_black(c, surface);
	temp_clear(c);
	gold_line(0x6bc, f, 0x64, s32(call_method(c, civ3_player_gnp, player)));
	int32_t y = height(f) * 2 + 0x62;
	gold_line(0x8c4, f, y, s32(call_method(c, civ3_player_cities_gold, player)));
	y += height(f) * 2 - 2;
	gold_line(0x7c0, f, y, direct<game::player_tribute_income>(c, player));
	const int32_t line_step = height(f) * 2 - 2;
	gold_line(0x9c8, f, y + line_step, direct<game::player_small_wonder_income>(c, player));
	const uint32_t title = font(c, 0xe);
	style(c, surface, colour(c, 0x80001bc5, 0x80000de5));
	temp_clear(c);
	temp_append_at(c, self.addr + labels_at);
	temp_append(c, " ");
	temp_append_int(c, s32(call_method(c, civ3_player_total_income, player)));
	draw_temp_at(c, surface, title, 0xfa, 0x6a);
	// What goes out.
	f = font(c, 0xc);
	style_black(c, surface);
	const auto cost_line = [&](int32_t at_y, int32_t value, uint32_t label) {
		temp_clear(c);
		temp_append_at(c, self.addr + 0x2020);
		temp_append_int(c, value);
		temp_append_at(c, self.addr + label);
		draw_temp_at(c, surface, f, 0x181, at_y);
	};
	cost_line(0x5b, s32(call_method(c, civ3_player_cities_science, player)), 0x1e18);
	y = height(f) * 2 + 0x59;
	f = font(c, 0xc);
	style_black(c, surface);
	cost_line(y, direct<game::player_cities_luxury_upkeep>(c, player), 0x232c);
	y += height(f) * 2 - 2;
	cost_line(y, s32(call_method(c, civ3_player_cities_corruption, player)), 0xbd0);
	y += height(f) * 2 - 2;
	const uint32_t government = rd(c, player_of(c, globals::players_government));
	cost_line(y, s32(call_method(c, civ3_player_improvements_maintenance, player, {government})), 0xcd4);
	y += height(f) * 2 - 2;
	cost_line(y, s32(call_method(c, civ3_player_units_maintenance, player, {rd(c, player_of(c, globals::players_government))})), 0xdd8);
	const int32_t last_step = height(f) * 2 - 2;
	temp_clear(c);
	cost_line(y + last_step, s32(call_method(c, civ3_player_gold_paid, player)), 0xedc);
	style(c, surface, colour(c, 0x8000e8e4, 0x80007464));
	const uint32_t expenses = font(c, 0xe);
	temp_clear(c);
	temp_append_at(c, self.addr + 0xacc);
	temp_append(c, " ");
	temp_append_int(c, direct<game::player_total_costs>(c, player));
	draw_temp_at(c, surface, expenses, 0xfa, 0x9b);
	// The balance: its word by its sign, its gain or loss, the treasury.
	font(c, 0xc);
	const uint32_t big = font(c, 0xe);
	temp_clear(c);
	const auto income = s32(call_method(c, civ3_player_compute_income, player));
	uint32_t word;
	if (income < 0) {
		style(c, surface, colour(c, 0x8000e8e4, 0x80007464));
		word = 0x12ec;
	} else if (income == 0) {
		style_black(c, surface);
		word = 0x11e8;
	} else {
		style(c, surface, colour(c, 0x80001bc5, 0x80000de5));
		word = 0x10e4;
	}
	temp_append_at(c, self.addr + word);
	draw_temp_at(c, surface, big, 0x187, 0xc6);
	style(c, surface, colour(c, 0x80006b54, 0x800035b4));
	temp_clear(c);
	const uint32_t net = font(c, 0xe);
	temp_append_at(c, self.addr + 0x2c50);
	temp_append(c, " ");
	if (income >= 0) {
		temp_append_at(c, self.addr + 0x2d54);
		temp_append_at(c, self.addr + 0x1f1c);
	} else {
		temp_append_at(c, self.addr + 0x2e58);
	}
	temp_append_int(c, income);
	draw_temp_at(c, surface, net, 0xfa, 0xc6);
	temp_clear(c);
	temp_append_at(c, self.addr + 0x2124);
	temp_append(c, " ");
	temp_append_int(c, s32(rd(c, player_of(c, globals::players_gold_rest)) + rd(c, player_of(c, globals::players_gold_key))));
	temp_append(c, " ");
	temp_append_at(c, self.addr + 0x2228);
	draw_temp_centered(c, surface, net, 0x4b, 0xc6, 0xa3);
	// What the player researches, and in how many turns.
	style(c, surface, colour(c, 0x80009131, 0x80004891));
	temp_clear(c);
	const uint32_t science = font(c, 0xc);
	const int32_t research = rds(c, player_of(c, globals::players_research));
	if (research == -1) return;
	call_method(c, civ3_player_research_name, player, {temp});
	temp_append(c, " ");
	temp_append_at(c, self.addr + 0x1b0c);
	call_method(c, civ3_player_research_turns_text, player, {temp, u32(research), 1});
	temp_append_at(c, self.addr + 0x1c10);
	set_font(c, surface, science);
	fit_by_surface(c, surface, 0xda);
	draw_temp_at(c, surface, science, 0x236, 0xa9);
}

void domestic_advisor_sort(rc::Cpu& c, Form self) {
	if (field16(c, self, count_at) < 2) return;
	const int32_t sorted = field(c, self, column_at);
	set_field(c, self, sorted_column_at, sorted);
	rc::wr32(c.mem, self.addr + sorted_ascending_at + 4 * u32(sorted), rd(c, self.addr + ascending_at + 4 * u32(sorted)));
	std::array<int16_t, 0x200> order{};
	// Selection by the column; `chosen` stays the last where no city's value reaches the bound, and starts at the
	// first row where none does at all (docs/re/departures.md, "The advisors' sorts past their bounds").
	int32_t chosen = 0;
	for (int32_t out = 0; out < field16(c, self, count_at); ++out) {
		const auto ascending = [&] { return rd(c, self.addr + ascending_at + 4 * rd(c, self.addr + column_at)) == 1; };
		int32_t bound = ascending() ? -9999 : 9999;
		int32_t best = -1, order_kind = 0, order_id = 0;
		for (int32_t k = 0; k < field16(c, self, count_at); ++k) {
			const int32_t id = field16(c, self, ids_at + 2 * u32(k));
			if (id == -1) continue;
			const uint32_t city = city_at(c, id);
			if (!city) continue;
			const int32_t column = field(c, self, column_at);
			const bool up = ascending();
			const auto take = [&] {
				best = rds(c, city + 0x20);
				chosen = k;
			};
			const auto passes = [&](int32_t v) { return up ? v >= bound : v <= bound; };
			const auto by_field = [&](uint32_t at) {
				const int32_t v = rds(c, city + at);
				if (passes(v)) {
					take();
					bound = v;
				}
			};
			// A call's value that passes is asked for again, and that one kept.
			const auto by_call = [&](rc::HostFn fn, std::initializer_list<uint32_t> args) {
				if (!passes(s32(call_method(c, fn, city, args)))) return;
				take();
				bound = s32(call_method(c, fn, city, args));
			};
			switch (column) {
			case 0:
				if (best == -1) {
					take();
				} else {
					const uint32_t a = city + 0x2fc, b = city_at(c, best) + 0x2fc;
					const bool later = up ? static_cast<uint8_t>(call_method(c, civ3_date_before, a, {b})) != 0 : culture_date_after(c, a, b);
					if (!later) take();
				}
				break;
			case 1: by_field(0x250); break;
			case 2: by_field(0x254); break;
			case 3: by_field(0x258); break;
			case 4: by_field(0x2c); break;
			case 5: by_call(civ3_city_citizens_in_mood, {0}); break;
			case 6: by_call(civ3_city_net_commerce, {1, 1}); break;
			case 7: by_call(civ3_city_net_commerce, {2, 0}); break;
			case 8: by_field(0x138); break;
			case 9:
				if (best == -1) {
					take();
				} else {
					const auto compared = s32(call(c, civ3__stricmp, {city + 0x1e0, city_at(c, best) + 0x1e0}));
					if (up ? compared >= 0 : compared <= 0) take();
				}
				break;
			case 0xa: {
				// By what it builds: kind, then which of it.
				const int32_t kind = rds(c, city + 0x50), which = rds(c, city + 0x4c);
				const bool better = up ? kind > order_kind || (kind == order_kind && which >= order_id)
				                       : kind < order_kind || (kind == order_kind && which <= order_id);
				if (order_kind == 0 || better) {
					take();
					order_id = which;
					order_kind = kind;
				}
				break;
			}
			case 0xb: by_field(0x244); break;
			case 0xc: by_field(0x248); break;
			case 0xd: by_field(0x24c); break;
			case 0xe: by_call(civ3_city_citizens_in_mood, {1}); break;
			default: break;
			}
		}
		rc::wr16(c.mem, self.addr + ids_at + 2 * u32(chosen), 0xffff);
		order[static_cast<size_t>(out)] = static_cast<int16_t>(best);
	}
	for (int32_t k = 0; k < field16(c, self, count_at); ++k)
		rc::wr16(c.mem, self.addr + ids_at + 2 * u32(k), static_cast<uint16_t>(order[static_cast<size_t>(k)]));
}

void city_draw_order_icon(rc::Cpu& c, uint32_t city, uint32_t surface, int32_t x, int32_t y) {
	const uint32_t kind = rd(c, city + 0x50), which = rd(c, city + 0x4c);
	uint32_t sprite;
	if (kind == 2) sprite = rd(c, globals::unit_icons) + rd(c, rd(c, globals::scenario_unit_types) + which * 0x138 + 0x5c) * 0x2c;
	else if (kind == 1) sprite = direct<city_form_building_icon>(c, CityForm(c, globals::city_form), static_cast<int32_t>(which), false).addr;
	else return;
	call_method(c, civ3_sprite_draw, sprite, {surface, u32(x), u32(y), 0});
}

void domestic_advisor_list_cities(rc::Cpu& c, Form self) {
	rc::wr16(c.mem, self.addr + count_at, 0);
	for (uint32_t k = 0; k < 0x100; ++k) rc::wr32(c.mem, self.addr + ids_at + 4 * k, ~0u);
	for (int32_t k = 0; k <= the_city_list(c).last(); ++k) {
		const uint32_t city = the_city_list(c).object(k);
		if (!city || City(c, city).owner() != rd(c, globals::screen_player)) continue;
		const int32_t n = field16(c, self, count_at);
		rc::wr16(c.mem, self.addr + ids_at + 2 * u32(n), static_cast<uint16_t>(k));
		rc::wr16(c.mem, self.addr + count_at, static_cast<uint16_t>(n + 1));
	}
	// The list's top kept within it; with fewer than its rows' cities the
	// top goes below 0, as the original has it.
	if (!field16(c, self, top_at)) return;
	const int32_t n = field16(c, self, count_at);
	if (n < s32(rows)) rc::wr16(c.mem, self.addr + top_at, 0);
	if (n < field16(c, self, top_at) + s32(rows)) rc::wr16(c.mem, self.addr + top_at, static_cast<uint16_t>(n - s32(rows)));
}

namespace {

// The player's science or luxury rate moved by `delta` tenths, within its
// government's cap and the ten: down, into the taxes; up, the other two
// lowered to fit. In a network game the change is sent instead. The
// sound of the change, and the screen refreshed outside a network game.
void set_rate(rc::Cpu& c, Form self, int32_t delta, bool science) {
	// Its two registers saved; the calls go below them.
	constexpr uint32_t depth = 8;
	const auto me = [&] { return player(c, rd(c, globals::screen_player)); };
	const auto rate = [&] { return science ? me().science_rate() : me().luxury_rate(); };
	const auto other = [&] { return science ? me().luxury_rate() : me().science_rate(); };
	const auto economy = [&] { direct<players::recompute_economy>(c, me()); };
	const int32_t now = rate();
	const int32_t cap = Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(me().government())].rate_cap();
	const bool network = static_cast<uint8_t>(call(c, civ3_is_multiplayer)) != 0;
	uint32_t sound;
	if (delta < 1) {
		const int32_t down = -delta != now && now <= -delta ? now : -delta;
		if (network) {
			method_at(c, depth, civ3_mp_send_rate_change, globals::mp_object, {u32(-down), science});
		} else {
			rate() = rate() - down;
			economy();
			me().tax_rate() = me().tax_rate() + down;
			economy();
		}
		sound = 0x1f;
	} else {
		if (cap < now + delta) delta = cap - now;
		if (network) {
			method_at(c, depth, civ3_mp_send_rate_change, globals::mp_object, {u32(delta), science});
		} else {
			rate() = rate() + delta;
			economy();
			if (other() + rate() > 10) {
				other() = 10 - rate();
				economy();
			}
			if (me().tax_rate() + other() + rate() > 10) {
				me().tax_rate() = 10 - other() - rate();
				economy();
			}
		}
		sound = 0x20;
	}
	call_at(c, depth, civ3_play_sound_effect, {sound});
	if (!static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) virtual_at(c, depth, self.addr, slot_refresh);
}

} // namespace

void domestic_advisor_set_science(rc::Cpu& c, Form self, int32_t delta) { set_rate(c, self, delta, true); }
void domestic_advisor_set_luxury(rc::Cpu& c, Form self, int32_t delta) { set_rate(c, self, delta, false); }

void domestic_advisor_arrange(rc::Cpu& c, Form self) {
	// The sliders' four arrows (minus and plus of each), at their boxes.
	static constexpr struct { uint32_t button, box, art; } arrows[4] = {
	    {0x59d0, 0x5968, minus_art_at}, {0x6778, 0x5978, plus_art_at}, {0x60a4, 0x5988, minus_art_at}, {0x6e4c, 0x5998, plus_art_at}};
	const auto art = [&](uint32_t button, uint32_t sprites) {
		rc::wr32(c.mem, button + 0x654, sprites);
		rc::wr32(c.mem, button + 0x658, sprites + 0x2c);
		rc::wr32(c.mem, button + 0x65c, sprites + 0x58);
	};
	for (uint32_t k = 0; k < 4; ++k) {
		const uint32_t box = self.addr + arrows[k].box, button = self.addr + arrows[k].button;
		const int32_t left = rds(c, box), top = rds(c, box + 4);
		call_method(c, civ3_button_create, button,
		            {0, k, u32(left), u32(top), u32(rds(c, box + 8) - left), u32(rds(c, box + 12) - top), self.addr, 0});
		art(button, rd(c, self.addr + arrows[k].art));
		call_virtual(c, button, slot_hide);
	}
	const uint32_t close = self.addr + 0x7520;
	call_method(c, civ3_button_create, close, {0, 4, 0x3b8, 0x2ce, 0x48, 0x30, self.addr, 0});
	art(close, globals::advisor_close_sprites);
	temp_clear(c);
	const uint32_t labels = rd(c, globals::text_labels);
	temp_append_at(c, call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {rd(c, labels + 0x6f0)}));
	call_method(c, civ3_button_set_tooltip, close, {temp});
	call_virtual(c, close, slot_hide);
}

void domestic_advisor_draw_government(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	call_virtual(c, rd(c, globals::jgl), 0xb4);
	call_method(c, civ3_surface_set_style0, surface, {0x80000000u, ~0u, 2, 2});
	const auto label = [&](uint32_t text, uint32_t box) {
		temp_clear(c);
		temp_append_at(c, text);
		draw_temp_at(c, surface, font(c, 0xc), field(c, self, box) - 0x5a, field(c, self, box + 4) + 0xb);
		temp_clear(c);
	};
	const auto button = [&](uint32_t box, uint32_t pressed_at) {
		const uint32_t art = rc::rd8(c.mem, self.addr + pressed_at) ? self.addr + 0x45a0 : self.addr + button_art_at;
		call_method(c, civ3_sprite_draw, rd(c, art), {surface, u32(field(c, self, box)), u32(field(c, self, box + 4)), 0});
	};
	const auto text = [&](uint32_t box) { draw_temp_at(c, surface, font(c, 0xc), field(c, self, box) + 7, field(c, self, box + 4) + 8); };
	// The government: its label, its button and its name.
	label(self.addr + 0x377c, government_box_at);
	button(government_box_at, panel_shown_at);
	const Player me = player(c, rd(c, globals::screen_player));
	temp_append_at(c, rd(c, globals::scenario_governments) + u32(me.government()) * 0x1e8 + 0x2c);
	text(government_box_at);
	temp_clear(c);
	// The mobilization, with a tech of its flag 0x20: its label, its button
	// and its state, of the two.
	if (direct<players::knows_tech_with_flags>(c, me, 0x20)) {
		label(self.addr + 0x3880, mobilize_box_at);
		button(mobilize_box_at, panel_shown_at + 1);
		const int32_t mobilized = player(c, rd(c, globals::screen_player)).mobilized();
		if (mobilized == 0) temp_append_at(c, self.addr + 0x3984);
		else if (mobilized == 1) temp_append_at(c, self.addr + 0x3a88);
		text(mobilize_box_at);
	}
	// The cities' scroll bar, shown where they do not fit.
	const uint32_t bar = self.addr + bar_at;
	if (field16(c, self, top_at) < 1 && field16(c, self, count_at) <= field16(c, self, top_at) + s32(rows)) {
		call_virtual(c, bar, slot_hide);
		return;
	}
	call_method(c, civ3_scroll_bar_set_range, bar, {0, u32(field16(c, self, count_at) - s32(rows))});
	call_method(c, civ3_scroll_bar_set_position, bar, {u32(field16(c, self, top_at))});
	call_virtual(c, bar, 4, {0});
}

} // namespace civ3::ui

namespace civ3::game {

namespace {

constexpr uint32_t player_size = 0x20e4;
constexpr uint32_t id_at = 0x1c;
constexpr uint32_t player_slots = 32;

uint32_t rd(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }
int32_t rds(const rc::Cpu& c, uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); }

// A field summed over the player's cities.
uint32_t cities_sum(const rc::Cpu& c, uint32_t player, uint32_t at) {
	uint32_t sum = 0;
	const int32_t last = rds(c, globals::city_list + 0x10);
	for (int32_t id = 0; id <= last; ++id) {
		const uint32_t city = ui::advisor_text::city_at(c, id);
		if (city && rc::rd8(c.mem, city + 0x28) == rd(c, player + id_at)) sum += rd(c, city + at);
	}
	return sum;
}

} // namespace

int32_t player_small_wonder_income(rc::Cpu& c, uint32_t player) {
	const uint32_t count = call_method(c, civ3_player_count_wonders_with_small_flag, player, {8, 0});
	const int32_t income = static_cast<int32_t>(count * (rd(c, player + 0x48) + rd(c, player + 0x44))) / 20;
	return income > 0x32 ? 0x32 : income;
}

int32_t player_tribute_income(rc::Cpu& c, uint32_t player) {
	const uint32_t mask = rd(c, globals::game + 0x68);
	uint32_t sum = 0;
	for (uint32_t k = 1; k < player_slots; ++k) {
		if (!(mask >> (rd(c, globals::players + k * player_size + id_at) & 31) & 1)) continue;
		sum += rd(c, globals::players_unknown_e30 + k * player_size + 4 * rd(c, player + id_at));
	}
	return static_cast<int32_t>(sum);
}

int32_t player_cities_luxury_upkeep(rc::Cpu& c, uint32_t player) { return static_cast<int32_t>(cities_sum(c, player, 0x25c)); }

int32_t player_total_costs(rc::Cpu& c, uint32_t player) {
	const uint32_t first = cities_sum(c, player, 0x260) + cities_sum(c, player, 0x25c);
	uint32_t total = first + cities_sum(c, player, 0x24c);
	const uint32_t government = rd(c, player + 0xa0);
	uint32_t units = 0;
	if (rd(c, player + 0x194)) {
		// What a unit over the free ones costs, which the function fills through a pointer to it; the call goes
		// below it.
		constexpr uint32_t depth = 4;
		const uint32_t support = c.esp - depth;
		method_at(c, depth, civ3_government_unit_support, globals::leader_titles, {rd(c, player + id_at), government, support, 0});
		const uint32_t each = rd(c, support);
		const auto over = [&] {
			const uint32_t units_there = rd(c, player + 0x18c) - call_method(c, civ3_player_maintenance_free_units, player);
			return (units_there - call_method(c, civ3_player_free_unit_count, player, {government})) * each;
		};
		if (static_cast<int32_t>(over()) > 0) units = over();
	}
	total += call_method(c, civ3_player_improvements_maintenance, player, {government}) + units;
	const uint32_t mask = rd(c, globals::game + 0x68);
	uint32_t tribute = 0;
	for (uint32_t k = 1; k < player_slots; ++k)
		if (mask >> (rd(c, globals::players + k * player_size + id_at) & 31) & 1) tribute += rd(c, player + 0xe34 + 4 * (k - 1));
	return static_cast<int32_t>(tribute + total);
}

} // namespace civ3::game

CIV3_ADAPTER(domestic_advisor_draw_cities, civ3::ui::domestic_advisor_draw_cities);
CIV3_ADAPTER(domestic_advisor_draw_income, civ3::ui::domestic_advisor_draw_income);
CIV3_ADAPTER(domestic_advisor_init, civ3::ui::domestic_advisor_init);
CIV3_ADAPTER(domestic_advisor_key, civ3::ui::domestic_advisor_key);
CIV3_ADAPTER(domestic_advisor_paint, civ3::ui::domestic_advisor_paint);
CIV3_ADAPTER(domestic_advisor_left_down, civ3::ui::domestic_advisor_left_down);
CIV3_ADAPTER(domestic_advisor_right_up, civ3::ui::domestic_advisor_right_up);
CIV3_ADAPTER(domestic_advisor_mouse_move, civ3::ui::domestic_advisor_mouse_move);
CIV3_ADAPTER(domestic_advisor_draw_icons, civ3::ui::domestic_advisor_draw_icons);
CIV3_ADAPTER(domestic_advisor_column_tip, civ3::ui::domestic_advisor_column_tip);
CIV3_ADAPTER(domestic_advisor_press, civ3::ui::domestic_advisor_press);
CIV3_ADAPTER(domestic_advisor_release_drag, civ3::ui::domestic_advisor_release_drag);
CIV3_ADAPTER(domestic_advisor_scrolled, civ3::ui::domestic_advisor_scrolled);
CIV3_ADAPTER(domestic_advisor_help_at, civ3::ui::domestic_advisor_help_at);
CIV3_ADAPTER(domestic_advisor_header_click, civ3::ui::domestic_advisor_header_click);
CIV3_ADAPTER(domestic_advisor_sort, civ3::ui::domestic_advisor_sort);
CIV3_ADAPTER(domestic_advisor_release, civ3::ui::domestic_advisor_release);
CIV3_ADAPTER(domestic_advisor_wheel, civ3::ui::domestic_advisor_wheel);
CIV3_ADAPTER(domestic_advisor_command, civ3::ui::domestic_advisor_command);
CIV3_ADAPTER(domestic_advisor_city_advice, civ3::ui::domestic_advisor_city_advice);
CIV3_ADAPTER(domestic_advisor_happiness_advice, civ3::ui::domestic_advisor_happiness_advice);
CIV3_ADAPTER(domestic_advisor_keeps_art, civ3::ui::domestic_advisor_keeps_art);
CIV3_ADAPTER(domestic_advisor_construct, civ3::ui::domestic_advisor_construct);
CIV3_ADAPTER(domestic_advisor_destruct, civ3::ui::domestic_advisor_destruct);
CIV3_ADAPTER(domestic_advisor_delete, civ3::ui::domestic_advisor_delete);
CIV3_ADAPTER(domestic_advisor_delete_from_surface, civ3::ui::domestic_advisor_delete_from_surface);
CIV3_ADAPTER(domestic_advisor_draw_title, civ3::ui::domestic_advisor_draw_title);
CIV3_ADAPTER(domestic_advisor_draw_sliders, civ3::ui::domestic_advisor_draw_sliders);
CIV3_ADAPTER(city_draw_order_icon, civ3::ui::city_draw_order_icon);
CIV3_ADAPTER(player_small_wonder_income, civ3::game::player_small_wonder_income);
CIV3_ADAPTER(player_tribute_income, civ3::game::player_tribute_income);
CIV3_ADAPTER(player_cities_luxury_upkeep, civ3::game::player_cities_luxury_upkeep);
CIV3_ADAPTER(player_total_costs, civ3::game::player_total_costs);
CIV3_ADAPTER(domestic_advisor_list_cities, civ3::ui::domestic_advisor_list_cities);
CIV3_ADAPTER(domestic_advisor_set_science, civ3::ui::domestic_advisor_set_science);
CIV3_ADAPTER(domestic_advisor_set_luxury, civ3::ui::domestic_advisor_set_luxury);
CIV3_ADAPTER(domestic_advisor_arrange, civ3::ui::domestic_advisor_arrange);
CIV3_ADAPTER(domestic_advisor_draw_government, civ3::ui::domestic_advisor_draw_government);

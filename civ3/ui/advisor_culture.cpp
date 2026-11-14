// The cultural advisor's screen (civ3/include/civ3/ui/advisor_culture.h).

#include "civ3/ui/advisor_culture.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/advisor_text.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/scroll_bar.h"

#include <array>

CIV3_HAND_WRITTEN(advisor_click);
CIV3_HAND_WRITTEN(advisor_mouse_move);
CIV3_HAND_WRITTEN(advisor_draw);
CIV3_HAND_WRITTEN(building_civilopedia_kind);
CIV3_HAND_WRITTEN(city_zoom_to);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(civilopedia_open);
CIV3_HAND_WRITTEN(civilopedia_show_entry);
CIV3_HAND_WRITTEN(culture_building_points);
CIV3_HAND_WRITTEN(date_append_text);
CIV3_HAND_WRITTEN(map_minimap_place);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(scroll_bar_defaults_small);
CIV3_RECOMPILED(_stricmp);
CIV3_HAND_WRITTEN(text_spread);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(button_set_tooltip);
CIV3_HAND_WRITTEN(city_has_improvement);
CIV3_HAND_WRITTEN(city_improvement_obsolete);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(opengl_draw_line);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(region_map_add);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(surface_copy_same_area);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(window_fill_rect);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(window_redraw_rect);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(window_shown);

namespace civ3::ui {

namespace {

using namespace advisor_text;

// The screen's fields, by their places in the form.
constexpr uint32_t parent_at = 0x130, surface_at = 0x274;
constexpr uint32_t hovered_at = 0x5b4;
constexpr uint32_t labels_at = 0x5b8, line = 0x104;
constexpr uint32_t row_font_at = 0x2944;
constexpr uint32_t top_at = 0x2948, count_at = 0x294c, slots_at = 0x2950;
constexpr uint32_t selected_at = 0x3150;
constexpr uint32_t buildings_at = 0x3154, buildings_top_at = 0x3158, shown_buildings_at = 0x315c;
constexpr uint32_t last_top_at = 0x3178, last_building_top_at = 0x317c;
constexpr uint32_t hover_row_at = 0x3180, sounded_row_at = 0x3184;
constexpr uint32_t ascending_at = 0x3188, sorted_ascending_at = 0x31a4, column_at = 0x31c0, sorted_column_at = 0x31c4;
constexpr uint32_t cursor_set_at = 0x31c8, keeps_art_at = 0x31c9;
constexpr uint32_t view_button_at = 0x4d1c, close_button_at = 0x53f0;
constexpr uint32_t row_boxes_at = 0x5ae4, building_boxes_at = 0x5b64;
constexpr uint32_t regions_at = 0x5bd4;
constexpr uint32_t arrow_at = 0x5c34, meter_at = 0x5c38, view_icons_at = 0x5c3c, map_at = 0x5c40;
constexpr uint32_t rows_bar_at = 0x5c44, buildings_bar_at = 0x7004;
// The window's slots.
constexpr uint32_t slot_show = 0x4, slot_hide = 0x8, slot_refresh = Window::refresh, slot_command = 0xd4;
constexpr uint32_t player_size = 0x20e4;
constexpr uint32_t building_size = 0x110;
constexpr uint32_t rows = 8, building_rows = 7;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s32(uint32_t v) { return static_cast<int32_t>(v); }
uint32_t rd(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }
int32_t rds(const rc::Cpu& c, uint32_t at) { return s32(rc::rd32(c.mem, at)); }
uint32_t rd_field(const rc::Cpu& c, Form self, uint32_t at) { return rd(c, self.addr + at); }
int32_t field(const rc::Cpu& c, Form self, uint32_t at) { return rds(c, self.addr + at); }
void set_field(rc::Cpu& c, Form self, uint32_t at, int32_t v) { rc::wr32(c.mem, self.addr + at, u32(v)); }

int32_t slot(const rc::Cpu& c, Form self, int32_t k) { return field(c, self, slots_at + 4 * u32(k)); }
uint32_t surface_of(Form self) { return self.addr + surface_at; }
void refresh(rc::Cpu& c, Form self) { call_virtual(c, self.addr, slot_refresh); }

uint32_t screen_culture(const rc::Cpu& c) { return globals::players_culture + rd(c, globals::screen_player) * player_size; }

bool in_box(int32_t x, int32_t y, int32_t left, int32_t right, int32_t top, int32_t bottom) {
	return x >= left && x < right && y >= top && y < bottom;
}

// The meter's panel and the buildings' column, both over the Civilopedia's page on culture.
bool over_culture_help(int32_t x, int32_t y) {
	return in_box(x, y, 0x1ed, 0x29d, 0x63, 0xa4) || in_box(x, y, 0x175, 0x1b1, 0xf3, 0x2d6);
}

// What the mouse is over: the region's id, -1 where it is over none.
int32_t region_id_at(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	// The id, which the map fills through a pointer to it; the call goes below it.
	constexpr uint32_t depth = 4;
	const uint32_t id = c.esp - depth;
	const int32_t found = direct_at<region_map_at>(c, depth, RegionMap(c, self.addr + regions_at), x, y, gaddr<uint32_t>(id), gaddr<uint32_t>(0u));
	return found == -1 ? -1 : rds(c, id);
}

void set_city_cursor(rc::Cpu& c, Form self) {
	if ((rd(c, globals::game + 0x20) & 0x80000) && !rc::rd8(c.mem, self.addr + cursor_set_at)) {
		call_method(c, civ3_window_set_cursor_image, self.addr,
		            {globals::city_cursor, rd(c, globals::city_cursor_x), rd(c, globals::city_cursor_y)});
		rc::wr8(c.mem, self.addr + cursor_set_at, 1);
	}
}

void sound_if_on(rc::Cpu& c, uint32_t name) {
	if (call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {name});
}

// A column's header chosen: it sorts by it, or its order turns over if it already does.
void choose_column(rc::Cpu& c, Form self, int32_t column) {
	if (field(c, self, column_at) == column) {
		const uint32_t at = self.addr + ascending_at + 4 * u32(column);
		rc::wr32(c.mem, at, rd(c, at) == 0);
		return;
	}
	set_field(c, self, column_at, column);
	call(c, civ3_play_sound_effect, {0x1a});
}

} // namespace

bool culture_date_after(rc::Cpu& c, uint32_t self, uint32_t other) {
	// A part that is 0 stands for 1.
	const auto at_least_one = [&](uint32_t date) {
		const int32_t v = rds(c, date + 0x68);
		return v ? v : 1;
	};
	const int32_t mine = at_least_one(self), theirs = at_least_one(other);
	const uint32_t calendar = rd(c, self + 0x5c);
	if (calendar == 0) return mine > theirs;
	if (calendar > 2) return false;
	if (mine > theirs) return true;
	// The same year and the same part of it (never an earlier or later one: the quirk stays).
	const uint32_t part = calendar == 1 ? 0x60 : 0x64;
	return mine == theirs && rd(c, self + part) == rd(c, other + part);
}

bool date_before(rc::Cpu& c, uint32_t self, uint32_t other) {
	const auto at_least_one = [&](uint32_t date) {
		const int32_t v = rds(c, date + 0x68);
		return v ? v : 1;
	};
	const int32_t mine = at_least_one(self), theirs = at_least_one(other);
	// The part's comparison of the original, one added to each first.
	const auto part_before = [&](uint32_t part) {
		return static_cast<int32_t>(rd(c, self + part) + 1) < static_cast<int32_t>(rd(c, other + part) + 1);
	};
	switch (rd(c, self + 0x5c)) {
	case 0: return mine < theirs;
	case 1: return mine < theirs || (mine == theirs && part_before(0x60));
	// The same year only, whatever its part: the quirk stays.
	case 2: return mine == theirs;
	default: return false;
	}
}

void culture_city_points(rc::Cpu& c, uint32_t self, uint32_t city, gaddr<int32_t> wonders, gaddr<int32_t> buildings,
                         gaddr<int32_t> rest) {
	if (buildings.addr) rc::wr32(c.mem, buildings.addr, 0);
	if (wonders.addr) rc::wr32(c.mem, wonders.addr, 0);
	if (rest.addr) rc::wr32(c.mem, rest.addr, 0);
	for (int32_t i = 0; i < rds(c, globals::scenario_building_count); ++i) {
		const auto b = u32(i);
		if (!static_cast<uint8_t>(call_method(c, civ3_city_has_improvement, city, {b, 0}))) continue;
		const bool obsolete = static_cast<uint8_t>(call_method(c, civ3_city_improvement_obsolete, city, {b}));
		const uint32_t flags = rd(c, rd(c, globals::scenario_buildings) + b * building_size + 0xf0);
		if (obsolete && !(flags & 4)) continue;
		const uint32_t to = flags & 4 ? wonders.addr : buildings.addr;
		if (to) {
			const uint32_t points = call_method(c, civ3_culture_building_points, self, {b, city});
			rc::wr32(c.mem, to, rd(c, to) + points);
		}
	}
	if (rest.addr) rc::wr32(c.mem, rest.addr, rd(c, city + 0x13c) - rd(c, wonders.addr) - rd(c, buildings.addr));
}

void culture_advisor_init(rc::Cpu& c, Form self) {
	const uint32_t a = self.addr;
	rc::wr8(c.mem, a + 0x2840, 0);
	rc::wr8(c.mem, a + cursor_set_at, 0);
	rc::wr8(c.mem, a + keeps_art_at, 0);
	rc::wr32(c.mem, a + 0x5ac, 0);
	rc::wr32(c.mem, a + 0x574, 0);
	rc::wr32(c.mem, a + 0x578, 0);
	rc::wr8(c.mem, a + 0x57c, 0);
	set_field(c, self, last_top_at, -1);
	set_field(c, self, last_building_top_at, -1);
	rc::wr32(c.mem, a + view_icons_at, 0);
	rc::wr32(c.mem, a + meter_at, 0);
	rc::wr32(c.mem, a + arrow_at, 0);
	set_field(c, self, hover_row_at, -1);
	set_field(c, self, sounded_row_at, -1);
	for (uint32_t k = 0; k < 0x1e; ++k) rc::wr8(c.mem, a + labels_at + line * k, 0);
	rc::wr32(c.mem, a + top_at, 0);
	rc::wr32(c.mem, a + count_at, 0);
	for (uint32_t k = 0; k < 0x200; ++k) set_field(c, self, slots_at + 4 * k, -1);
	for (uint32_t k = 0; k < 7; ++k) {
		rc::wr32(c.mem, a + ascending_at + 4 * k, 1);
		rc::wr32(c.mem, a + sorted_ascending_at + 4 * k, 1);
	}
	rc::wr32(c.mem, a + ascending_at, 0);
	rc::wr32(c.mem, a + column_at, 1);
	rc::wr32(c.mem, a + sorted_column_at, 1);
	rc::wr32(c.mem, a + sorted_ascending_at, 0);
	rc::wr32(c.mem, a + ascending_at + 4, 0);
	rc::wr32(c.mem, a + sorted_ascending_at + 4, 0);
	// The rows' boxes, each also a region of the mouse's, and the buildings'.
	for (uint32_t k = 0, y = 0x13a; k < rows; ++k, y += 0x2d) {
		const uint32_t box = a + row_boxes_at + 16 * k;
		rc::wr32(c.mem, box, 0x72);
		rc::wr32(c.mem, box + 4, y);
		rc::wr32(c.mem, box + 8, 0x29e);
		rc::wr32(c.mem, box + 12, y + 0x2d);
		call_method(c, civ3_region_map_add, a + regions_at, {k, 0, 0x72, y, 0x22c, 0x2d, 0});
	}
	for (uint32_t k = 0, y = 0x136; k < building_rows; ++k, y += 0x37) {
		const uint32_t box = a + building_boxes_at + 16 * k;
		rc::wr32(c.mem, box, 0x2d4);
		rc::wr32(c.mem, box + 4, y);
		rc::wr32(c.mem, box + 8, 0x3f1);
		rc::wr32(c.mem, box + 12, y + 0x37);
		call_method(c, civ3_region_map_add, a + regions_at, {rows + k, 0, 0x2d4, y, 0x11d, 0x37, 0});
	}
	const uint32_t f = font(c, 0xc);
	const Button close(c, a + close_button_at);
	rc::wr32(c.mem, a + row_font_at, f);
	rc::wr32(c.mem, a + top_at, 0);
	set_field(c, self, selected_at, -1);
	direct<button_create>(c, close, gaddr<const char>(0), 0x17, 0x3b8, 0x2ce, 0x48, 0x30, gaddr<void>(a), 0u);
	for (uint32_t k = 0; k < 3; ++k) close.images()[k] = globals::advisor_close_sprites + 0x2c * k;
	temp_clear(c);
	temp_append_at(c, call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {rd(c, rd(c, globals::text_labels) + 0x6f0)}));
	call_method(c, civ3_button_set_tooltip, close.addr, {temp});
	call_virtual(c, close.addr, slot_hide);
	// The map's frame (left, top, right, bottom, twice).
	static constexpr std::array<uint32_t, 8> frame = {0x5e, 0x140, 0x5e, 0x2c7, 0x3d5, 0x140, 0x3d5, 0x2c7};
	for (uint32_t k = 0; k < frame.size(); ++k) rc::wr32(c.mem, a + 0x5ac4 + 4 * k, frame[k]);
	rc::wr32(c.mem, a + map_at, globals::advisor_map_view);
	call(c, civ3_scroll_bar_defaults_small);
	call_method(c, civ3_scroll_bar_create, a + rows_bar_at, {0x5e, 0x142, 0xa, 0x160, a, 0, 0});
	call_method(c, civ3_scroll_bar_create, a + buildings_bar_at, {0x3c5, 0x131, 0xa, 0x18d, a, 1, 0});
	call_virtual(c, a + rows_bar_at, slot_hide);
	call_virtual(c, a + buildings_bar_at, slot_hide);
}

void culture_advisor_command(rc::Cpu& c, Form self, int32_t id) {
	if (id == 0x17) {
		call_virtual(c, rd(c, self.addr + parent_at), slot_command, {0});
		return;
	}
	if (id != 0) return;
	const int32_t selected = field(c, self, selected_at);
	if (selected < 0 || rc::rd8(c.mem, globals::game_setup_unknown_1a72)) return;
	const uint32_t city = city_at(c, slot(c, self, selected));
	call_virtual(c, self.addr, slot_hide);
	call(c, civ3_play_sound_effect, {7});
	direct<aerial_view_open>(c, AerialView(c, globals::aerial_view), gaddr<City>(city));
	call_method(c, civ3_window_open, globals::advisors, {0});
	call_method(c, civ3_window_open, self.addr, {0});
}

void culture_advisor_paint(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	direct<culture_advisor_list_cities>(c, self);
	// The aerial view's button, where there is a city and the scenario lets it.
	if (slot(c, self, 0) != -1 && !rc::rd8(c.mem, globals::game_setup_unknown_1a72))
		call_virtual(c, self.addr + view_button_at, slot_show, {0});
	else
		call_virtual(c, self.addr + view_button_at, slot_hide);
	call_method(c, civ3_opengl_init, globals::opengl_renderer, {surface});
	const uint32_t own = rd(c, surface + 4);
	call_method(c, civ3_form_clear, self.addr, {own ? call_virtual(c, own, 0xc0) : 0xff});
	// The advisors' common background, but its leftmost part.
	const uint32_t back = globals::advisor_background;
	const uint32_t height = rd(c, back + 4) ? call_virtual(c, rd(c, back + 4), 0xdc) : 0;
	const uint32_t width = rd(c, back + 4) ? call_virtual(c, rd(c, back + 4), 0xd8) : 0;
	call_method(c, civ3_surface_copy_same_area, back, {surface, 0x42, 0, width - 0x42, height});
	direct<culture_advisor_sort>(c, self);
	int32_t x = -1, y = -1;
	const int32_t selected = field(c, self, selected_at);
	if (selected >= 0) {
		if (const uint32_t city = city_at(c, slot(c, self, selected))) {
			x = static_cast<int16_t>(rc::rd16(c.mem, city + 0x24));
			y = static_cast<int16_t>(rc::rd16(c.mem, city + 0x26));
		}
	}
	direct<culture_advisor_draw_map>(c, self, true, x, y);
	// The selection kept among the rows shown, and its arrow.
	const int32_t top = field(c, self, top_at);
	int32_t row = field(c, self, selected_at) - top;
	if (row < 0) {
		row = 0;
		set_field(c, self, selected_at, top);
	} else if (row >= static_cast<int32_t>(rows)) {
		row = rows - 1;
		set_field(c, self, selected_at, top + row);
	}
	const uint32_t box = self.addr + row_boxes_at + 16 * u32(row);
	call_method(c, civ3_sprite_draw, rd_field(c, self, arrow_at), {surface, rd(c, box + 8), rd(c, box + 4) + 0xd, 0});
	direct<culture_advisor_draw_titles>(c, self);
	direct<culture_advisor_draw_total>(c, self);
	direct<culture_advisor_draw_cities>(c, self);
	direct<culture_advisor_draw_buildings>(c, self);
	call_method(c, civ3_advisor_draw, self.addr);
}

void culture_advisor_draw_titles(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	const auto label = [&](uint32_t at, uint32_t f, int32_t x, int32_t y) {
		temp_clear(c);
		temp_append_at(c, self.addr + at);
		draw_temp_at(c, surface, f, x, y);
	};
	set_font(c, surface, font(c, 0xe));
	style_black(c, surface);
	temp_clear(c);
	temp_append_at(c, self.addr + 0x1a08);
	draw_temp_at(c, surface, font(c, 0xe), 0x7c, 0x107);
	temp_clear(c);
	const uint32_t f = font(c, 0xc);
	temp_append_at(c, self.addr + labels_at);
	draw_temp_at(c, surface, f, 0xed, 0x107);
	label(0xcd4, f, 0x12d, 0x107);
	style(c, surface, colour(c, 0x80002992, 0x800014d2));
	label(labels_at, f, 0x180, 0x100);
	int32_t y = rds(c, f + 0x10) + 0x107;
	label(0x6bc, f, 0x180, y);
	y -= rds(c, f + 0x10);
	style(c, surface, colour(c, 0x800083c0, 0x800041e0));
	label(0x8c4, f, 0x1cb, y);
	style(c, surface, colour(c, 0x8000f324, 0x80007984));
	label(0xacc, f, 0x239, y);
	temp_clear(c);
	set_font(c, surface, font(c, 0x18));
	style_black(c, surface);
	// The title, its letters spread out, over the background's strip of it.
	temp_clear(c);
	temp_append_at(c, self.addr + 0x1f1c);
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
	// The date.
	temp_clear(c);
	temp_append_at(c, self.addr + 0x2124);
	temp_append(c, " ");
	call(c, civ3_date_append_text);
	draw_temp_at(c, surface, font(c, 0x10), 0x1ed, 0xc8);
	temp_clear(c);
}

void culture_advisor_draw_cities(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	int32_t k = field(c, self, top_at);
	const bool scrolled = k > 0;
	for (uint32_t row = 0; slot(c, self, k) != -1 && row < rows; ++row, ++k) {
		const uint32_t box = self.addr + row_boxes_at + 16 * row;
		style_black(c, surface);
		if (rd_field(c, self, hover_row_at) == row) style(c, surface, colour(c, 0x8000b2e0, 0x80005960));
		if (field(c, self, selected_at) == k) style(c, surface, colour(c, 0x80000397, 0x800001d7));
		const uint32_t f = font(c, 0xe);
		const uint32_t city = city_at(c, slot(c, self, k));
		temp_clear(c);
		temp_append_at(c, city + 0x1e0);
		fit_by_font(c, f, 0x64);
		const int32_t x = rds(c, box) + 0xa, y = rds(c, box + 4);
		draw_temp_at(c, surface, f, x, y + 7);
		call_method(c, civ3_sprite_draw, rd_field(c, self, meter_at), {surface, u32(x), u32(y + 0x19), 0});
		// The bar: the player's culture in the city, against the next power of the border factor.
		const int32_t culture = rds(c, city + 0x140 + 4 * uint32_t{rc::rd8(c.mem, city + 0x28)});
		const int32_t factor = rds(c, globals::scenario_border_factor);
		uint32_t next = u32(factor);
		if (factor > 1) {
			while (s32(next) <= culture) next *= u32(factor);
		}
		const auto fraction = static_cast<float>(rc::fop(c, static_cast<double>(culture), static_cast<double>(s32(next)), '/'));
		if (culture > 0) {
			const uint32_t rgb = colour(c, 0x8000de2a, 0x80006f0a);
			rc::fpush(c, static_cast<double>(fraction));
			rc::farith(c, 0, 69.0, '*', false);
			const auto width = static_cast<uint32_t>(direct<crt::_ftol>(c));
			call_method(c, civ3_window_fill_rect, self.addr, {u32(x), u32(y + 0x1a), width, 0xb, rgb});
		}
		direct<culture_advisor_draw_row>(c, self, city, s32(row));
	}
	const ScrollBar bar(c, self.addr + rows_bar_at);
	if (field(c, self, count_at) > k || scrolled) {
		direct<scroll_bar_set_range>(c, bar, 0, field(c, self, count_at) - s32(rows));
		const int32_t last = field(c, self, count_at) - s32(rows), top = field(c, self, top_at);
		set_field(c, self, last_top_at, last);
		direct<scroll_bar_set_position>(c, bar, top);
		if (!call_method(c, civ3_window_shown, bar.addr)) call_virtual(c, bar.addr, slot_show, {0});
	} else {
		call_virtual(c, bar.addr, slot_hide);
	}
}

void culture_advisor_draw_row(rc::Cpu& c, Form self, uint32_t city, int32_t row) {
	const uint32_t surface = surface_of(self);
	const int32_t y = row * 0x2d + 0x14b;
	const uint32_t f = font(c, 0xc);
	temp_clear(c);
	style_black(c, surface);
	temp_append_int(c, rds(c, city + 0x140 + 4 * uint32_t{rc::rd8(c.mem, city + 0x28)}));
	draw_temp_centered(c, surface, f, 0xf2, y, 0x1e);
	temp_clear(c);
	temp_append_int(c, rds(c, city + 0x5c));
	draw_temp_centered(c, surface, f, 0x147, y, 0xa);
	temp_clear(c);
	style(c, surface, colour(c, 0x80002992, 0x800014d2));
	temp_append_int(c, rds(c, city + 0x13c));
	draw_temp_centered(c, surface, f, 0x191, y, 0xa);
	temp_clear(c);
	style_black(c, surface);
	temp_append_at(c, self.addr + 0x7c0);
	draw_temp_centered(c, surface, f, 0x1be, y, 0xa);
	// What the city's wonders and other buildings earn, which the function fills through pointers to them; the
	// calls go below them.
	constexpr uint32_t depth = 0xc;
	const uint32_t wonders = c.esp - 4, others = c.esp - 8, rest = c.esp - 12;
	direct_at<culture_city_points>(c, depth, screen_culture(c), city, gaddr<int32_t>(wonders), gaddr<int32_t>(others), gaddr<int32_t>(rest));
	const int32_t earned_by_others = rds(c, others), earned_by_wonders = rds(c, wonders);
	temp_clear(c);
	style(c, surface, colour(c, 0x800083c0, 0x800041e0));
	temp_append_int(c, earned_by_others);
	draw_temp_centered(c, surface, f, 0x1eb, y, 0xa);
	temp_clear(c);
	style_black(c, surface);
	temp_append_at(c, self.addr + 0x9c8);
	draw_temp_centered(c, surface, f, 0x21d, y, 0xa);
	temp_clear(c);
	style(c, surface, colour(c, 0x8000f324, 0x80007984));
	temp_append_int(c, earned_by_wonders);
	draw_temp_centered(c, surface, f, 0x24f, y, 0xa);
	temp_clear(c);
}

void culture_advisor_draw_total(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	const uint32_t f = font(c, 0xc);
	style(c, surface, colour(c, 0x80001bc5, 0x80000de5));
	temp_clear(c);
	temp_append_at(c, self.addr + 0x1c10);
	draw_temp_centered(c, surface, f, 0x1ed, 0x74, 0xb0);
	temp_clear(c);
	const uint32_t total = font(c, 0xe);
	temp_append_int(c, rds(c, screen_culture(c) + 0x20));
	draw_temp_centered(c, surface, total, 0x1ed, 0x85, 0xb0);
	temp_clear(c);
}

void culture_advisor_draw_buildings(rc::Cpu& c, Form self) {
	const uint32_t surface = surface_of(self);
	set_field(c, self, buildings_at, 0);
	const uint32_t title = font(c, 0x12);
	const int32_t selected = field(c, self, selected_at);
	if (selected < 0) return;
	const uint32_t city = city_at(c, slot(c, self, selected));
	if (!city) return;
	temp_clear(c);
	style_black(c, surface);
	set_font(c, surface, title);
	temp_append_at(c, city + 0x1e0);
	fit_by_surface(c, surface, 0x69);
	// The rectangle of the city's name, which the text's drawing gets a pointer to; the call goes below it.
	constexpr uint32_t depth = 0x10;
	const uint32_t rect = c.esp - depth;
	rc::wr32(c.mem, rect, 0x320);
	rc::wr32(c.mem, rect + 4, 0xff);
	rc::wr32(c.mem, rect + 8, 0x389);
	rc::wr32(c.mem, rect + 12, 0x113);
	method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {temp, rect, temp_length(c)});
	for (uint32_t k = 0; k < building_rows; ++k) set_field(c, self, shown_buildings_at + 4 * k, -1);
	const uint32_t f = font(c, 0xa);
	set_font(c, surface, f);
	const uint32_t labels = self.addr;
	bool more = false;
	// A wonder (or great wonder) in one colour, others in another.
	const auto kind_colour = [&](uint32_t b) {
		const uint32_t flags = rd(c, rd(c, globals::scenario_buildings) + b * building_size + 0xf0);
		style(c, surface, !(flags & 4) && !(flags & 8) ? colour(c, 0x800083c0, 0x800041e0) : colour(c, 0x8000f324, 0x80007984));
	};
	for (int32_t i = 0; i < rds(c, globals::scenario_building_count); ++i) {
		const auto b = u32(i);
		if (!static_cast<uint8_t>(call_method(c, civ3_city_has_improvement, city, {b, 0}))) continue;
		const bool obsolete = static_cast<uint8_t>(call_method(c, civ3_city_improvement_obsolete, city, {b}));
		const uint32_t record = rd(c, globals::scenario_buildings) + b * building_size;
		if (obsolete && !(rd(c, record + 0xf0) & 4)) continue;
		if (rds(c, record + 0x98) <= 0) continue;
		const int32_t row = field(c, self, buildings_at) - field(c, self, buildings_top_at);
		if (row < 0 || row >= static_cast<int32_t>(building_rows)) {
			more = true;
		} else {
			set_field(c, self, shown_buildings_at + 4 * u32(row), i);
			const uint32_t box = self.addr + building_boxes_at + 16 * u32(row);
			const int32_t left = rds(c, box) + 0xa, top = rds(c, box + 4);
			call_method(c, civ3_sprite_draw, direct<city_form_building_icon>(c, CityForm(c, globals::city_form), static_cast<int32_t>(b), false).addr,
			            {surface, u32(left), u32(top), 0});
			kind_colour(b);
			int32_t x = left + 0x37, y = top + 5;
			temp_clear(c);
			temp_append_at(c, rd(c, globals::scenario_buildings) + b * building_size + 0x44);
			temp_append(c, " ");
			temp_append_at(c, labels + 0x10e4);
			temp_append(c, " ");
			temp_append_at(c, city + 0x1e0);
			fit_by_font(c, f, 0x8f);
			draw_temp_at(c, surface, f, x, y);
			temp_clear(c);
			y += 0xf;
			style_black(c, surface);
			temp_append_at(c, labels + 0x11e8);
			temp_append(c, " ");
			const uint32_t entry = rd(c, city + 0xc4) + b * 0xc;
			// Its year, BC where it is below 0.
			const int32_t year = rds(c, entry);
			temp_append_int(c, year < 0 ? s32(0 - u32(year)) : year);
			temp_append(c, " ");
			temp_append_at(c, call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {rd(c, rd(c, globals::text_labels) + (year < 0 ? 0x4a8 : 0x4ac))}));
			draw_temp_at(c, surface, f, x, y);
			temp_clear(c);
			y += 0xf;
			temp_append_at(c, labels + 0x2020);
			draw_temp_at(c, surface, f, x, y);
			x += s32(call_method(c, civ3_font_text_width, f, {temp}));
			temp_clear(c);
			temp_append(c, " ");
			kind_colour(b);
			temp_append_int(c, rds(c, rd(c, city + 0xc4) + b * 0xc + 8));
			draw_temp_at(c, surface, f, x, y);
			style_black(c, surface);
		}
		set_field(c, self, buildings_at, field(c, self, buildings_at) + 1);
	}
	const ScrollBar bar(c, self.addr + buildings_bar_at);
	if (more) {
		direct<scroll_bar_set_range>(c, bar, 0, field(c, self, buildings_at) - s32(building_rows));
		const int32_t last = field(c, self, buildings_at) - s32(building_rows), top = field(c, self, buildings_top_at);
		set_field(c, self, last_building_top_at, last);
		direct<scroll_bar_set_position>(c, bar, top);
		if (!call_method(c, civ3_window_shown, bar.addr)) call_virtual(c, bar.addr, slot_show, {0});
	} else {
		call_virtual(c, bar.addr, slot_hide);
	}
}

void culture_advisor_draw_map(rc::Cpu& c, Form self, bool redraw, int32_t x, int32_t y) {
	const uint32_t surface = surface_of(self);
	const uint32_t view = rd_field(c, self, map_at);
	int32_t left = 0x50, top = 0x5a;
	// The map centred in its box along its shorter side.
	const int32_t fit = rds(c, view + 0x84c);
	if (fit > 1) top += (rds(c, view + 0x854) - rds(c, view + 0xb14)) / 2;
	else if (fit < 1) left += (rds(c, view + 0x850) - rds(c, view + 0xb10)) / 2;
	const int32_t width = rds(c, view + 0xb10), height = rds(c, view + 0xb14);
	const uint32_t own = rd(c, surface + 4);
	call_method(c, civ3_window_fill_rect, self.addr, {u32(left), u32(top), u32(width), u32(height), own ? call_virtual(c, own, 0xc0) : 0xff});
	call_method(c, civ3_surface_copy_area, view + 0x858,
	            {surface, 0, 0, u32(left), u32(top), rd(c, view + 0xb10), rd(c, view + 0xb14)});
	if (x >= 0 || y >= 0) {
		// The city's place in the map's pixels, which the function fills through pointers; the call goes below them.
		constexpr uint32_t depth = 8;
		const uint32_t px = c.esp - 4, py = c.esp - 8;
		call_at(c, depth, civ3_map_minimap_place, {u32(x), u32(y), px, py, rd(c, view + 0xb10), rd(c, view + 0xb14)});
		const int32_t at_x = rds(c, px), at_y = rds(c, py);
		call_method(c, civ3_opengl_set_opacity, globals::opengl_renderer, {0xc0});
		call_method(c, civ3_opengl_set_line_width, globals::opengl_renderer, {1});
		call_method(c, civ3_opengl_set_color, globals::opengl_renderer, {colour(c, 0x800007ff, 0x800003ff)});
		const int32_t line_y = at_y + top;
		call_method(c, civ3_opengl_draw_line, globals::opengl_renderer, {u32(left), u32(line_y), u32(rds(c, view + 0xb10) + left), u32(line_y)});
		const int32_t line_x = left + at_x;
		call_method(c, civ3_opengl_draw_line, globals::opengl_renderer, {u32(line_x), u32(top), u32(line_x), u32(rds(c, view + 0xb14) + top)});
	}
	if (redraw) {
		// The rectangle drawn, which the redraw gets a pointer to; the call goes below it.
		constexpr uint32_t depth = 0x10;
		const uint32_t rect = c.esp - depth;
		rc::wr32(c.mem, rect, u32(left));
		rc::wr32(c.mem, rect + 4, u32(top));
		rc::wr32(c.mem, rect + 8, u32(left + width));
		rc::wr32(c.mem, rect + 12, u32(top + height));
		method_at(c, depth, civ3_window_redraw_rect, self.addr, {rect, 0});
	}
}

void culture_advisor_left_down(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	call_method(c, civ3_advisor_click, self.addr, {u32(x), u32(y)});
	const bool shift = (call_import(c, imports::GetAsyncKeyState, {0x10}) >> 8 & 0xff) != 0;
	direct<culture_advisor_header_click>(c, self, x, y, shift);
	const int32_t id = region_id_at(c, self, x, y);
	if (id != -1 && id < static_cast<int32_t>(rows)) {
		const int32_t k = field(c, self, top_at) + id;
		if (city_at(c, slot(c, self, k))) {
			set_field(c, self, selected_at, k);
			set_field(c, self, buildings_top_at, 0);
		}
	}
	refresh(c, self);
}

void culture_advisor_scrolled(rc::Cpu& c, Form self, int32_t which, int32_t position) {
	set_field(c, self, which == 0 ? top_at : buildings_top_at, position);
	refresh(c, self);
}

void culture_advisor_select_city(rc::Cpu& c, Form self, uint32_t city) {
	const int32_t count = field(c, self, count_at);
	for (int32_t k = 0; k < count; ++k)
		if (slot(c, self, k) == rds(c, city + 0x20)) set_field(c, self, selected_at, k);
}

void culture_advisor_right_up(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	if (over_culture_help(x, y)) {
		call_method(c, civ3_civilopedia_open, globals::civilopedia, {globals::str_gcon_culture, 1});
		return;
	}
	const int32_t id = region_id_at(c, self, x, y);
	if (id == -1) return;
	if (id < static_cast<int32_t>(rows)) {
		// A city: to the domestic advisor, if the one shown closes.
		const uint32_t current = globals::advisors + offsetof(AdvisorsFormLayout, current);
		if (slot(c, self, id) == -1 || !rd(c, current)) return;
		const AdvisorsForm advisors(c, globals::advisors);
		if (!direct<advisors_can_close>(c, advisors)) return;
		rc::wr32(c.mem, current, 0);
		if (!call_method(c, civ3_window_shown, advisors.addr)) return;
		call_virtual(c, advisors.addr, slot_refresh);
		direct<advisors_refresh>(c, advisors);
		return;
	}
	const uint32_t n = u32(id) - rows;
	if (s32(n) >= static_cast<int32_t>(building_rows)) return;
	const int32_t building = field(c, self, shown_buildings_at + 4 * n);
	if (building == -1) return;
	const uint32_t kind = call(c, civ3_building_civilopedia_kind, {u32(building)});
	const uint32_t link = call_method(c, civ3_civilopedia_link, globals::civilopedia, {u32(building), kind});
	call_method(c, civ3_civilopedia_show_entry, globals::civilopedia, {link, 1});
}

bool culture_advisor_release(rc::Cpu& c, Form self) {
	if (!rc::rd8(c.mem, self.addr + keeps_art_at)) {
		const auto release = [&](uint32_t at, uint32_t count) {
			const uint32_t art = rd_field(c, self, at);
			if (!art) return;
			call_virtual(c, art, 0, {count});
			rc::wr32(c.mem, self.addr + at, 0);
		};
		release(view_icons_at, 3);
		release(meter_at, 1);
		release(arrow_at, 1);
	}
	return true;
}

void culture_advisor_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const int32_t before = field(c, self, hovered_at);
	bool over_row = false;
	call_method(c, civ3_advisor_mouse_move, self.addr, {u32(x), u32(y)});
	int32_t hovered;
	if (over_culture_help(x, y)) {
		set_city_cursor(c, self);
		if (before != 8) sound_if_on(c, globals::str_mouseoverright);
		hovered = 8;
	} else {
		const int32_t id = region_id_at(c, self, x, y);
		hovered = id != -1 ? id : (rd_field(c, self, hovered_at) ? -1 : 0);
		if (id != -1 && hovered >= static_cast<int32_t>(rows) && rds(c, self.addr + 0x313c + 4 * u32(hovered)) != -1) {
			set_city_cursor(c, self);
			if (hovered != field(c, self, hovered_at)) sound_if_on(c, globals::str_mouseoverright);
		} else if (rc::rd8(c.mem, self.addr + cursor_set_at)) {
			call_method(c, civ3_window_set_cursor, self.addr, {0x7f00});
			rc::wr8(c.mem, self.addr + cursor_set_at, 0);
		}
	}
	set_field(c, self, hovered_at, hovered);
	for (uint32_t row = 0; row < rows; ++row) {
		const uint32_t box = self.addr + row_boxes_at + 16 * row;
		if (x < rds(c, box) || x > rds(c, box + 8) || y > rds(c, box + 12) || y < rds(c, box + 4)) continue;
		const uint32_t sounded = rd_field(c, self, sounded_row_at);
		rc::wr32(c.mem, self.addr + hover_row_at, row);
		over_row = true;
		if (row == sounded) continue;
		rc::wr32(c.mem, self.addr + sounded_row_at, row);
		if (slot(c, self, s32(row)) != -1) {
			sound_if_on(c, globals::str_mouseoverleftright);
			call(c, civ3_play_sound_effect, {0xf});
		}
		refresh(c, self);
	}
	if (!over_row) {
		const int32_t sounded = field(c, self, sounded_row_at);
		set_field(c, self, hover_row_at, -1);
		if (sounded != -1) {
			set_field(c, self, sounded_row_at, -1);
			refresh(c, self);
		}
	}
}

void culture_advisor_wheel(rc::Cpu& c, Form self, int32_t delta, int32_t x, int32_t) {
	call_method(c, civ3_tooltip_hide, self.addr);
	const bool over_rows = x < 0x2d2;
	const uint32_t at = over_rows ? top_at : buildings_top_at;
	const int32_t top = field(c, self, at);
	if (delta > 0) {
		if (top > 0) {
			set_field(c, self, at, top - 1);
			refresh(c, self);
		}
	} else if (top < field(c, self, over_rows ? last_top_at : last_building_top_at)) {
		set_field(c, self, at, top + 1);
		refresh(c, self);
	}
}

void culture_advisor_double_click(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const int32_t id = region_id_at(c, self, x, y);
	if (id == -1 || id >= static_cast<int32_t>(rows)) return;
	if (!city_at(c, slot(c, self, field(c, self, top_at) + id))) return;
	call_virtual(c, self.addr, slot_hide);
	const uint32_t city = city_at(c, slot(c, self, field(c, self, top_at) + id));
	call_method(c, civ3_city_zoom_to, city, {0x74});
}

void culture_advisor_list_cities(rc::Cpu& c, Form self) {
	set_field(c, self, count_at, 0);
	for (uint32_t k = 0; k < 0x200; ++k) set_field(c, self, slots_at + 4 * k, -1);
	for (int32_t id = 0; id <= rds(c, globals::city_list + 0x10); ++id) {
		const uint32_t city = city_at(c, id);
		if (!city || rc::rd8(c.mem, city + 0x28) != rd(c, globals::screen_player)) continue;
		const int32_t count = field(c, self, count_at);
		set_field(c, self, slots_at + 4 * u32(count), id);
		set_field(c, self, count_at, count + 1);
	}
	const int32_t count = field(c, self, count_at);
	if (field(c, self, top_at) != 0) {
		if (count < static_cast<int32_t>(rows)) set_field(c, self, top_at, 0);
		if (field(c, self, top_at) + s32(rows) > count) set_field(c, self, top_at, count - s32(rows));
	}
	if (field(c, self, selected_at) < 0 && field(c, self, count_at) > 0) set_field(c, self, selected_at, 0);
}

void culture_advisor_header_click(rc::Cpu& c, Form self, int32_t x, int32_t y, bool shift) {
	if (y <= 0xf6 || y >= 0x120) return;
	// The first header holds two columns: Shift chooses the first.
	if (x >= 0x6e && x < 0xd5) return choose_column(c, self, shift ? 0 : 1);
	if (x >= 0xdc && x < 0x122) return choose_column(c, self, 2);
	if (x >= 0x122 && x < 0x169) return choose_column(c, self, 3);
	if (x >= 0x177 && x < 0x1b0) return choose_column(c, self, 4);
	if (x >= 0x1be && x < 0x22c) return choose_column(c, self, 5);
	if (x >= 0x22c && x < 0x28c) return choose_column(c, self, 6);
}

void culture_advisor_sort(rc::Cpu& c, Form self) {
	if (field(c, self, count_at) < 2) return;
	const int32_t sorted = field(c, self, column_at);
	rc::wr32(c.mem, self.addr + sorted_column_at, u32(sorted));
	rc::wr32(c.mem, self.addr + sorted_ascending_at + 4 * u32(sorted), rd_field(c, self, ascending_at + 4 * u32(sorted)));
	// The earned culture's parts, which the function fills through pointers to them; the calls go below them.
	constexpr uint32_t depth = 8;
	const uint32_t wonders = c.esp - 4, others = c.esp - 8;
	std::array<int16_t, 0x200> order{};
	// Selection by the column; `chosen` stays the last where no city's value reaches the bound, and starts at the
	// first row where none does at all (docs/re/departures.md, "The advisors' sorts past their bounds").
	int32_t chosen = 0;
	for (int32_t out = 0; out < field(c, self, count_at); ++out) {
		const auto dir = [&] { return rd_field(c, self, ascending_at + 4 * rd_field(c, self, column_at)); };
		int32_t best = dir() == 1 ? -99999999 : 99999999;
		int32_t best_id = -1;
		for (int32_t k = 0; k < field(c, self, count_at); ++k) {
			const int32_t id = slot(c, self, k);
			if (id == -1) continue;
			const uint32_t city = city_at(c, id);
			if (!city) continue;
			const int32_t column = field(c, self, column_at);
			const bool ascending = dir() == 1;
			const auto take = [&] {
				best_id = rds(c, city + 0x20);
				chosen = k;
			};
			if (column == 0 || column == 1) {
				if (best_id == -1) {
					take();
				} else if (column == 0) {
					const uint32_t a = city + 0x2fc, b = city_at(c, best_id) + 0x2fc;
					const bool after = static_cast<uint8_t>(ascending ? call_method(c, civ3_date_before, a, {b})
					                                                  : u32(direct<culture_date_after>(c, a, b)));
					if (!after) take();
				} else {
					const auto compared = s32(call(c, civ3__stricmp, {city + 0x1e0, city_at(c, best_id) + 0x1e0}));
					if (ascending ? compared >= 0 : compared <= 0) take();
				}
				continue;
			}
			int32_t value;
			if (column == 2) value = rds(c, city + 0x140 + 4 * uint32_t{rc::rd8(c.mem, city + 0x28)});
			else if (column == 3) value = rds(c, city + 0x5c);
			else if (column == 4) value = rds(c, city + 0x13c);
			else if (column == 5 || column == 6) {
				direct_at<culture_city_points>(c, depth, screen_culture(c), city, gaddr<int32_t>(wonders), gaddr<int32_t>(others), gaddr<int32_t>(0u));
				value = rds(c, column == 5 ? others : wonders);
			} else {
				continue;
			}
			if (ascending ? value >= best : value <= best) {
				best = value;
				take();
			}
		}
		order[static_cast<size_t>(out)] = static_cast<int16_t>(best_id);
		set_field(c, self, slots_at + 4 * u32(chosen), -1);
	}
	for (int32_t k = 0; k < field(c, self, count_at); ++k) set_field(c, self, slots_at + 4 * u32(k), order[static_cast<size_t>(k)]);
}

// The text of how a culture compares with another's (0x004f8dc0): the
// CULT record culture::opinion picks, and advice_value 0 where the first is
// under three quarters of the second, 2 where it is between three quarters
// and four thirds of it but not equal to the latter, else left. Its `this`
// is unread.
uint32_t culture_compare_text(rc::Cpu& c, uint32_t, int32_t mine, int32_t theirs) {
	Field<int32_t> value(c.mem, globals::advice_value);
	// The products wrap, as the original's lea and shl do.
	const auto times = [](int32_t v, uint32_t k) { return s32(u32(v) * k); };
	if (times(theirs, 4) < times(mine, 3)) value = 0;
	else if (s32(u32(times(mine, 4)) - u32(times(theirs, 3))) != 0 && times(theirs, 3) <= times(mine, 4)) value = 2;
	const int32_t k = direct<culture::opinion>(c, mine, theirs);
	return rc::rd32(c.mem, globals::scenario_cultures) + 4 + u32(k) * 0x5c;
}

// The cultural advisor's words' parameters (culture_advisor_advice); each
// counts what it speaks of and names the one that rand picks (among the
// count's low 16 bits). Their `this` is the advisor, which they do not read.
namespace {
uint32_t pick(rc::Cpu& c, uint32_t count) {
	const uint32_t n = count & 0xffff;
	return n ? u32(static_cast<int32_t>(call(c, civ3_rand)) % static_cast<int32_t>(n)) & 0xffff : 0;
}
void param_text(rc::Cpu& c, uint32_t index, uint32_t text) { call(c, civ3_text_param_string, {index, text, ~0u, ~0u}); }
int32_t screen_player_id(const rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); }
// Players 1 to 32 as the original's loop walks them: past the last of the
// array its 32 is the bytes after it, read as a player's id and contact.
bool met_in_game(rc::Cpu& c, uint32_t p) {
	const int32_t me = screen_player_id(c);
	if (static_cast<int32_t>(p) == me) return false;
	const uint32_t id = rc::rd32(c.mem, globals::players + p * sizeof(PlayerLayout) + offsetof(PlayerLayout, id));
	if (!(the_game(c).player_bits() & (1u << (id & 31)))) return false;
	const uint32_t contact = globals::players + u32(me) * sizeof(PlayerLayout) + offsetof(PlayerLayout, contact) + 4 * p;
	return rc::rd8(c.mem, contact) & Player::has_contact;
}
// The buildings a city of the screen player's can build (city_can_build_improvement
// with 1) that `want` takes, by building and then city slot; `on` is
// called with each's index and the count so far. Whether `on` stopped.
template <class Want, class On>
bool each_buildable(rc::Cpu& c, Want want, On on) {
	const int32_t buildings = static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_building_count));
	const IdList cities = the_city_list(c);
	for (int32_t b = 0; b < buildings; ++b)
		for (int32_t k = 0; k <= cities.last(); ++k) {
			const City city = find_city(cities, k);
			if (!city || city.owner() != screen_player_id(c)) continue;
			if (!direct<cities::can_build_improvement>(c, city, b, true)) continue;
			if (want(Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)]) && on(b)) return true;
		}
	return false;
}
// A building's name, copied into the game's temporary text as the
// parameter (its strcat onto an emptied temp_str).
void building_param(rc::Cpu& c, int32_t b) {
	const biq::Building r = Ptr<biq::Building>(c.mem, globals::scenario_buildings)[u32(b)];
	const std::string_view name = r.name();
	std::memcpy(ptr(c, globals::temp_str), name.data(), name.size());
	rc::wr8(c.mem, globals::temp_str + u32(name.size()), 0);
	param_text(c, 0, globals::temp_str);
}
template <class Want>
bool building_advice(rc::Cpu& c, Want want) {
	uint32_t count = 0;
	each_buildable(c, want, [&](int32_t) {
		++count;
		return false;
	});
	if (!count) return false;
	uint32_t k = pick(c, count);
	each_buildable(c, want, [&](int32_t b) {
		if (!k) {
			building_param(c, b);
			return true;
		}
		--k;
		return false;
	});
	return true;
}
} // namespace

// CULTURALADVICEOPINION's civilization (0x004fb330): one in the game that
// the screen player has met, its formal name, how its culture compares with
// the player's (culture_compare_text) and its adjective. Whether there is
// one.
bool culture_advisor_opinion_advice(rc::Cpu& c, uint32_t) {
	uint32_t count = 0;
	for (uint32_t p = 1; p <= 32; ++p)
		if (met_in_game(c, p)) ++count;
	if (!count) return false;
	uint32_t k = pick(c, count);
	for (uint32_t p = 1; p <= 32; ++p) {
		if (!met_in_game(c, p)) continue;
		if (!k) {
			const Player them = player(c, p);
			param_text(c, 0, direct<players::civ_formal_name>(c, them).addr);
			const int32_t mine = player(c, u32(screen_player_id(c))).culture().total();
			param_text(c, 1, direct<culture_compare_text>(c, globals::unknown_00a2a7e8, mine, them.culture().total()));
			param_text(c, 2, direct<players::civ_adjective>(c, them).addr);
			return true;
		}
		--k;
	}
	return true;
}

// CULTURALADVICEWONDER's wonder (0x004fb4a0): one a city of the screen
// player's can build. Whether there is one.
bool culture_advisor_wonder_advice(rc::Cpu& c, uint32_t) {
	return building_advice(c, [](biq::Building r) { return (r.characteristics() & biq::Building::wonder) != 0; });
}

// CULTURALADVICEIMPROVEMENT's improvement (0x004fb660): one a city of the
// screen player's can build that is neither a wonder nor a small wonder,
// has none of the flags' bit 0 and gives culture. Whether there is one.
bool culture_advisor_improvement_advice(rc::Cpu& c, uint32_t) {
	return building_advice(c, [](biq::Building r) {
		const uint32_t kinds = r.characteristics();
		return !(kinds & biq::Building::wonder) && !(kinds & biq::Building::small_wonder) && !(r.flags() & 1) &&
		       r.culture() > 0;
	});
}

int32_t culture_advisor_kind(rc::Cpu&, Form) { return 4; }

uint8_t culture_advisor_keeps_art(rc::Cpu& c, Form self) { return rc::rd8(c.mem, self.addr + keeps_art_at); }

// Its buttons, its regions' table and its two scroll bars.
constexpr std::array<uint32_t, 6> button_ats = {0x31cc, 0x38a0, 0x3f74, 0x4648, 0x4d1c, 0x53f0};
constexpr uint32_t table_at = 0x5bd4, scroll_bar_ats[2] = {0x5c44, 0x7004};

Form culture_advisor_construct(rc::Cpu& c, Form self) {
	construct_advisor_base(c, self.addr);
	for (const uint32_t at : button_ats) construct_button(c, self.addr + at);
	construct_table(c, self.addr + table_at);
	for (const uint32_t at : scroll_bar_ats) construct_scroll_bar(c, self.addr + at);
	set_form_vtables(c, self.addr, globals::culture_advisor_vtable, globals::culture_advisor_part_vtable);
	return self;
}

// The members' destructors, the last first, the buttons' inlined.
void culture_advisor_destruct(rc::Cpu& c, Form self) {
	set_form_vtables(c, self.addr, globals::culture_advisor_vtable, globals::culture_advisor_part_vtable);
	destruct_scroll_bar(c, self.addr + scroll_bar_ats[1]);
	destruct_scroll_bar(c, self.addr + scroll_bar_ats[0]);
	destruct_table(c, self.addr + table_at);
	for (size_t k = button_ats.size(); k-- > 0;) destruct_button_inline(c, self.addr + button_ats[k]);
	destruct_advisor_base(c, self.addr);
}

uint32_t culture_advisor_delete(rc::Cpu& c, Form self, int32_t flags) {
	direct<culture_advisor_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t culture_advisor_delete_from_surface(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<culture_advisor_delete>(c, Form(c, surface - surface_at), flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(date_before, civ3::ui::date_before);
CIV3_ADAPTER(culture_date_after, civ3::ui::culture_date_after);
CIV3_ADAPTER(culture_city_points, civ3::ui::culture_city_points);
CIV3_ADAPTER(culture_advisor_init, civ3::ui::culture_advisor_init);
CIV3_ADAPTER(culture_advisor_command, civ3::ui::culture_advisor_command);
CIV3_ADAPTER(culture_advisor_paint, civ3::ui::culture_advisor_paint);
CIV3_ADAPTER(culture_advisor_draw_titles, civ3::ui::culture_advisor_draw_titles);
CIV3_ADAPTER(culture_advisor_draw_cities, civ3::ui::culture_advisor_draw_cities);
CIV3_ADAPTER(culture_advisor_draw_row, civ3::ui::culture_advisor_draw_row);
CIV3_ADAPTER(culture_advisor_draw_total, civ3::ui::culture_advisor_draw_total);
CIV3_ADAPTER(culture_advisor_draw_buildings, civ3::ui::culture_advisor_draw_buildings);
CIV3_ADAPTER(culture_advisor_draw_map, civ3::ui::culture_advisor_draw_map);
CIV3_ADAPTER(culture_advisor_left_down, civ3::ui::culture_advisor_left_down);
CIV3_ADAPTER(culture_advisor_scrolled, civ3::ui::culture_advisor_scrolled);
CIV3_ADAPTER(culture_advisor_select_city, civ3::ui::culture_advisor_select_city);
CIV3_ADAPTER(culture_advisor_right_up, civ3::ui::culture_advisor_right_up);
CIV3_ADAPTER(culture_advisor_release, civ3::ui::culture_advisor_release);
CIV3_ADAPTER(culture_advisor_mouse_move, civ3::ui::culture_advisor_mouse_move);
CIV3_ADAPTER(culture_advisor_wheel, civ3::ui::culture_advisor_wheel);
CIV3_ADAPTER(culture_advisor_double_click, civ3::ui::culture_advisor_double_click);
CIV3_ADAPTER(culture_advisor_list_cities, civ3::ui::culture_advisor_list_cities);
CIV3_ADAPTER(culture_advisor_header_click, civ3::ui::culture_advisor_header_click);
CIV3_ADAPTER(culture_advisor_sort, civ3::ui::culture_advisor_sort);
CIV3_ADAPTER(culture_compare_text, civ3::ui::culture_compare_text);
CIV3_ADAPTER(culture_advisor_opinion_advice, civ3::ui::culture_advisor_opinion_advice);
CIV3_ADAPTER(culture_advisor_wonder_advice, civ3::ui::culture_advisor_wonder_advice);
CIV3_ADAPTER(culture_advisor_improvement_advice, civ3::ui::culture_advisor_improvement_advice);
CIV3_ADAPTER(culture_advisor_kind, civ3::ui::culture_advisor_kind);
CIV3_ADAPTER(culture_advisor_keeps_art, civ3::ui::culture_advisor_keeps_art);
CIV3_ADAPTER(culture_advisor_construct, civ3::ui::culture_advisor_construct);
CIV3_ADAPTER(culture_advisor_destruct, civ3::ui::culture_advisor_destruct);
CIV3_ADAPTER(culture_advisor_delete, civ3::ui::culture_advisor_delete);
CIV3_ADAPTER(culture_advisor_delete_from_surface, civ3::ui::culture_advisor_delete_from_surface);

// The military advisor's panels (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_draw.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_military_text.h"

#include <cstring>

CIV3_HAND_WRITTEN(color_from_rgb);
CIV3_HAND_WRITTEN(text_spread);
CIV3_HAND_WRITTEN(surface_copy_same_area);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(unit_is_leader);
CIV3_HAND_WRITTEN(map_minimap_place);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_draw_line);
CIV3_HAND_WRITTEN(city_order_turns);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(surface_width);
CIV3_HAND_WRITTEN(scroll_bar_set_range);
CIV3_HAND_WRITTEN(scroll_bar_set_position);
CIV3_HAND_WRITTEN(game_has_debug_bit);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_fill_rect);
CIV3_HAND_WRITTEN(window_redraw_rect);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(player_free_unit_count);
CIV3_HAND_WRITTEN(player_maintenance_free_units);
CIV3_HAND_WRITTEN(player_units_maintenance);
CIV3_HAND_WRITTEN(surface_draw_text_centered_in);

namespace civ3::ui {

using namespace military;

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// A government's name.
uint32_t government_name(rc::Cpu& c, int32_t p) {
	return rc::rd32(c.mem, globals::scenario_governments) + u32(player(c, p).government().get()) * 0x1e8 + 0x2c;
}

// "<label> <civilization> - <government>" of a player.
void text_of_player(rc::Cpu& c, uint32_t depth, uint32_t self, int32_t p) {
	text_add(c, self + 0x6fc);
	text_add(c, globals::str_space);
	text_add(c, method_at(c, depth, civ3_player_civ_formal_name, player(c, p).addr));
	text_add(c, globals::str_space);
	text_add(c, globals::str_hyphen);
	text_add(c, globals::str_space);
	text_add(c, government_name(c, p));
}

} // namespace

void military_advisor_draw_maintenance(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x64;
	const uint32_t surface = self + Form::surface_at;
	const uint32_t font = get_font(c, depth, 0xe);
	const auto at = [&](uint32_t x, uint32_t y) { draw_text_at(c, depth, surface, font, x, y); };
	const auto centered = [&](uint32_t x, uint32_t y, uint32_t w) {
		method_at(c, depth, civ3_surface_draw_text_centered_in, surface, {font, temp, x, y, w, text_length(c, temp)});
	};
	const auto you = [&] { return player(c, me(c)); };
	style_gold(c, depth, surface);
	text_clear(c);
	text_add(c, self + 0x1c50);
	at(0x1ab, 0x60);
	text_clear(c);
	const int32_t units = you().unit_count();
	text_add_number(c, units - static_cast<int32_t>(method_at(c, depth, civ3_player_maintenance_free_units, you().addr)));
	centered(0x1ab, 0x73, 0x44);
	text_clear(c);
	text_add(c, self + 0x1d54);
	style_green(c, depth, surface);
	at(0x1a0, 0x92);
	text_clear(c);
	text_add_number(c, static_cast<int32_t>(method_at(c, depth, civ3_player_free_unit_count, you().addr, {u32(you().government())})));
	centered(0x191, 0xa6, 0x78);
	text_clear(c);
	style_red(c, depth, surface);
	text_add(c, self + 0x1e58);
	at(0x190, 0xc4);
	text_clear(c);
	text_add_number(c, static_cast<int32_t>(method_at(c, depth, civ3_player_units_maintenance, you().addr, {u32(you().government())})));
	text_add(c, globals::str_space);
	text_add(c, self + 0x1534);
	centered(0x18c, 0xd7, 0x82);
	text_clear(c);
}

void military_advisor_draw_tabs(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x14;
	const uint32_t surface = self + Form::surface_at;
	const uint32_t font = get_font(c, depth, 0xc);
	const auto field = [&](uint32_t at) { return rc::rd32(c.mem, self + at); };
	const auto by_city = [&] { return rc::rd8(c.mem, self + 0x35f2) != 0; };
	const auto theirs_by_city = [&] { return rc::rd8(c.mem, self + 0x35f3) != 0; };
	const auto at = [&](uint32_t x, uint32_t y) { draw_text_at(c, depth, surface, font, x, y); };
	const auto in_rect = [&](uint32_t rect) { draw_text_rect(c, depth, surface, font, self + rect); };
	// A tab's colour: the one chosen, the one the pointer is on, or black.
	const auto tab = [&](bool chosen, int32_t which) {
		if (chosen)
			style_chosen(c, depth, surface);
		else if (static_cast<int32_t>(field(0x35f4)) == which)
			style_lit(c, depth, surface);
		else
			style_black(c, depth, surface);
	};
	text_clear(c);
	style_black(c, depth, surface);
	text_add(c, self + 0xc10);
	at(field(0xff98) - 0x32, field(0xff9c) + 2);
	at(field(0xffb8) - 0x32, field(0xffbc) + 2);
	text_clear(c);
	tab(by_city(), 0);
	text_add(c, self + 0xd14);
	in_rect(0xff98);
	tab(theirs_by_city(), 2);
	in_rect(0xffb8);
	text_clear(c);
	style_black(c, depth, surface);
	text_add(c, self + 0xf1c);
	at(field(0xffc0) + 2, field(0xffbc) + 2);
	at(field(0xffa0) + 2, field(0xff9c) + 2);
	text_clear(c);
	tab(!by_city(), 1);
	text_add(c, self + 0xe18);
	in_rect(0xffa8);
	tab(!theirs_by_city(), 3);
	direct_at<military_draw_text_in>(c, depth, surface, font, temp, self + 0xffc8);
	set_style(c, depth, surface, call_at(c, depth, civ3_color_from_rgb, {0, 0, 0}));
}

void military_advisor_draw_titles(rc::Cpu& c, uint32_t self) {
	// The title's rectangle, where the original's frame has it.
	constexpr uint32_t depth = 0x28;
	const uint32_t rect = c.esp - 0x10;
	const uint32_t surface = self + Form::surface_at;
	method_at(c, depth, civ3_surface_set_font, surface, {get_font(c, depth, 0x18), 0, 0, 0});
	style_black(c, depth, surface);
	text_clear(c);
	text_add(c, self + 0x1f5c);
	rc::wr32(c.mem, rect, 0xf7);
	rc::wr32(c.mem, rect + 4, 0x15);
	rc::wr32(c.mem, rect + 8, 0x309);
	rc::wr32(c.mem, rect + 0xc, 0x2f);
	call_at(c, depth, civ3_text_spread, {temp, 0x104, 0x20, 2});
	const uint32_t width = method_at(c, depth, civ3_surface_width, globals::advisor_background);
	method_at(c, depth, civ3_surface_copy_same_area, globals::advisor_background, {self ? surface : 0, 0, 0x15, width, 0x2f - 0x15});
	method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {temp, rect, text_length(c, temp)});
	uint32_t font = get_font(c, depth, 0x10);
	text_clear(c);
	text_of_player(c, depth, self, me(c));
	draw_text_rect(c, depth, surface, font, self + 0xffd8);
	get_font(c, depth, 0x10);
	style_black(c, depth, surface);
	text_clear(c);
	if (rc::rd8(c.mem, self + 0x35f0)) style_lit(c, depth, surface);
	font = get_font(c, depth, 0x10);
	text_clear(c);
	const int32_t shown = static_cast<int32_t>(rc::rd32(c.mem, self + 0x35c4));
	if (shown <= 0) {
		text_add(c, self + 0x1020);
		draw_text_rect(c, depth, surface, font, self + 0xffe8);
	} else {
		text_of_player(c, depth, self, shown);
		draw_text_rect(c, depth, surface, font, self + 0xffe8);
		text_clear(c);
		const uint32_t small = get_font(c, depth, 0xc);
		const bool war = player(c, me(c)).at_war()[u32(shown)] != 0;
		if (war)
			style_red(c, depth, surface);
		else
			style_green(c, depth, surface);
		text_add(c, self + (war ? 0xa08 : 0xb0c));
		draw_text_at(c, depth, surface, small, 0x356, 0x12a);
		text_clear(c);
	}
	style_black(c, depth, surface);
}

void military_advisor_draw_leaders(rc::Cpu& c, uint32_t self) {
	// The palette and the name's rectangle, where the original's frame has
	// them.
	constexpr uint32_t depth = 0x328;
	const uint32_t palette = c.esp - 0x300, rect = c.esp - 0x310;
	const uint32_t surface = self + Form::surface_at;
	const uint32_t font = get_font(c, depth, 0xe);
	text_clear(c);
	text_add(c, self + 0x2060);
	draw_text_at(c, depth, surface, font, 0x268, 0x72);
	Field<uint32_t> leader(c.mem, self + 0x5f0);
	Field<int32_t> count(c.mem, self + 0x5f4);
	const auto leading = [&](uint32_t u) {
		return static_cast<uint8_t>(method_at(c, depth, civ3_unit_is_leader, u)) && Unit(c, u).owner() == me(c);
	};
	int32_t n = 0;
	if (leader.get() && leading(leader.get())) {
		n = count.get();
	} else {
		count = 0;
		leader = 0;
		const IdList units = the_unit_list(c);
		for (int32_t id = 0; id <= units.last(); ++id) {
			const uint32_t u = units.object(id);
			if (!u || !leading(u)) continue;
			if (!leader.get()) leader = u;
			++n;
		}
		count = n;
	}
	const int32_t room = static_cast<int32_t>(rc::rd32(c.mem, self + 0x10020)) - static_cast<int32_t>(rc::rd32(c.mem, self + 0x10018));
	if (n > 1 && n * 0x20 > room) call_at(c, depth, civ3_clamp_int, {u32((room - 0x20) / (n - 1)), 1, 0x20});
	if (!leader.get()) return;
	const Unit u(c, leader.get());
	if (u.owner() != me(c)) return;
	const uint32_t icon = unit_icon(c, depth, u.type(), u.owner());
	give_owner_palette(c, depth, me(c), icon, palette);
	if (icon) method_at(c, depth, civ3_sprite_draw, icon, {surface, 0x290, 0x91, 0});
	method_at(c, depth, civ3_surface_set_font, surface, {get_font(c, depth, 0xc), 0, 0, 0});
	text_clear(c);
	uint32_t name = u.addr + 0x74;
	if (!rc::rd8(c.mem, name)) name = rc::rd32(c.mem, globals::scenario_unit_types) + u32(u.type()) * 0x138 + 8;
	text_add(c, name);
	rc::wr32(c.mem, rect, 0x24b);
	rc::wr32(c.mem, rect + 4, 0xba);
	rc::wr32(c.mem, rect + 8, 0x2f1);
	rc::wr32(c.mem, rect + 0xc, 0xce);
	method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {temp, rect, text_length(c, temp)});
}

void military_advisor_scrolled(rc::Cpu& c, uint32_t self, int32_t id) {
	// The last bar is its window's business.
	if (id == 0x17) {
		call_virtual(c, rc::rd32(c.mem, self + 0x130), 0xd4, {0});
		return;
	}
	const auto up = [&](uint32_t at) { rc::wr32(c.mem, self + at, rc::rd32(c.mem, self + at) + 1); };
	const auto down = [&](uint32_t at) {
		if (static_cast<int32_t>(rc::rd32(c.mem, self + at)) > 0) rc::wr32(c.mem, self + at, rc::rd32(c.mem, self + at) - 1);
	};
	const bool mine = rc::rd8(c.mem, self + 0x35f2) != 0, theirs = rc::rd8(c.mem, self + 0x35f3) != 0;
	if (id < 0x18) {
		const uint32_t row = 4 * u32(id / 6);
		switch (id % 4) {
		case 0: up((mine ? 0x3cd8 : 0x3d08) + row); break;
		case 1: up((theirs ? 0x3cf0 : 0x3d20) + row); break;
		case 2: down((mine ? 0x3cd8 : 0x3d08) + row); break;
		case 3: down((theirs ? 0x3cf0 : 0x3d20) + row); break;
		default: break;
		}
	} else {
		switch (id) {
		case 0x18: down(mine ? 0x35d8 : 0x35c8); break;
		case 0x19: up(mine ? 0x35d8 : 0x35c8); break;
		case 0x1a: down(theirs ? 0x35dc : 0x35cc); break;
		case 0x1b: up(theirs ? 0x35dc : 0x35cc); break;
		default: break;
		}
	}
	call_virtual(c, self, Window::refresh_slot);
}

void military_advisor_draw_map(rc::Cpu& c, uint32_t self, bool redraw, int32_t x, int32_t y) {
	// The rectangle and the tile's place on the map, where the original's
	// frame has them.
	constexpr uint32_t depth = 0x2c;
	const uint32_t rect = c.esp - 0x10, map_x = c.esp - 0x14, map_y = c.esp - 0x18;
	const uint32_t map = rc::rd32(c.mem, self + 0x3600), surface = self + Form::surface_at;
	const auto at = [&](uint32_t o) { return static_cast<int32_t>(rc::rd32(c.mem, map + o)); };
	int32_t left = 0x50, top = 0x5a;
	const int32_t fit = at(0x84c);
	if (fit > 1)
		top = (at(0x854) - at(0xb14)) / 2 + 0x5a;
	else if (fit < 1)
		left = (at(0x850) - at(0xb10)) / 2 + 0x50;
	const uint32_t l = u32(left), t = u32(top);
	const auto w = [&] { return u32(at(0xb10)); };
	const auto h = [&] { return u32(at(0xb14)); };
	rc::wr32(c.mem, rect, l);
	rc::wr32(c.mem, rect + 4, t);
	rc::wr32(c.mem, rect + 8, w() + l);
	rc::wr32(c.mem, rect + 0xc, h() + t);
	const uint32_t image = rc::rd32(c.mem, surface + 4);
	const uint32_t back = image ? virtual_at(c, depth, image, 0xc0) : 0xff;
	method_at(c, depth, civ3_window_fill_rect, self, {l, t, w(), h(), back});
	method_at(c, depth, civ3_surface_copy_area, map + 0x858, {surface, 0, 0, l, t, w(), h()});
	if (x >= 0 || y >= 0) {
		call_at(c, depth, civ3_map_minimap_place, {u32(x), u32(y), map_x, map_y, w(), h()});
		const uint32_t gl = globals::opengl_renderer;
		method_at(c, depth, civ3_opengl_set_opacity, gl, {0xc0});
		method_at(c, depth, civ3_opengl_set_line_width, gl, {1});
		// RGB555's: the original asks jgl's IsRGB565 (slot 0xb4), which
		// answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
		method_at(c, depth, civ3_opengl_set_color, gl, {0x800003ffu});
		const uint32_t across = rc::rd32(c.mem, map_y) + t;
		method_at(c, depth, civ3_opengl_draw_line, gl, {l, across, w() + l, across});
		const uint32_t along = rc::rd32(c.mem, map_x) + l;
		method_at(c, depth, civ3_opengl_draw_line, gl, {along, t, along, h() + t});
	}
	if (redraw) method_at(c, depth, civ3_window_redraw_rect, self, {rect, 0});
}

void military_advisor_draw_city_row(rc::Cpu& c, uint32_t self, City city, int32_t row, bool, uint32_t) {
	// What city_draw_units and city_order_turns are given, and the palette,
	// where the original's frame has them.
	constexpr uint32_t depth = 0x38c;
	const uint32_t base = c.esp - depth;
	const uint32_t more_at = base + 0x1c, drawn_at = base + 0x2c, order_at = base + 0x34, palette = base + 0x8c;
	const uint32_t surface = self + Form::surface_at;
	const uint32_t k = u32(row);
	const uint32_t font12 = get_font(c, depth, 0xc);
	get_font(c, depth, 0x14);
	const uint32_t font8 = get_font(c, depth, 8);
	rc::wr32(c.mem, more_at, 0);
	method_at(c, depth, civ3_surface_set_font, surface, {get_font(c, depth, 0xc), 0, 0, 0});
	const auto owner = [&] { return static_cast<int32_t>(rc::rd8(c.mem, city.addr + 0x28)); };
	const auto mine = [&] { return owner() == me(c); };
	const int32_t scroll = static_cast<int32_t>(rc::rd32(c.mem, self + (mine() ? 0x3cd8 : 0x3cf0) + k * 4));
	const uint32_t panel = self + k * 16;
	const uint32_t name_rect = panel + (mine() ? 0xfdb8 : 0xfed8), rest = panel + (mine() ? 0xfe18 : 0xff38);
	text_clear(c);
	style_black(c, depth, surface);
	text_add(c, city.addr + 0x1e0);
	fit_text(c, depth, surface);
	const auto rect = [&](uint32_t at, uint32_t o) { return static_cast<int32_t>(rc::rd32(c.mem, at + o)); };
	const int32_t name_y = (rect(name_rect, 0xc) - rect(name_rect, 4)) / 2 + rect(name_rect, 4) - 3;
	draw_text_at(c, depth, surface, font12, u32(rect(name_rect, 0) + 0xa), u32(name_y));
	text_clear(c);
	style_gold(c, depth, surface);
	// The original's third argument picks another drawing, 0x00573b20, by its
	// only call (0x00572561, under the test at 0x0057254e). Its only caller
	// (the call at 0x00572293) always pushes 1, so that code never runs and
	// is dropped (areas.toml). The same caller shows only rows that pass
	// `seen`, so the original's byte that `more` stands for (frame +0x13) is
	// always set before it is read.
	bool more = scroll > 0;
	const auto seen = [&] { return mine() || debug_bit(c, depth, 8) || (player(c, me(c)).contact()[u32(owner())] & Player::military_map); };
	if (seen())
		more = direct_at<city_draw_units>(c, depth, city, surface, UiRect(c, rest), scroll, gaddr<int32_t>(drawn_at), 1, gaddr<int32_t>(more_at));
	const auto sees_orders = [&] {
		return mine() || static_cast<uint8_t>(method_at(c, depth, civ3_game_has_debug_bit, globals::game, {8})) ||
		       (player(c, me(c)).contact()[u32(owner())] & Player::military_map);
	};
	bool over = false;
	if (sees_orders() && rc::rd32(c.mem, city.addr + 0x50) == 2) {
		// The unit it builds, its picture at the row's end and the turns left
		// by its side; where what city_draw_units drew leaves no room, a line
		// more to scroll.
		const uint32_t type = rc::rd32(c.mem, city.addr + 0x4c);
		rc::wr32(c.mem, order_at, type);
		rc::wr32(c.mem, order_at + 4, 2);
		const int32_t y = rect(rest, 4) + 5;
		const uint32_t icon = unit_icon(c, depth, static_cast<int32_t>(type), owner());
		const int32_t right = rect(rest, 8);
		if (static_cast<int32_t>(rc::rd32(c.mem, drawn_at)) + 0x20 > right - rect(rest, 0)) {
			rc::wr32(c.mem, more_at, rc::rd32(c.mem, more_at) + 1);
			over = true;
		} else {
			give_owner_palette(c, depth, owner(), icon, palette);
			if (icon) method_at(c, depth, civ3_sprite_draw, icon, {surface, u32(right - 0x20), u32(y), 0});
			text_clear(c);
			text_add_number(c, static_cast<int32_t>(method_at(c, depth, civ3_city_order_turns, city.addr, {order_at, 1})));
			text_add(c, globals::str_space);
			text_add(c, self + 0x132c);
			style_gold(c, depth, surface);
			draw_text_at(c, depth, surface, font8, u32(rect(rest, 8) - 0x20), u32(rect(rest, 4)));
		}
	}
	const uint32_t bar = self + (mine() ? 0x150e4 : 0x1c764) + k * 0x13c0;
	const uint32_t range_at = self + (mine() ? 0x28cf4 : 0x28d0c) + k * 4;
	if (over || more) {
		method_at(c, depth, civ3_scroll_bar_set_range, bar, {0, rc::rd32(c.mem, more_at)});
		rc::wr32(c.mem, range_at, rc::rd32(c.mem, more_at));
		method_at(c, depth, civ3_scroll_bar_set_position, bar, {u32(scroll)});
		if (!method_at(c, depth, civ3_window_shown, bar)) virtual_at(c, depth, bar, 4, {0});
	} else {
		virtual_at(c, depth, bar, 8);
		rc::wr32(c.mem, range_at, 0);
	}
}

void military_advisor_draw_cities(rc::Cpu& c, uint32_t self, int32_t p) {
	constexpr uint32_t depth = 0x1c;
	const int32_t first = static_cast<int32_t>(rc::rd32(c.mem, self + (p == me(c) ? 0x35d8 : 0x35dc)));
	const IdList cities = the_city_list(c);
	int32_t row = 0;
	bool stopped = false;
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const uint32_t city = cities.object(id);
		if (!city || rc::rd8(c.mem, city + 0x28) != p) continue;
		if (p != me(c) && !debug_bit(c, depth, 8) && !(player(c, me(c)).contact()[u32(p)] & Player::military_map)) continue;
		if (row < first) {
			++row;
			continue;
		}
		if (row >= first + 6) {
			stopped = true;
			break;
		}
		direct_at<military_advisor_draw_city_row>(c, depth, self, City(c, city), row - first, true, 0u);
		++row;
	}
	const int32_t total = stopped ? player(c, p).city_count().get() : row;
	rc::wr32(c.mem, self + (p == me(c) ? 0x35e0 : 0x35e4), u32(total));
}

} // namespace civ3::ui

CIV3_ADAPTER(military_advisor_draw_maintenance, civ3::ui::military_advisor_draw_maintenance);
CIV3_ADAPTER(military_advisor_draw_tabs, civ3::ui::military_advisor_draw_tabs);
CIV3_ADAPTER(military_advisor_draw_titles, civ3::ui::military_advisor_draw_titles);
CIV3_ADAPTER(military_advisor_draw_leaders, civ3::ui::military_advisor_draw_leaders);
CIV3_ADAPTER(military_advisor_scrolled, civ3::ui::military_advisor_scrolled);
CIV3_ADAPTER(military_advisor_draw_map, civ3::ui::military_advisor_draw_map);
CIV3_ADAPTER(military_advisor_draw_city_row, civ3::ui::military_advisor_draw_city_row);
CIV3_ADAPTER(military_advisor_draw_cities, civ3::ui::military_advisor_draw_cities);

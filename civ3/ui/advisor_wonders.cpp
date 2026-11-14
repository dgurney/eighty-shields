// The wonders screen and the wonder splash (civ3/include/civ3/ui/advisor_wonders.h).

#include "civ3/ui/advisor_wonders.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/scroll_bar.h"

CIV3_HAND_WRITTEN(building_civilopedia_kind);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(civilopedia_show_entry);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(form_fill_area);
CIV3_HAND_WRITTEN(improvement_art_path);
CIV3_HAND_WRITTEN(opengl_draw_line);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(player_civ_color);
CIV3_HAND_WRITTEN(player_has_wonder);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_direct);
CIV3_HAND_WRITTEN(sprite_draw_scaled);
CIV3_HAND_WRITTEN(sprite_draw_tinted);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_centered_in);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_spread);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_dismiss);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(text_reader_construct);
CIV3_HAND_WRITTEN(text_reader_init);
CIV3_HAND_WRITTEN(text_reader_open);
CIV3_HAND_WRITTEN(text_reader_read_line);
CIV3_HAND_WRITTEN(text_reader_close);
CIV3_HAND_WRITTEN(text_reader_base_destruct);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(button_set_tooltip);
CIV3_HAND_WRITTEN(wonders_screen_set_up);
CIV3_HAND_WRITTEN(scenario_resolve);
CIV3_HAND_WRITTEN(wonders_screen_show);

namespace civ3::ui {

namespace {

// The screen's fields past its form. The labels are its lines of labels.txt
// [guess: by what follows each].
struct Screen {
	static constexpr uint32_t background = 0x574, row_back = 0x5a0, row_front = 0x5cc, scroll = 0x5f8;
	static constexpr uint32_t boxes = 0x19b8;
	static constexpr uint32_t title = 0x1a18, owner_label = 0x1b1c, year_label = 0x1c20, city_label = 0x1d24;
	static constexpr uint32_t builder_label = 0x1e28;
	static constexpr uint32_t top = 0x1f2c, count = 0x1f30, shown = 0x1f34, kept_key = 0x1f4c, hand = 0x1f50;
};

// The splash's.
struct Splash {
	static constexpr uint32_t background = 0x574, picture = 0x578, text = 0x600, building = 0x700, done = 0x708;
	static constexpr uint32_t fade = 0x70c, box = 0x1b5c;
};

// The game's preference for the hand cursor over what the Civilopedia has a
// page of [guess], and the arrow.
constexpr uint32_t hand_preference = 0x80000;
constexpr uint32_t arrow_cursor = 0x7f00;

constexpr uint32_t black = 0x80000000;

// The building's name in its record, and the years its city built them in.
constexpr uint32_t building_name = 0x44, city_built = 0xc4, city_name = 0x1e0;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t i32(rc::Cpu& c, uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); }

uint32_t jgl_mode(rc::Cpu& c) { return call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4); }

uint32_t building_of(rc::Cpu& c, int32_t b) { return rc::rd32(c.mem, globals::scenario_buildings) + 0x110 * u32(b); }

uint32_t temp_length(rc::Cpu& c) { return static_cast<uint32_t>(std::strlen(ptr(c, globals::temp_str))); }

void append(rc::Cpu& c, uint32_t text) { copy_str(c, globals::temp_str + temp_length(c), text); }

// The last first page: two rows across, six to a page.
int32_t last_page(int32_t count) { return (count - 7) / 2 + 1; }

// The first of the page's boxes that holds a place, or -1.
int32_t row_at(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	for (uint32_t k = 0; k < 6; ++k) {
		const uint32_t box = self + Screen::boxes + 0x10 * k;
		if (x >= i32(c, box) && x <= i32(c, box + 8) && y <= i32(c, box + 0xc) && y >= i32(c, box + 4))
			return static_cast<int32_t>(k);
	}
	return -1;
}

void close_screen(rc::Cpu& c, uint32_t self) {
	call_virtual(c, self, Window::end_modal);
	call_virtual(c, self, Window::close);
	call_method(c, civ3_form_reset, self);
}

void set_font(rc::Cpu& c, uint32_t surface, uint32_t font) {
	call_method(c, civ3_surface_set_font, surface, {font, 0, 0, 0});
}

void set_style(rc::Cpu& c, uint32_t surface, uint32_t color) {
	call_method(c, civ3_surface_set_style0, surface, {color, u32(-1), 2, 2});
}

} // namespace

bool player_building_wonder(rc::Cpu& c, Player p, int32_t building) {
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const uint32_t at = cities.object(id);
		if (!at) continue;
		const City city(c, at);
		if (city.owner() == u32(p.id()) && city.order().type() == 1 && city.order().id() == building) return true;
	}
	return false;
}

void wonder_splash_draw(rc::Cpu& c, Form self) {
	const uint32_t f = self.addr, surface = f + Form::surface_at;
	const uint32_t jgl_surface = rc::rd32(c.mem, surface + 4);
	call_method(c, civ3_form_clear, f, {jgl_surface ? call_virtual(c, jgl_surface, 0xc0) : 0xff});
	call_method(c, civ3_sprite_draw, rc::rd32(c.mem, f + Splash::background), {surface, 0, 0, 0});
	jgl_mode(c);
	call_method(c, civ3_form_fill_area, f, {f + Splash::box, black});
	const uint32_t left = rc::rd32(c.mem, f + Splash::box), top = rc::rd32(c.mem, f + Splash::box + 4);
	if (Field<float>(c.mem, f + Splash::fade).get() == 1.0f)
		call_method(c, civ3_sprite_draw_direct, rc::rd32(c.mem, f + Splash::picture), {surface, left, top, 0});
	else
		call_method(c, civ3_sprite_draw_tinted, rc::rd32(c.mem, f + Splash::picture),
		            {surface, left, top, rc::rd32(c.mem, f + Splash::fade), 0, 0});
	rc::fcom(c, static_cast<double>(Field<float>(c.mem, f + Splash::fade).get()), 1.0);
	if (Field<float>(c.mem, f + Splash::fade).get() >= 1.0f) {
		rc::wr32(c.mem, f + Splash::fade, 0x3f800000);
		rc::wr8(c.mem, f + Splash::done, 1);
	}
	set_font(c, surface, call(c, civ3_font_get, {0x10, 0, 0}));
	jgl_mode(c);
	set_style(c, surface, black);
	call_method(c, civ3_surface_draw_wrapped_at, surface, {f + Splash::text, 0x133, 0x21f, 0x154});
	rc::wr8(c.mem, globals::temp_str, 0);
	set_font(c, surface, call(c, civ3_font_get, {0x18, 0, 0}));
	append(c, building_of(c, i32(c, f + Splash::building)) + building_name);
	// From white as it starts to black as it has faded in.
	uint32_t level = 0;
	if (!rc::rd8(c.mem, f + Splash::done)) {
		const double fade = static_cast<double>(Field<float>(c.mem, f + Splash::fade).get());
		level = static_cast<uint32_t>(rc::fist_trunc<int64_t>(c, 255.0 - fade * 255.0)) & 0xff;
	}
	const uint32_t five = level >> 3;
	const uint32_t color = jgl_mode(c) == 1 ? black | five << 11 | level >> 2 << 5 | five : black | five << 10 | five << 5 | five;
	set_style(c, surface, color);
	call_method(c, civ3_surface_draw_text_centered, surface, {globals::temp_str, 0x14e, 0x1bc, 0x161, temp_length(c)});
}

void wonders_screen_draw(rc::Cpu& c, Form self) {
	// The title's box, whose address the drawing is passed, where the
	// original's frame has it.
	constexpr uint32_t depth = 0x10;
	const uint32_t f = self.addr, surface = f + Form::surface_at, box = c.esp - depth;
	method_at(c, depth, civ3_opengl_init, globals::opengl_renderer, {surface});
	method_at(c, depth, civ3_sprite_draw, f + Screen::background, {surface, 0, 0, 0});
	const uint32_t font = call_at(c, depth, civ3_font_get, {0x18, 0, 0});
	method_at(c, depth, civ3_surface_set_font, surface, {font, 0, 0, 0});
	virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4);
	method_at(c, depth, civ3_surface_set_style0, surface, {black, u32(-1), 2, 2});
	rc::wr8(c.mem, globals::temp_str, 0);
	append(c, f + Screen::title);
	call_at(c, depth, civ3_text_spread, {globals::temp_str, 0x104, 0x20, 2});
	rc::wr32(c.mem, box, 0xf7);
	rc::wr32(c.mem, box + 4, 0x15);
	rc::wr32(c.mem, box + 8, 0x309);
	rc::wr32(c.mem, box + 0xc, 0x2f);
	method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {globals::temp_str, box, temp_length(c)});
	direct_at<wonders_screen_fill>(c, depth, self);
	const int32_t count = i32(c, f + Screen::count);
	const uint32_t bar = f + Screen::scroll;
	if (count > 6) {
		direct_at<scroll_bar_set_range>(c, depth, ScrollBar(c, bar), 0, last_page(count));
		direct_at<scroll_bar_set_position>(c, depth, ScrollBar(c, bar), i32(c, f + Screen::top));
		virtual_at(c, depth, bar, Window::open, {0});
	} else {
		virtual_at(c, depth, bar, Window::close);
	}
}

void wonders_screen_fill(rc::Cpu& c, Form self) {
	const uint32_t f = self.addr;
	rc::wr32(c.mem, f + Screen::count, 0);
	for (uint32_t k = 0; k < 6; ++k) rc::wr32(c.mem, f + Screen::shown + 4 * k, u32(-1));
	uint32_t shown = 0;
	const auto row = [&](int32_t p, int32_t b, uint32_t building_it) {
		const int32_t top = i32(c, f + Screen::top), count = i32(c, f + Screen::count);
		if (count >= top + top && count < top + top + 6) {
			direct<wonders_screen_draw_row>(c, self, p, b, building_it);
			rc::wr32(c.mem, f + Screen::shown + 4 * shown++, u32(b));
		}
		rc::wr32(c.mem, f + Screen::count, rc::rd32(c.mem, f + Screen::count) + 1);
	};
	for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count).get(); ++b) {
		if (!(biq::Building(c, building_of(c, b)).characteristics() & biq::Building::wonder)) continue;
		for (int32_t p = 0; p < 32; ++p) {
			const Player who = player(c, u32(p));
			if (!(the_game(c).player_bits() & (1u << (who.id() & 31)))) continue;
			if (static_cast<uint8_t>(call_method(c, civ3_player_has_wonder, who.addr, {u32(b)}))) row(p, b, 0);
			if (!direct<player_building_wonder>(c, who, b)) continue;
			const int32_t me = i32(c, globals::screen_player);
			if (me == p || (player(c, u32(me)).contact()[u32(p)] & 1)) row(p, b, 1);
		}
	}
}

void wonders_screen_draw_row(rc::Cpu& c, Form self, int32_t player_id, int32_t building, uint32_t building_it) {
	// The picture's surface and sprite, and the box of the player's colour,
	// whose addresses the calls are passed, where the original's frame has
	// them; the calls go below them.
	constexpr uint32_t depth = 0x350;
	const uint32_t f = self.addr, surface = f + Form::surface_at;
	const uint32_t picture = c.esp - 0x2c4, sprite = c.esp - 0x340, box = c.esp - depth;
	const int32_t count = i32(c, f + Screen::count);
	const int32_t y = 202 * (count / 2 - i32(c, f + Screen::top));
	const int32_t x = count % 2 ? 0x192 : 0;
	const auto draw = [&](uint32_t what, int32_t at_x, int32_t at_y) {
		method_at(c, depth, civ3_sprite_draw, what, {surface, u32(at_x), u32(at_y), 0});
	};
	const auto draw_line = [&](int32_t x0, int32_t y0, int32_t x1, int32_t y1) {
		method_at(c, depth, civ3_opengl_draw_line, globals::opengl_renderer, {u32(x0), u32(y0), u32(x1), u32(y1)});
	};
	const auto font_of = [&](uint32_t size, uint32_t bold) { return call_at(c, depth, civ3_font_get, {size, bold, 0}); };
	method_at(c, depth, civ3_surface_construct, picture);
	method_at(c, depth, civ3_sprite_construct, sprite);
	rc::wr32(c.mem, box, u32(x + 0x7c));
	rc::wr32(c.mem, box + 4, u32(y + 0x6f));
	rc::wr32(c.mem, box + 8, u32(x + 0x7c + 0x14e));
	rc::wr32(c.mem, box + 0xc, u32(y + 0x6f + 0xa9));
	draw(f + Screen::row_back, x + 0x68, y + 0x64);
	const Player who = player(c, u32(player_id));
	const uint32_t color = method_at(c, depth, civ3_player_civ_color, who.addr);
	if (const uint32_t jgl_surface = rc::rd32(c.mem, surface + 4)) virtual_at(c, depth, jgl_surface, 0x48, {box, color, 0x32});
	draw(f + Screen::row_front, x + 0x68, y + 0x64);
	// The player's civilization's head, by its era.
	method_at(c, depth, civ3_sprite_draw_scaled, globals::leader_pictures + 0x84 * (u32(who.era()) + 4 * u32(who.race())),
	          {surface, u32(x + 0x18a), u32(y + 0x75), 1, 1, 2, 0});
	const uint32_t art = rc::rd32(c.mem, globals::improvement_art) + (u32(building) << 6);
	const uint32_t art_name = method_at(c, depth, civ3_improvement_art_path, art, {u32(player_id), 1});
	const uint32_t path =
	    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(art_name), true).addr;
	const int32_t art_x = x + 0x83, art_y = y + 0x94;
	if (!method_at(c, depth, civ3_pcx_read, picture, {path, 0, 0, 0x100, 2})) {
		method_at(c, depth, civ3_sprite_from_surface, sprite, {picture, 0, 0, 0x80, 0x80, 1, 1});
		draw(sprite, art_x, art_y);
		method_at(c, depth, civ3_surface_release, picture);
	}
	method_at(c, depth, civ3_opengl_set_opacity, globals::opengl_renderer, {0xff});
	virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4);
	method_at(c, depth, civ3_opengl_set_color, globals::opengl_renderer, {black});
	method_at(c, depth, civ3_opengl_set_line_width, globals::opengl_renderer, {1});
	draw_line(art_x - 1, art_y, art_x + 0x81, art_y);
	draw_line(art_x, art_y, art_x, art_y + 0x80);
	draw_line(art_x - 1, art_y + 0x80, art_x + 0x7f, art_y + 0x80);
	draw_line(art_x + 0x80, art_y, art_x + 0x80, art_y + 0x80);
	virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4);
	method_at(c, depth, civ3_surface_set_style0, surface, {black, u32(-1), 2, 2});
	const uint32_t big = font_of(0x10, 1);
	rc::wr8(c.mem, globals::temp_str, 0);
	append(c, building_of(c, building) + building_name);
	method_at(c, depth, civ3_surface_draw_text_centered_in, surface,
	          {big, globals::temp_str, u32(x + 0x68), u32(y + 0x7c), 0x172, temp_length(c)});
	const int32_t text_x = x + 0x118;
	int32_t text_y = y + 0xba;
	rc::wr8(c.mem, globals::temp_str, 0);
	// The player's city that builds or has it. Without one, the last slot's
	// city, whoever's, as the original's register holds it on leaving its walk.
	// The list is never empty here: the fill draws a row only for a city it
	// found. The original then keeps the player in that register.
	const IdList list = the_city_list(c);
	uint32_t at = 0;
	for (int32_t id = 0; id <= list.last(); ++id) {
		at = list.object(id);
		if (!at) continue;
		const City city(c, at);
		if (city.owner() != u32(player_id)) continue;
		if (city.order().type() == 1 && city.order().id() == building) break;
		if (direct_at<cities::has_improvement>(c, depth, city, building, true)) break;
	}
	const City city(c, at);
	const uint32_t small = font_of(0xc, 0);
	if (direct_at<cities::has_improvement>(c, depth, city, building, true)) {
		append(c, f + Screen::owner_label);
		append(c, globals::str_space);
		append(c, method_at(c, depth, civ3_player_civ_noun, who.addr));
		method_at(c, depth, civ3_surface_draw_text_at, surface, {small, globals::temp_str, u32(text_x), u32(text_y), temp_length(c)});
	}
	text_y += 0x19;
	rc::wr8(c.mem, globals::temp_str, 0);
	if (!static_cast<uint8_t>(building_it)) {
		// The year it was built in, and BC or AD.
		append(c, f + Screen::year_label);
		append(c, globals::str_space);
		const int32_t year = i32(c, rc::rd32(c.mem, at + city_built) + 12 * u32(building));
		crt::write_decimal(c, globals::temp_str + temp_length(c), year < 0 ? static_cast<int32_t>(0u - u32(year)) : year);
		append(c, globals::str_space);
		append(c, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
		                    {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + (year < 0 ? 0x4a8 : 0x4ac))}));
		method_at(c, depth, civ3_surface_set_font, surface, {small, 0, 0, 0});
		method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {globals::temp_str, u32(text_x), u32(text_y), 0xae});
	} else {
		append(c, f + Screen::builder_label);
		append(c, globals::str_space);
		append(c, method_at(c, depth, civ3_player_civ_noun, player(c, city.owner()).addr));
		method_at(c, depth, civ3_surface_set_font, surface, {small, 0, 0, 0});
		method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {globals::temp_str, u32(text_x), u32(text_y - 0x19), 0xae});
	}
	text_y += 0x19;
	rc::wr8(c.mem, globals::temp_str, 0);
	append(c, f + Screen::city_label);
	append(c, globals::str_space);
	append(c, at + city_name);
	method_at(c, depth, civ3_surface_draw_text_at, surface, {small, globals::temp_str, u32(text_x), u32(text_y), temp_length(c)});
	rc::wr32(c.mem, sprite, globals::sprite_vtable);
	method_at(c, depth, civ3_sprite_release, sprite);
	method_at(c, depth, civ3_surface_destruct, picture);
}

int32_t wonders_screen_key(rc::Cpu& c, Form self, uint32_t, int32_t key) {
	if (key == 0x1b || key == 0xd) close_screen(c, self.addr);
	// F1 to F12.
	if (u32(key - 0x70) <= 0xb && key != 0x76) {
		close_screen(c, self.addr);
		rc::wr32(c.mem, self.addr + Screen::kept_key, u32(key));
	}
	return 1;
}

void wonders_screen_click(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const int32_t k = row_at(c, self.addr, x, y);
	if (k < 0) return;
	const int32_t b = i32(c, self.addr + Screen::shown + 4 * u32(k));
	if (b <= 0) return;
	const uint32_t kind = call(c, civ3_building_civilopedia_kind, {u32(b)});
	const uint32_t entry = call_method(c, civ3_civilopedia_link, globals::civilopedia, {u32(b), kind});
	call_method(c, civ3_civilopedia_show_entry, globals::civilopedia, {entry, 1});
}

void wonders_screen_scrolled(rc::Cpu& c, Form self, uint32_t, int32_t position) {
	rc::wr32(c.mem, self.addr + Screen::top, u32(position));
	call_virtual(c, self.addr, Window::refresh);
}

void wonders_screen_button(rc::Cpu& c, Form self, int32_t id) {
	if (id == 4) close_screen(c, self.addr);
}

void wonders_screen_wheel(rc::Cpu& c, Form self, int32_t delta, uint32_t, uint32_t) {
	const uint32_t f = self.addr;
	const int32_t top = i32(c, f + Screen::top);
	if (delta > 0) {
		if (top <= 0) return;
		rc::wr32(c.mem, f + Screen::top, u32(top - 1));
	} else {
		if (top >= last_page(i32(c, f + Screen::count))) return;
		rc::wr32(c.mem, f + Screen::top, u32(top + 1));
	}
	call_virtual(c, f, Window::refresh);
}

void wonders_screen_mouse_move(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	const uint32_t f = self.addr;
	const int32_t k = row_at(c, f, x, y);
	if (k >= 0 && i32(c, f + Screen::shown + 4 * u32(k)) > 0) {
		if (!(the_game(c).preferences() & hand_preference) || rc::rd8(c.mem, f + Screen::hand)) return;
		call_method(c, civ3_window_set_cursor_image, f,
		            {globals::city_cursor, rc::rd32(c.mem, globals::city_cursor_x), rc::rd32(c.mem, globals::city_cursor_y)});
		rc::wr8(c.mem, f + Screen::hand, 1);
	} else if (rc::rd8(c.mem, f + Screen::hand)) {
		call_method(c, civ3_window_set_cursor, f, {arrow_cursor});
		rc::wr8(c.mem, f + Screen::hand, 0);
	}
}

// Its form, three sprites (0x574, 0x5a0 and 0x5cc), its scroll bar (0x5f8)
// and its button (0x1f54), and its vtables.
namespace {
constexpr uint32_t wonder_sprites[3] = {0x574, 0x5a0, 0x5cc};
constexpr uint32_t wonder_bar_at = 0x5f8, wonder_button_at = 0x1f54;
} // namespace

// (0x005d0520) Its art (the background, a row's box and the box's
// overlay, each of the scenario's), its window, 1024 by 768 in the
// screen's middle, its five labels (labels.txt's WONDER_WIN), no rows
// shown, its scroll bar made and closed at the top, its six rows' boxes
// (two across, three down) and its button (id 4, the advisors' close
// sprites, "Exit" its tooltip) made and closed. 1.
uint32_t wonders_screen_set_up(rc::Cpu& c, Form self) {
	// The surface and the text reader, where the original's frame has them;
	// the calls go below its frame.
	constexpr uint32_t depth = 0x4ec;
	const uint32_t surface = c.esp - 0x2c4, reader = c.esp - 0x4e0;
	const uint32_t a = self.addr;
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_text_reader_construct, reader);
	const auto resolve = [&](uint32_t name) { return method_at(c, depth, civ3_scenario_resolve, globals::scenario, {name, 1}); };
	const auto art = [&](uint32_t name, uint32_t sprite, uint32_t w, uint32_t h) {
		method_at(c, depth, civ3_pcx_read, surface, {resolve(name), 0, 0, 0x100, 2});
		method_at(c, depth, civ3_sprite_from_surface, a + sprite, {surface, 0, 0, w, h, 1, 1});
	};
	art(globals::str_art_wonders_background, Screen::background, 0x400, 0x300);
	art(globals::str_art_wonders_box, Screen::row_back, 0x172, 200);
	art(globals::str_art_wonders_box_overlay, Screen::row_front, 0x172, 200);
	method_at(c, depth, civ3_surface_release, surface);
	const auto centred = [&](uint32_t global, int32_t size) { return u32((static_cast<int32_t>(rc::rd32(c.mem, global)) - size) / 2); };
	method_at(c, depth, civ3_window_create, a,
	          {centred(globals::screen_width, 0x400), centred(globals::screen_height, 0x300), 0x400, 0x300, 0, 0x20,
	           globals::main_screen, 0, 0});
	for (uint32_t k = 0; k < 5; ++k) rc::wr8(c.mem, a + Screen::title + 0x104 * k, 0);
	method_at(c, depth, civ3_text_reader_init, reader, {0x104});
	if (!method_at(c, depth, civ3_text_reader_open, reader, {resolve(rc::rd32(c.mem, globals::labels_file)), globals::str_wonder_win})) {
		for (uint32_t k = 0; k < 5; ++k) {
			const uint32_t line = method_at(c, depth + 0x8, civ3_text_reader_read_line, reader);
			import_at(c, depth + 4, imports::lstrcpynA, {a + Screen::title + 0x104 * k, line, 0x104});
		}
	}
	method_at(c, depth, civ3_text_reader_close, reader);
	for (uint32_t k = 0; k < 6; ++k) rc::wr32(c.mem, a + Screen::shown + 4 * k, 0xffffffff);
	method_at(c, depth, civ3_scroll_bar_create, a + Screen::scroll, {0x38c, 100, 0x14, 0x25c, a, 0, 0});
	virtual_at(c, depth, a + Screen::scroll, Window::close);
	rc::wr32(c.mem, a + Screen::top, 0);
	for (int32_t k = 0; k < 6; ++k) {
		const int32_t column = k % 2, row = k / 2;
		const uint32_t box = a + Screen::boxes + 0x10 * u32(k);
		rc::wr32(c.mem, box, u32(column ? 0x1fa : 0x68));
		rc::wr32(c.mem, box + 4, u32(row * 0xca + 100));
		rc::wr32(c.mem, box + 8, u32(column ? 0x36c : 0x1da));
		rc::wr32(c.mem, box + 0xc, u32(row * 0xca + 300));
	}
	const uint32_t button = a + wonder_button_at;
	method_at(c, depth, civ3_button_create, button, {0, 4, 0x3b8, 0x2ce, 0x48, 0x30, a, 0});
	for (uint32_t k = 0; k < 3; ++k) rc::wr32(c.mem, button + 0x654 + 4 * k, globals::advisor_close_sprites + 0x2c * k);
	rc::wr8(c.mem, globals::temp_str, 0);
	const uint32_t exit = method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                                {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + 0x6f0)});
	const auto text = reinterpret_cast<const char*>(c.mem + exit);
	std::memcpy(c.mem + globals::temp_str, text, std::strlen(text) + 1);
	method_at(c, depth, civ3_button_set_tooltip, button, {globals::temp_str});
	virtual_at(c, depth, button, Window::close);
	Field<uint32_t>(c.mem, reader) = globals::text_reader_vtable;
	method_at(c, depth, civ3_text_reader_base_destruct, reader);
	method_at(c, depth, civ3_surface_destruct, surface);
	return 1;
}

// (0x005d08a0) The screen shown and run: the right-click menu dismissed in
// a network game, no key kept, the screen set up and opened with its
// button, the popups closed and the screen run; then a key it kept posted
// to the game's window, and forgotten.
void wonders_screen_show(rc::Cpu& c, Form self) {
	constexpr uint32_t depth = 4;
	const uint32_t a = self.addr;
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) && method_at(c, depth, civ3_window_shown, globals::right_click_menu))
		method_at(c, depth, civ3_window_dismiss, globals::right_click_menu);
	rc::wr32(c.mem, a + Screen::kept_key, 0);
	direct_at<wonders_screen_set_up>(c, depth, self);
	direct_at<window_open>(c, depth, Window(c, a), 0u);
	virtual_at(c, depth, a + wonder_button_at, Window::open, {0});
	call_at(c, depth, civ3_close_popups, {0});
	virtual_at(c, depth, a, Window::run, {0, 0, 0});
	if (const uint32_t key = rc::rd32(c.mem, a + Screen::kept_key)) {
		const uint32_t window = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), jgl_object::window);
		import_at(c, depth, imports::PostMessageA, {window, 0x100, key, 0});
		rc::wr32(c.mem, a + Screen::kept_key, 0);
	}
}

Form wonders_screen_construct(rc::Cpu& c, Form self) {
	const uint32_t a = self.addr;
	call_method(c, civ3_form_construct, a);
	for (const uint32_t at : wonder_sprites) construct_sprite(c, a + at);
	construct_scroll_bar(c, a + wonder_bar_at);
	construct_button(c, a + wonder_button_at);
	set_form_vtables(c, a, globals::wonders_screen_vtable, globals::wonders_screen_part_vtable);
	return self;
}
void wonders_screen_destruct(rc::Cpu& c, Form self) {
	const uint32_t a = self.addr;
	set_form_vtables(c, a, globals::wonders_screen_vtable, globals::wonders_screen_part_vtable);
	destruct_button_inline(c, a + wonder_button_at);
	destruct_scroll_bar<true>(c, a + wonder_bar_at);
	for (int k = 2; k >= 0; --k) destruct_sprite(c, a + wonder_sprites[k]);
	call_method(c, civ3_form_destruct, a);
}

uint32_t wonders_screen_delete(rc::Cpu& c, Form self, uint32_t flags) {
	direct<wonders_screen_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self.addr;
}

uint32_t wonders_screen_part_delete(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return wonders_screen_delete(c, Form(c, surface - Form::surface_at), flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(player_building_wonder, civ3::ui::player_building_wonder);
CIV3_ADAPTER(wonder_splash_draw, civ3::ui::wonder_splash_draw);
CIV3_ADAPTER(wonders_screen_draw, civ3::ui::wonders_screen_draw);
CIV3_ADAPTER(wonders_screen_set_up, civ3::ui::wonders_screen_set_up);
CIV3_ADAPTER(wonders_screen_show, civ3::ui::wonders_screen_show);
CIV3_ADAPTER(wonders_screen_fill, civ3::ui::wonders_screen_fill);
CIV3_ADAPTER(wonders_screen_draw_row, civ3::ui::wonders_screen_draw_row);
CIV3_ADAPTER(wonders_screen_key, civ3::ui::wonders_screen_key);
CIV3_ADAPTER(wonders_screen_click, civ3::ui::wonders_screen_click);
CIV3_ADAPTER(wonders_screen_scrolled, civ3::ui::wonders_screen_scrolled);
CIV3_ADAPTER(wonders_screen_button, civ3::ui::wonders_screen_button);
CIV3_ADAPTER(wonders_screen_wheel, civ3::ui::wonders_screen_wheel);
CIV3_ADAPTER(wonders_screen_mouse_move, civ3::ui::wonders_screen_mouse_move);
CIV3_ADAPTER(wonders_screen_construct, civ3::ui::wonders_screen_construct);
CIV3_ADAPTER(wonders_screen_destruct, civ3::ui::wonders_screen_destruct);
CIV3_ADAPTER(wonders_screen_delete, civ3::ui::wonders_screen_delete);
CIV3_ADAPTER(wonders_screen_part_delete, civ3::ui::wonders_screen_part_delete);

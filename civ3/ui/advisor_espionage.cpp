// The espionage screen (civ3/include/civ3/ui/advisor_espionage.h).

#include "civ3/crt/format.h"
#include "civ3/ui/advisor_espionage.h"

#include <charconv>
#include <cstring>

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/espionage.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/espionage.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/scroll_bar.h"

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_release);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_fill);
CIV3_HAND_WRITTEN(surface_get_pixel);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_copy_surface);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_keyed);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at_with_font);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(message_log_add);
CIV3_HAND_WRITTEN(close_popups);
CIV3_HAND_WRITTEN(scroll_bar_defaults_large);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(count_bits);
CIV3_HAND_WRITTEN(espionage_can_run);
CIV3_HAND_WRITTEN(scroll_bar_destruct);
CIV3_HAND_WRITTEN(civilopedia_find_key);
CIV3_HAND_WRITTEN(operator_delete);

namespace civ3::ui {

namespace {

using S = EspionageScreen;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t i32(rc::Cpu& c, uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); }

int32_t screen_w(rc::Cpu& c) { return i32(c, globals::screen_width); }
int32_t screen_h(rc::Cpu& c) { return i32(c, globals::screen_height); }
int32_t me(rc::Cpu& c) { return i32(c, globals::screen_player); }

bool in_game(rc::Cpu& c, int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, u32(p)).id() & 31))) != 0; }

// The screen's corner, centred; its size is the background sprite's.
int32_t left_of(rc::Cpu& c, uint32_t self) { return (screen_w(c) - i32(c, self + S::background + 0x18)) / 2; }
int32_t top_of(rc::Cpu& c, uint32_t self) { return (screen_h(c) - i32(c, self + S::background + 0x1c)) / 2; }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

// Whether the screen's player has explored the city's tile.
bool city_known(rc::Cpu& c, uint32_t depth, City city) {
	const int32_t half = the_map(c).width().get() >> 1;
	const uint32_t index = (u32(half) * static_cast<uint16_t>(city.y().get()) + (static_cast<uint16_t>(city.x().get()) >> 1)) & 0xffff;
	const Tile tile = direct_at<civ3::map::tile>(c, depth, the_map(c), static_cast<int32_t>(index));
	return (tile.explored() & (1u << (player(c, u32(me(c))).id() & 31))) != 0;
}

// The agent a civilization's row starts with: the diplomat where the slot
// allows one, else the spy, or none.
int32_t first_agent(rc::Cpu& c, uint32_t depth) {
	const Player p = player(c, u32(me(c)));
	if (static_cast<uint8_t>(virtual_at(c, depth, p.espionage()[0].addr, 0x14))) return 0;
	return static_cast<uint8_t>(virtual_at(c, depth, p.espionage()[1].addr, 0x14)) ? 1 : -1;
}

// The cities of the civilization selected that the player knows.
void count_cities(rc::Cpu& c, uint32_t depth, uint32_t self) {
	Field<int32_t> count(c.mem, self + S::city_count);
	count = 0;
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const uint32_t at = cities.object(id);
		if (!at) continue;
		const int32_t civ = i32(c, self + S::civs + 4 * u32(i32(c, self + S::selected)));
		if (City(c, at).owner() != civ || !city_known(c, depth, City(c, at))) continue;
		count = count.get() + 1;
	}
}

// The list's scroll bar, shown where the cities take more than its rows.
void show_cities_bar(rc::Cpu& c, uint32_t depth, uint32_t self) {
	const ScrollBar bar(c, self + S::cities_bar);
	if (i32(c, self + S::city_count) > 0xd) {
		rc::wr32(c.mem, self + S::first_city, 0);
		direct_at<scroll_bar_set_range>(c, depth, bar, 0, i32(c, self + S::city_count) - 0xd);
		virtual_at(c, depth, bar.addr, Window::open, {0});
	} else {
		virtual_at(c, depth, bar.addr, Window::close);
	}
}

// The screen run anew on row `row`, unless the network is in a deal.
void reopen(rc::Cpu& c, uint32_t depth, uint32_t self, int32_t row) {
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) && rc::rd8(c.mem, globals::mp_diplomacy_busy)) {
		const uint32_t text = label(c, depth, 0x80);
		method_at(c, depth, civ3_message_log_add, globals::main_gui, {text, ~0u, ~0u});
		return;
	}
	direct_at<espionage_screen_setup>(c, depth, self, row);
	direct_at<window_open>(c, depth, Window(c, self), 0u);
	virtual_at(c, depth, self + S::ok_button, Window::open, {0});
	virtual_at(c, depth, self + S::close_button, Window::open, {0});
	call_at(c, depth, civ3_close_popups, {0});
	virtual_at(c, depth, self, 0x110, {0, 0, 0});
}

// The sprite of a control: 1 hovered, 2 on, else 0.
uint32_t state_of(bool hovered, bool on) { return hovered ? 1 : on ? 2 : 0; }

// The control under the pointer, from the second surface's pixel.
void hover_at(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	const uint32_t pixel = call_method(c, civ3_surface_get_pixel, self + S::hit_surface, {u32(x), u32(y)});
	rc::wr32(c.mem, self + S::hover, pixel == 0xff ? ~0u : pixel);
}

// The part of the screen where the missions are.
bool over_missions(int32_t x, int32_t y, int32_t x0, int32_t y0) {
	return x > x0 + 0x183 && x < x0 + 0x2a8 && y > y0 + 0x5e && y < y0 + 0x1bf;
}

} // namespace

void espionage_screen_open(rc::Cpu& c, uint32_t self, int32_t row) { reopen(c, 4, self, row); }

void espionage_screen_setup(rc::Cpu& c, uint32_t self, int32_t row) {
	// The surface and the screen's rectangle, where the original's frame has
	// them; the calls go below it.
	constexpr uint32_t depth = 0x2f0;
	const uint32_t surface = c.esp - 0x2c4, rect = c.esp - 0x2d4;
	method_at(c, depth, civ3_surface_construct, surface);
	rc::wr8(c.mem, self + S::open, 1);
	rc::wr8(c.mem, self + S::cursor_set, 0);
	method_at(c, depth, civ3_surface_init, surface, {u32(screen_w(c)), u32(screen_h(c)), 0, 1, 0, 0});
	const auto read_art = [&](uint32_t name) {
		const uint32_t path =
		    direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario), gaddr<const char>(name), true).addr;
		method_at(c, depth, civ3_pcx_read, surface, {path, 0, 0, 0x100, 1});
	};
	const auto copy = [&](uint32_t at, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
		method_at(c, depth, civ3_sprite_copy_surface, self + at, {surface, x, y, w, h, 1, 1});
	};
	read_art(globals::str_art_espionage_background);
	uint32_t w = 0, h = 0;
	if (const uint32_t jgl = rc::rd32(c.mem, surface + 4)) {
		h = virtual_at(c, depth, jgl, 0xdc);
		w = virtual_at(c, depth, rc::rd32(c.mem, surface + 4), 0xd8);
	}
	copy(S::background, 0, 0, w, h);
	read_art(globals::str_art_espionage_parts);
	copy(S::row_sprites, 2, 0, 0x141, 0x30);
	copy(S::row_sprites + 0x58, 2, 0x38, 0x141, 0x30);
	copy(S::row_sprites + 0x2c, 2, 0x150, 0x141, 0x30);
	for (uint32_t k = 0; k < 4; ++k) copy(S::city_sprites + 0x2c * k, 1, 0xc3 + 0x23 * k, 0x100, 0x18);
	copy(S::button_sprites, 0x123, 0xf9, 0x18, 0x18);
	copy(S::plain_button, 0x123, 0x11b, 0x18, 0x18);
	copy(S::embassy_icon, 1, 0x79, 0x18, 0x18);
	copy(S::spy_icon, 1, 0x9e, 0x18, 0x18);
	read_art(globals::str_art_espionage_parts2);
	copy(S::button_sprites + 0x2c, 0, 0, 0x18, 0x18);
	copy(S::button_sprites + 0x58, 0, 0x19, 0x18, 0x18);
	method_at(c, depth, civ3_surface_release, surface);

	const int32_t x0 = left_of(c, self), y0 = top_of(c, self);
	rc::wr32(c.mem, rect, 0);
	rc::wr32(c.mem, rect + 4, 0);
	rc::wr32(c.mem, rect + 8, u32(screen_w(c)));
	rc::wr32(c.mem, rect + 0xc, u32(screen_h(c)));
	if (method_at(c, depth, civ3_window_set_rect, self, {rect, 0, 0, 0, 0, 0})) {
		method_at(c, depth, civ3_surface_destruct, surface);
		return;
	}
	rc::wr8(c.mem, self + S::restart, 0);
	virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4);
	method_at(c, depth, civ3_form_clear, self, {0x80000000});
	const auto make_button = [&](uint32_t at, int32_t id, int32_t x, uint32_t sprites, uint32_t tooltip) {
		const Button button(c, self + at);
		direct_at<button_create>(c, depth, button, gaddr<const char>(0), id, x, y0 + 0x2da, i32(c, sprites + 0x18),
		                         i32(c, sprites + 0x1c), gaddr<void>(self), 0u);
		for (uint32_t k = 0; k < 3; ++k) button.images()[k] = sprites + 0x2c * k;
		direct_at<button_set_tooltip>(c, depth, button, gaddr<const char>(label(c, depth, tooltip)));
		rc::wr32(c.mem, button.addr + 0x630, 0);
		virtual_at(c, depth, button.addr, Window::close);
	};
	make_button(S::ok_button, 0, x0 + 0x3c0, globals::ok_button_sprites, 0x374);
	make_button(S::close_button, -1, x0 + 0x3de, globals::close_button_sprites, 0x378);
	rc::wr32(c.mem, self + S::hover, ~0u);
	method_at(c, depth, civ3_surface_init, self + S::hit_surface, {u32(screen_w(c)), u32(screen_h(c)), 8, 1, 0, 0});
	method_at(c, depth, civ3_surface_fill, self + S::hit_surface, {0, 0, u32(screen_w(c)), u32(screen_h(c)), 0xff});

	// The civilizations it lists: the others in the game that the player has
	// met, or all of them with the debug bits' 4 outside a network game.
	Field<int32_t> count(c.mem, self + S::civ_count);
	count = 0;
	Game game = the_game(c);
	const auto multiplayer = [&] { return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0; };
	for (int32_t p = 0; p < 32; ++p) {
		rc::wr32(c.mem, self + S::civs + 4 * u32(p), ~0u);
		if (!in_game(c, p) || p == 0 || p == me(c)) continue;
		if (!(player(c, u32(me(c))).contact()[u32(p)] & 1)) {
			if (multiplayer()) continue;
			if (multiplayer()) game.debug_bits() &= ~0x0cu;
			if ((game.debug_bits() & 4) != 4) continue;
		}
		rc::wr32(c.mem, self + S::civs + 4 * u32(count.get()), u32(p));
		count = count.get() + 1;
	}
	const int32_t selected = row == -1 ? (count.get() ? 0 : -1) : row;
	rc::wr32(c.mem, self + S::selected, u32(selected));
	rc::wr32(c.mem, self + S::chosen, selected == -1 ? ~0u : rc::rd32(c.mem, self + S::civs + 4 * u32(selected)));
	for (const uint32_t at : {S::target, S::mission, S::level}) rc::wr32(c.mem, self + at, ~0u);
	rc::wr32(c.mem, self + S::agent, u32(selected == -1 ? -1 : first_agent(c, depth)));
	rc::wr32(c.mem, self + S::city_count, 0);
	call_at(c, depth, civ3_scroll_bar_defaults_large);
	rc::wr32(c.mem, self + S::first_city, 0);
	method_at(c, depth, civ3_scroll_bar_create, self + S::cities_bar, {u32(x0 + 0x3d1), u32(y0 + 0x6a), 0x14, 0x138, self, 1, 0});
	if (count.get()) count_cities(c, depth, self);
	show_cities_bar(c, depth, self);
	if (count.get() > 10) {
		const int32_t last = count.get() - 10;
		rc::wr32(c.mem, self + S::first_row, u32(row == -1 ? 0 : last < row ? last : row));
		const ScrollBar bar(c, self + S::rows_bar);
		method_at(c, depth, civ3_scroll_bar_create, bar.addr, {u32(x0 + 0xe), u32(y0 + 0x5f), 0x14, 0x24e, self, 0, 0});
		direct_at<scroll_bar_set_range>(c, depth, bar, 0, count.get() - 10);
		direct_at<scroll_bar_set_position>(c, depth, bar, i32(c, self + S::first_row));
	}
	method_at(c, depth, civ3_surface_destruct, surface);
}

int32_t espionage_screen_city_state(rc::Cpu& c, uint32_t self, City city, int32_t row) {
	const int32_t mission = i32(c, self + S::mission);
	if (mission == -1) return 3;
	const Player civ = player(c, rc::rd32(c.mem, self + S::civs + 4 * u32(i32(c, self + S::selected))));
	if (Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(civ.government().get())].immune_to() == mission) return 3;
	// These missions aim at any city; the others only at the capital.
	if (mission != 1 && mission != 6 && mission != 7) return city.id() != civ.capital() ? 3 : 2;
	if (i32(c, self + S::hover) - 0x29 == row) return 1;
	return city.id() != i32(c, self + S::target) ? 0 : 2;
}

void espionage_screen_draw(rc::Cpu& c, uint32_t self) {
	const auto field = [&](uint32_t at) { return i32(c, self + at); };
	const int32_t chosen = field(S::chosen);
	if (chosen > 0 && !in_game(c, chosen)) {
		call_virtual(c, self, Window::close);
		reopen(c, 0, self, -1);
		return;
	}
	const int32_t mine = me(c);
	if (!in_game(c, mine)) {
		rc::wr8(c.mem, self + S::open, 0);
		call_virtual(c, self, Window::close);
		return;
	}
	const Player player_me = player(c, u32(mine));
	const Game game = the_game(c);
	const uint32_t surface = self + Form::surface_at, hit = self + S::hit_surface, temp = globals::temp_str;
	const int32_t x0 = left_of(c, self), y0 = top_of(c, self);
	const auto draw_sprite = [&](uint32_t sprite, int32_t x, int32_t y) {
		call_method(c, civ3_sprite_draw, self + sprite, {surface, u32(x), u32(y), 0});
	};
	const auto draw_keyed = [&](uint32_t sprite, int32_t x, int32_t y, int32_t key) {
		call_method(c, civ3_sprite_draw_keyed, self + sprite, {hit, u32(x), u32(y), u32(key), 0});
	};
	const auto rgb565 = [&] { return call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4) == 1; };
	const auto style = [&](uint32_t color) { call_method(c, civ3_surface_set_style0, surface, {color, ~0u, 2, 2}); };
	const auto black = [&] {
		call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4);
		style(0x80000000);
	};
	const auto yellow = [&] { style(rgb565() ? 0x8000ffb9 : 0x80007fd9); };
	const auto white = [&] { style(rgb565() ? 0x8000ffff : 0x80007fff); };
	const auto grey = [&] { style(rgb565() ? 0x8000ad55 : 0x800056b5); };
	const auto font = [&](uint32_t size) { return call(c, civ3_font_get, {size, 0, 0}); };
	const auto set_font = [&](uint32_t size) { call_method(c, civ3_surface_set_font, surface, {font(size), 0, 0, 0}); };
	const auto text = [&](uint32_t at, int32_t x, int32_t y) {
		return static_cast<int32_t>(call_method(c, civ3_surface_draw_text, surface, {at, u32(x), u32(y), u32(std::strlen(ptr(c, at)))}));
	};
	const auto label_text = [&](uint32_t offset, int32_t x, int32_t y) {
		const uint32_t at = label(c, 0, offset);
		return at ? text(at, x, y) : x;
	};
	const auto text_at = [&](uint32_t with, uint32_t at, int32_t x, int32_t y) {
		call_method(c, civ3_surface_draw_text_at, surface, {with, at, u32(x), u32(y), u32(std::strlen(ptr(c, at)))});
	};
	const auto append = [&](uint32_t at) { copy_str(c, temp + u32(std::strlen(ptr(c, temp))), at); };
	const auto yes_no = [&](bool yes) { return yes ? 0xbe4u : 0xbe0u; };
	const auto gold = [&] { return static_cast<int32_t>(u32(player_me.gold_key().get()) + u32(player_me.gold_rest().get())); };

	draw_sprite(S::background, x0, y0);
	call_method(c, civ3_surface_fill, hit, {0, 0, u32(screen_w(c)), u32(screen_h(c)), 0xff});
	black();
	const int32_t center = field(S::background + 0x18) / 2 + x0;
	const uint32_t title = label(c, 0, 0xba0);
	const uint32_t title_font = font(0x18);
	if (title)
		call_method(c, civ3_surface_draw_text_centered_at_with_font, surface,
		            {title_font, title, u32(center), u32(y0 + 0x14), u32(std::strlen(ptr(c, title)))});
	set_font(0x12);
	label_text(0xba4, x0 + 0x18b, y0 + 0x55);
	label_text(0xba8, x0 + 0x18b, y0 + 0x89);
	label_text(0xbac, x0 + 0x2c7, y0 + 0x55);
	label_text(0xbb0, x0 + 0x2c7, y0 + 0x1f4);
	rc::wr8(c.mem, temp, 0);
	append(call_method(c, civ3_player_civ_formal_name, player_me.addr));
	append(globals::str_space);
	append(globals::str_hyphen);
	append(globals::str_space);
	append(label(c, 0, 0xbb4));
	text(temp, x0 + 0x18b, y0 + 0x1f4);
	set_font(0x10);
	label_text(0x24c, x0 + 0x193, y0 + 0x20c);
	rc::wr8(c.mem, temp, 0);
	*std::to_chars(ptr(c, temp), ptr(c, temp) + 11, gold()).ptr = 0;
	append(globals::str_space);
	append(label(c, 0, 0x360));
	text(temp, x0 + 0x19a, y0 + 0x229);

	// What the player's civilization has: its four lines, each a yellow
	// label and a white answer after it.
	const int32_t lines_x = x0 + 0x193;
	yellow();
	const int32_t after = label_text(0xbb8, lines_x, y0 + 0x249);
	white();
	label_text(yes_no(direct<players::knows_tech_with_flags>(c, player_me, 1u)), after + 6, y0 + 0x249);
	yellow();
	label_text(0xbbc, lines_x, y0 + 0x262);
	white();
	label_text(yes_no(direct<player_knows_building_with_flags>(c, player_me, 0x80u)), after + 6, y0 + 0x262);
	yellow();
	const int32_t after_2 = label_text(0xbc0, lines_x, y0 + 0x27b);
	white();
	label_text(yes_no(direct<players::count_wonders_with_small_flag>(c, player_me, 0x80u, City(c, 0)) != 0), after_2 + 6, y0 + 0x27b);
	yellow();
	const int32_t after_3 = label_text(0xbc4, lines_x, y0 + 0x294);
	white();
	const int32_t spy_level = Ptr<biq::Government>(c.mem, globals::scenario_governments)[u32(player_me.government().get())].spy_level();
	text(rc::rd32(c.mem, globals::scenario_experience) + 4 + 0x2c * u32(spy_level), after_3 + 6, y0 + 0x294);
	yellow();

	// The civilizations' rows: as many as the players but the player and the
	// barbarians, of which it shows ten.
	const auto others = [&] { return static_cast<int32_t>(call(c, civ3_count_bits, {game.player_bits().get()})) - 2; };
	const Civilopedia pedia(c, globals::civilopedia);
	for (int32_t k = field(S::first_row); k < others(); ++k) {
		const int32_t row = k - field(S::first_row);
		if (row >= 10) break;
		const int32_t y = y0 + 0x5c + row * 0x3a, x = x0 + 0x34;
		draw_sprite(S::row_sprites + 0x2c * state_of(field(S::hover) == k, field(S::selected) == k), x, y);
		if (k >= field(S::civ_count)) {
			const uint32_t name = label(c, 0, 0xbc8);
			const uint32_t with = font(0x10);
			if (name) text_at(with, name, x + 0x3a, y + 0x12);
			continue;
		}
		const uint32_t civ = rc::rd32(c.mem, self + S::civs + 4 * u32(k));
		const int32_t link = direct<civilopedia_link>(c, pedia, player(c, civ).race().get(), 0xc);
		const uint32_t entry = pedia.entry(link).addr;
		call_virtual(c, entry, 0x10, {u32(x + 6), u32(y + 6), self});
		text_at(font(0x10), entry + 4, x + 0x3a, y + 0x12);
		draw_keyed(S::row_sprites, x, y, k);
		if (player_me.embassy()[civ]) draw_sprite(S::embassy_icon, x + 0x100, y + 0xe);
		if (player_me.spy()[civ]) draw_sprite(S::spy_icon, x + 0x122, y + 0xe);
	}

	// The two agents' buttons: on where the player has that agent and a
	// civilization is selected.
	const int32_t agent_x = x0 + 0x192, buttons_y = y0 + 0x6b;
	const auto plain_width = [&] { return field(S::plain_button + 0x18); };
	const auto agent_button = [&](int32_t k, uint32_t name, int32_t text_x) {
		const int32_t x = agent_x + (k ? 0x7d : 0);
		if (field(S::selected) != -1 && static_cast<uint8_t>(call_virtual(c, player_me.espionage()[u32(k)].addr, 0x14))) {
			yellow();
			draw_sprite(S::button_sprites + 0x2c * state_of(field(S::hover) - 0x36 == k, field(S::agent) == k), x, buttons_y);
			draw_keyed(S::plain_button, x, buttons_y, 0x36 + k);
		} else {
			grey();
			draw_sprite(S::plain_button, x, buttons_y);
		}
		const int32_t to = plain_width() + agent_x + text_x;
		const uint32_t at = label(c, 0, name);
		const uint32_t with = font(0xe);
		if (at) text_at(with, at, to, buttons_y + 6);
	};
	agent_button(0, 0x108, 5);
	agent_button(1, 0xbcc, 0x82);

	// The missions, each lit where the agent chosen can run it.
	const Ptr<biq::Espionage> records(c.mem, globals::scenario + offsetof(ScenarioLayout, espionage));
	const auto civ_selected = [&] { return rc::rd32(c.mem, self + S::civs + 4 * u32(field(S::selected))); };
	const auto can_run = [&](uint32_t k, int32_t m) {
		const civ3::Espionage e = player_me.espionage()[k];
		if (!(records[u32(m)].performed_by() & e.kind())) return false;
		// Where the player has no embassy or spy there yet, these two ask
		// about the player itself.
		const uint32_t civ = civ_selected();
		uint32_t target = civ;
		if ((m == 0 && !player_me.embassy()[civ]) || (m == 4 && !player_me.spy()[civ])) target = u32(mine);
		return static_cast<uint8_t>(call_method(c, civ3_espionage_can_run, e.addr, {u32(m), target})) != 0;
	};
	for (int32_t m = 0; m < 9; ++m) {
		const int32_t y = y0 + 0xa1 + m * (field(S::plain_button + 0x1c) + 8);
		set_font(0xe);
		rc::wr8(c.mem, temp, 0);
		append(records[u32(m)].name().addr);
		const bool lit = (field(S::agent) == 0 && can_run(0, m) && !player_me.at_war()[civ_selected()]) ||
		                 (field(S::agent) == 1 && can_run(1, m));
		if (lit) {
			yellow();
			draw_sprite(S::button_sprites + 0x2c * state_of(field(S::hover) - 0x20 == m, field(S::mission) == m), agent_x, y);
			draw_keyed(S::plain_button, agent_x, y, m + 0x20);
		} else {
			grey();
			draw_sprite(S::plain_button, agent_x, y);
		}
		text(temp, plain_width() + agent_x + 5, y + 6);
	}

	// The cities: the selected civilization's that the player knows, from the
	// first shown, noted by row for a click.
	black();
	int32_t shown = 0, id = 0;
	const IdList cities = the_city_list(c);
	uint32_t city = 0;
	for (int32_t row = 0; row < 0xd; ++row) {
		const int32_t y = y0 + 0x6a + field(S::city_sprites + 0x1c) * row, x = x0 + 0x2ce;
		if (shown >= field(S::city_count)) {
			rc::wr32(c.mem, self + S::row_cities + 4 * u32(row), ~0u);
			draw_sprite(S::city_sprites + 0x84, x, y);
			continue;
		}
		for (; id <= cities.last(); ++id) {
			city = cities.object(id);
			if (!city) continue;
			const int32_t selected = field(S::selected);
			if (selected != -1 && City(c, city).owner() != field(S::civs + 4 * u32(selected))) continue;
			if (city_known(c, 0, City(c, city)) && shown++ >= field(S::first_city)) break;
		}
		rc::wr32(c.mem, self + S::row_cities + 4 * u32(row), u32(id));
		const int32_t state = direct<espionage_screen_city_state>(c, self, City(c, city), row);
		draw_sprite(S::city_sprites + 0x2c * u32(state), x, y);
		if (state != 3) draw_keyed(S::city_sprites, x, y, row + 0x29);
		const uint32_t with = font(0xe);
		text_at(with, City(c, city).name().addr, x0 + 0x2d8, y + 6);
		++id;
	}

	// The levels' buttons, each with its cost where the player can pay it.
	const int32_t mission = field(S::mission);
	const bool leveled = mission == 2 || mission == 5 || mission == 7 || mission == 8 || mission == 3;
	const int32_t levels_x = x0 + 0x2d8;
	static constexpr uint32_t percents[] = {100, 150, 200};
	for (int32_t k = 0; k < 3; ++k) {
		const int32_t y = y0 + 0x20e + 0x20 * k;
		int32_t cost = -1;
		if (field(S::target) != -1) {
			const civ3::Espionage e = player_me.espionage()[field(S::agent) == 1 ? 1 : 0];
			const int32_t base = direct<espionage::cost>(c, e, mission, field(S::target));
			cost = static_cast<int32_t>(u32(base) * (leveled ? percents[k] : 100)) / 100;
		}
		if (field(S::target) != -1 && cost > 0 && cost <= gold() && (k == 2 || leveled)) {
			yellow();
			draw_keyed(S::plain_button, levels_x, y, k + 0x38);
			draw_sprite(S::button_sprites + 0x2c * state_of(field(S::hover) - 0x38 == k, field(S::level) == k), levels_x, y);
		} else {
			grey();
			draw_sprite(S::plain_button, levels_x, y);
		}
		const int32_t end = label_text(0xbd0 + 4 * u32(k), plain_width() + levels_x + 5, y + 6);
		if (cost > 0) {
			rc::wr8(c.mem, temp, 0);
			civ3::crt::format(c, temp, globals::str_espionage_cost,
				static_cast<int32_t>(u32(cost)),
				civ3::crt::string_arg(c, label(c, 0, 0x360)));
			text(temp, end, y + 6);
		}
	}

	// The go and leave buttons, on once a level is chosen.
	const int32_t last_y = y0 + 0x280;
	const auto last_button = [&](int32_t x, int32_t key, uint32_t name) {
		if (field(S::level) != -1) {
			yellow();
			draw_keyed(S::plain_button, x, last_y, key);
			draw_sprite(S::button_sprites + 0x2c * u32(field(S::hover) == key ? 1 : 0), x, last_y);
		} else {
			grey();
			draw_sprite(S::plain_button, x, last_y);
		}
		label_text(name, plain_width() + x + 5, last_y + 6);
	};
	last_button(levels_x, 0x3b, 0xbdc);
	last_button(levels_x + 0x82, 0x3c, 0x378);
}

void espionage_screen_close(rc::Cpu& c, uint32_t self) {
	const bool shown = call_method(c, civ3_window_shown, self) != 0;
	direct<window_close>(c, Window(c, self));
	call_virtual(c, self + S::rows_bar, Window::close);
	rc::wr32(c.mem, self + S::first_row, 0);
	call_virtual(c, self + S::cities_bar, Window::close);
	rc::wr32(c.mem, self + S::first_city, 0);
	if (!shown) return;
	call(c, civ3_play_sound_effect, {0});
	call_method(c, civ3_surface_release, self + S::hit_surface);
	const auto release = [&](uint32_t at, uint32_t n) {
		for (uint32_t k = 0; k < n; ++k) call_method(c, civ3_sprite_release, self + at + 0x2c * k);
	};
	release(S::row_sprites, 3);
	release(S::city_sprites, 4);
	release(S::button_sprites, 4);
	release(S::embassy_icon, 2);
	call_virtual(c, self + S::ok_button, 0x170);
	call_virtual(c, self + S::close_button, 0x170);
	call_method(c, civ3_sprite_release, self + S::background);
	call_method(c, civ3_form_reset, self);
}

void espionage_screen_on_button(rc::Cpu& c, uint32_t self, int32_t id) {
	if (id != -1 && id != 0) return;
	rc::wr8(c.mem, self + S::open, 0);
	call_virtual(c, self, Window::close);
}

int32_t espionage_screen_on_key(rc::Cpu& c, uint32_t self, int32_t, int32_t key) {
	if (key == 0xd || key == 0x1b) {
		rc::wr8(c.mem, self + S::open, 0);
		call_virtual(c, self, Window::close);
	}
	return 1;
}

void espionage_screen_scrolled(rc::Cpu& c, uint32_t self, int32_t bar, int32_t position) {
	rc::wr32(c.mem, self + S::first_row + 4 * u32(bar), u32(position));
	call_virtual(c, self, Window::refresh);
}

void espionage_screen_on_wheel(rc::Cpu& c, uint32_t self, int32_t delta, int32_t x, int32_t y) {
	uint32_t bar;
	if (x >= 0 && x <= 0x184 && y <= 0x2c8 && y >= 0x3e) {
		bar = 0;
		if (!call_method(c, civ3_window_shown, self + S::rows_bar)) return;
	} else {
		if (x < 0x2be || x > 0x3f0 || y > 0x1a9 || y < 0x5e) return;
		bar = 1;
		if (!call_method(c, civ3_window_shown, self + S::cities_bar)) return;
	}
	call(c, civ3_tooltip_hide);
	const uint32_t first = self + S::first_row + 4 * bar;
	int32_t position = i32(c, first);
	if (delta > 0) {
		if (position <= 0) return;
		--position;
	} else {
		if (delta == 0) return;
		const int32_t last = bar == 1 ? i32(c, self + S::city_count) - 0xd : i32(c, self + S::civ_count) - 0xa;
		if (position >= last) return;
		++position;
	}
	rc::wr32(c.mem, first, u32(position));
	direct<scroll_bar_set_position>(c, ScrollBar(c, self + S::rows_bar + 0x13c0 * bar), position);
	call_virtual(c, self, Window::refresh);
}

void espionage_screen_on_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	const int32_t before = i32(c, self + S::hover);
	const int32_t x0 = left_of(c, self), y0 = top_of(c, self);
	hover_at(c, self, x, y);
	const int32_t now = i32(c, self + S::hover);
	if (over_missions(x, y, x0, y0) || (now != before && now != -1 && now < 0x20)) {
		if ((the_game(c).preferences() & 0x80000) && !rc::rd8(c.mem, self + S::cursor_set)) {
			call_method(c, civ3_window_set_cursor_image, self,
			            {globals::city_cursor, rc::rd32(c.mem, globals::city_cursor_x), rc::rd32(c.mem, globals::city_cursor_y)});
			rc::wr8(c.mem, self + S::cursor_set, 1);
		}
		if (call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {globals::str_mouseoverright});
	} else if ((now < 0 || now > 0x20) && rc::rd8(c.mem, self + S::cursor_set)) {
		call_method(c, civ3_window_set_cursor, self, {0x7f00});
		rc::wr8(c.mem, self + S::cursor_set, 0);
	}
	if (before != now) call_virtual(c, self, Window::refresh);
}

void espionage_screen_on_right(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	const int32_t x0 = left_of(c, self), y0 = top_of(c, self);
	hover_at(c, self, x, y);
	const Civilopedia pedia(c, globals::civilopedia);
	if (over_missions(x, y, x0, y0)) {
		const auto entry = static_cast<int32_t>(call_method(c, civ3_civilopedia_find_key, pedia.addr, {globals::str_gcon_espionage_missions}));
		direct<civilopedia_show_entry>(c, pedia, entry, static_cast<uint8_t>(1));
	}
	const int32_t hover = i32(c, self + S::hover);
	if (hover == -1 || hover >= 0x20) return;
	const int32_t race = player(c, rc::rd32(c.mem, self + S::civs + 4 * u32(hover))).race();
	direct<civilopedia_show_entry>(c, pedia, direct<civilopedia_link>(c, pedia, race, 0xc), static_cast<uint8_t>(1));
}

void espionage_screen_on_left(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	// The mission's choice, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x18;
	const uint32_t choice = c.esp - 8;
	const auto field = [&](uint32_t at) { return i32(c, self + at); };
	const auto set = [&](uint32_t at, int32_t v) { rc::wr32(c.mem, self + at, u32(v)); };
	const auto civ_selected = [&] { return field(S::civs + 4 * u32(field(S::selected))); };
	const uint32_t pixel = method_at(c, depth, civ3_surface_get_pixel, self + S::hit_surface, {u32(x), u32(y)});
	const int32_t hit = pixel == 0xff ? -1 : static_cast<int32_t>(pixel);
	set(S::hover, hit);
	if (hit == -1) return;
	if (hit < 0x20 && hit != field(S::selected)) {
		set(S::selected, hit);
		set(S::chosen, field(S::civs + 4 * u32(hit)));
		set(S::target, -1);
		set(S::mission, -1);
		set(S::level, -1);
		set(S::agent, first_agent(c, depth));
		count_cities(c, depth, self);
		show_cities_bar(c, depth, self);
	}
	if (hit >= 0x36 && hit < 0x38 && hit - 0x36 != field(S::agent)) {
		set(S::agent, hit - 0x36);
		set(S::target, -1);
		set(S::mission, -1);
		set(S::level, -1);
	}
	if (hit >= 0x20 && hit < 0x29 && hit - 0x20 != field(S::mission)) {
		const int32_t m = hit - 0x20;
		set(S::mission, m);
		set(S::level, -1);
		set(S::target, m == 1 || m == 6 || m == 7 ? -1 : player(c, u32(civ_selected())).capital().get());
	}
	if (hit >= 0x29 && hit < 0x36) {
		const int32_t city = field(S::row_cities + 4 * u32(hit - 0x29));
		if (city != field(S::target)) {
			set(S::target, city);
			set(S::level, -1);
		}
	}
	if (hit >= 0x38 && hit < 0x3b) set(S::level, hit - 0x38);
	if (hit < 0x3b || hit >= 0x3d) {
		virtual_at(c, depth, self, Window::refresh);
		return;
	}
	virtual_at(c, depth, self, Window::close);
	if (hit == 0x3b) {
		const int32_t target = field(S::target), chosen = field(S::chosen);
		const uint32_t city = the_city_list(c).object(target);
		if (civ_selected() == chosen && in_game(c, chosen) && city && City(c, city).owner() == chosen) {
			rc::wr32(c.mem, choice, u32(target));
			rc::wr32(c.mem, choice + 4, u32(field(S::level)));
			const civ3::Espionage agent = player(c, u32(me(c))).espionage()[field(S::agent) == 0 ? 0 : 1];
			direct_at<espionage::start>(c, depth, agent, field(S::mission), chosen, gaddr<EspionageChoice>(choice));
		}
	}
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) && hit == 0x3b) {
		rc::wr8(c.mem, self + S::restart, 1);
		return;
	}
	reopen(c, depth, self, civ_selected() == field(S::chosen) ? field(S::selected) : -1);
}

bool player_knows_building_with_flags(rc::Cpu& c, Player self, uint32_t flags) {
	const Ptr<biq::Building> buildings(c.mem, globals::scenario_buildings);
	for (int32_t b = 0; b < i32(c, globals::scenario_building_count); ++b) {
		const biq::Building record = buildings[u32(b)];
		if (!(record.small_wonder_flags() & flags)) continue;
		const int32_t tech = record.required_tech();
		if (tech == -1) return true;
		if (tech != i32(c, globals::scenario_tech_count) && (the_game(c).per_tech_1()[u32(tech)] & (1 << (self.id() & 31)))) return true;
	}
	return false;
}

} // namespace civ3::ui

CIV3_ADAPTER(espionage_screen_open, civ3::ui::espionage_screen_open);
CIV3_ADAPTER(espionage_screen_setup, civ3::ui::espionage_screen_setup);
CIV3_ADAPTER(espionage_screen_draw, civ3::ui::espionage_screen_draw);
CIV3_ADAPTER(espionage_screen_city_state, civ3::ui::espionage_screen_city_state);
CIV3_ADAPTER(espionage_screen_close, civ3::ui::espionage_screen_close);
CIV3_ADAPTER(espionage_screen_on_button, civ3::ui::espionage_screen_on_button);
CIV3_ADAPTER(espionage_screen_on_key, civ3::ui::espionage_screen_on_key);
CIV3_ADAPTER(espionage_screen_scrolled, civ3::ui::espionage_screen_scrolled);
CIV3_ADAPTER(espionage_screen_on_wheel, civ3::ui::espionage_screen_on_wheel);
CIV3_ADAPTER(espionage_screen_on_move, civ3::ui::espionage_screen_on_move);
CIV3_ADAPTER(espionage_screen_on_right, civ3::ui::espionage_screen_on_right);
CIV3_ADAPTER(espionage_screen_on_left, civ3::ui::espionage_screen_on_left);
CIV3_ADAPTER(player_knows_building_with_flags, civ3::ui::player_knows_building_with_flags);

// The scroll bars' notice: slot 0xe4 of the same window.
CIV3_THISCALL(window_scroll_notice, 2) { return civ3::call_virtual(c, c.ecx, 0xe4, {A(0), A(1)}); }

// The screen's members: its form, a sprite (0x574), two buttons (0x5a0
// and 0xc74), four arrays of sprites, two scroll bars (0x158c) and its
// surface (0x3dc8), and its vtables; its byte at 0x40a0 clear.
namespace {
constexpr uint32_t spy_sprite_at = 0x574, spy_buttons[2] = {0x5a0, 0xc74}, spy_bars_at = 0x158c, spy_surface_at = 0x3dc8;
struct SpriteArray {
	uint32_t at, count;
};
constexpr SpriteArray spy_sprites[4] = {{0x1348, 3}, {0x13cc, 4}, {0x147c, 4}, {0x152c, 2}};
} // namespace
CIV3_THISCALL(espionage_screen_construct, 0) {
	const uint32_t a = c.ecx;
	civ3::call_method(c, civ3_form_construct, a);
	civ3::ui::construct_sprite(c, a + spy_sprite_at);
	for (const uint32_t at : spy_buttons) civ3::ui::construct_button(c, a + at);
	for (const SpriteArray& s : spy_sprites)
		civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(a + s.at), civ3::Sprite::size, s.count,
		                                                        civ3::entries::sprite_construct, civ3::entries::sprite_destruct);
	civ3::direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(a + spy_bars_at), sizeof(civ3::ScrollBarLayout), 2,
	                                                        civ3::entries::scroll_bar_construct,
	                                                        civ3::entries::scroll_bar_destruct);
	civ3::call_method(c, civ3_surface_construct, a + spy_surface_at);
	civ3::ui::set_form_vtables(c, a, civ3::globals::espionage_screen_vtable, civ3::globals::espionage_screen_part_vtable);
	rc::wr8(c.mem, a + 0x40a0, 0);
	return a;
}
CIV3_THISCALL(espionage_screen_destruct, 0) {
	const uint32_t a = c.ecx;
	civ3::ui::set_form_vtables(c, a, civ3::globals::espionage_screen_vtable, civ3::globals::espionage_screen_part_vtable);
	civ3::call_method(c, civ3_surface_destruct, a + spy_surface_at);
	civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(a + spy_bars_at), sizeof(civ3::ScrollBarLayout), 2,
	                                                       civ3::entries::scroll_bar_destruct);
	for (int k = 3; k >= 0; --k)
		civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(a + spy_sprites[k].at), civ3::Sprite::size,
		                                                       spy_sprites[k].count, civ3::entries::sprite_destruct);
	civ3::ui::destruct_button_inline(c, a + spy_buttons[1]);
	civ3::ui::destruct_button_inline(c, a + spy_buttons[0]);
	civ3::ui::destruct_sprite(c, a + spy_sprite_at);
	return civ3::call_method(c, civ3_form_destruct, a);
}

// The deleting destructor (the vtable's slot 0).
CIV3_THISCALL(espionage_screen_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	civ3::call_method(c, civ3_espionage_screen_destruct, self);
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}

// The same from the second base's vtable (0x66c5cc, slot 0xc).
CIV3_THISCALL(espionage_screen_base_delete, 1) {
	const uint32_t flags = A(0);
	c.ecx -= 0x274;
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_espionage_screen_destruct, self);
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}

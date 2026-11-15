// The trade advisor (civ3/include/civ3/ui/advisor_trade.h).

#include "civ3/crt/format.h"
#include "civ3/ui/advisor_trade.h"

#include "civ3/game/biq/resource.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/map_renderer.h"
#include "civ3/ui/civilopedia_records.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/game/biq/resource.h"
#include <string>

#include <cstring>

CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(civilopedia_open);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(tile_resource_visible_to);
CIV3_HAND_WRITTEN(trade_net_tile_connected);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(civilopedia_show_entry);
CIV3_HAND_WRITTEN(civilopedia_link);
CIV3_HAND_WRITTEN(city_has_resource);
CIV3_HAND_WRITTEN(diplomacy_form_do_diplomacy);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(player_can_export);
CIV3_HAND_WRITTEN(player_trades_resource_with);
CIV3_HAND_WRITTEN(region_map_add);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(scroll_bar_set_position);
CIV3_HAND_WRITTEN(scroll_bar_set_range);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_shaded);
CIV3_HAND_WRITTEN(surface_copy_same_area);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(advisor_click);
CIV3_HAND_WRITTEN(advisor_draw);
CIV3_HAND_WRITTEN(advisor_mouse_move);
CIV3_HAND_WRITTEN(advisors_hover_tabs);
CIV3_HAND_WRITTEN(city_reaches_capital);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(player_count_resource_offers);
CIV3_HAND_WRITTEN(player_count_resource_spare);
CIV3_HAND_WRITTEN(player_trade_route_to);
CIV3_HAND_WRITTEN(player_uses_received_resource);
CIV3_HAND_WRITTEN(scroll_bar_defaults_small);
CIV3_HAND_WRITTEN(text_spread);

namespace civ3::ui {

namespace {

using F = TradeFields;

uint32_t rd(rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, at); }
int32_t rdi(rc::Cpu& c, uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); }
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t resource_record = 0x5c, resource_icon = 0x48;
// The game's list of cities: its slots (8 bytes each, the item at +4) and
// the last one's index; an item is at 0x1c in its city.
constexpr uint32_t city_slots = 0x814, city_last = 0x820, city_item = 0x1c, city_owner = 0x28, city_name = 0x1e0;
constexpr uint32_t rgb565_slot = 0xb4;
// A player's bytes of what it gets of each good past the first.
constexpr uint32_t player_received = 0x1618;
// Its deals with each other player, 0x10 bytes each: their first item at 0.
constexpr uint32_t player_deals = 0x1624;

uint32_t surface_of(uint32_t self) { return self + Form::surface_at; }
uint32_t temp() { return globals::temp_str; }
Player me(rc::Cpu& c) { return player(c, rd(c, globals::screen_player)); }

void clear_temp(rc::Cpu& c) { rc::wr8(c.mem, temp(), 0); }

void append(rc::Cpu& c, uint32_t to, const char* s) {
	uint32_t at = to;
	while (rc::rd8(c.mem, at)) ++at;
	std::memcpy(civ3::ptr(c, at), s, std::strlen(s) + 1);
}
void append_guest(rc::Cpu& c, uint32_t to, uint32_t from) { append(c, to, civ3::ptr(c, from)); }
uint32_t temp_length(rc::Cpu& c) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, temp()))); }

uint32_t rgb565(rc::Cpu& c) { return call_virtual(c, rd(c, globals::jgl), rgb565_slot); }

// A font of the size, on the surface, its text black.
void small_font(rc::Cpu& c, uint32_t self, uint32_t size) {
	const uint32_t font = call(c, civ3_font_get, {size, 0, 0});
	call_method(c, civ3_surface_set_font, surface_of(self), {font, 0, 0, 0});
	rgb565(c);
	call_method(c, civ3_surface_set_style0, surface_of(self), {0x80000000, ~0u, 2, 2});
}

// The lists' headings' colour.
void red_text(rc::Cpu& c, uint32_t self) {
	const uint32_t colour = rgb565(c) == 1 ? 0x8000e8e4 : 0x80007464;
	call_method(c, civ3_surface_set_style0, surface_of(self), {colour, ~0u, 2, 2});
}

void draw_temp(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	call_method(c, civ3_surface_draw_text, surface_of(self), {temp(), u32(x), u32(y), temp_length(c)});
}

// The temporary text cut until it is no wider than `room`, four characters
// at a time for "...".
void fit(rc::Cpu& c, uint32_t self, int32_t room) {
	auto wide = static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface_of(self), {temp()}));
	while (wide > room) {
		rc::wr8(c.mem, temp() + temp_length(c) - 4, 0);
		append(c, temp(), "...");
		wide = static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface_of(self), {temp()}));
	}
}

// How far apart `count` icons go in `room`: a 36 pixels' icon, squeezed.
int32_t icon_step(int32_t count, int32_t width, int32_t inset) {
	if (count < 2 || count * 0x24 <= width - inset) return 0x24;
	const int32_t step = (width - inset - 0x24) / (count - 1);
	return step < 1 ? 1 : step > 0x24 ? 0x24 : step;
}

uint32_t good_icon(rc::Cpu& c, uint32_t good, uint32_t style) {
	const uint32_t record = rd(c, globals::scenario_goods) + good * resource_record + resource_icon;
	return direct<map_renderer_resource_sprite>(c, MapRenderer(c, globals::map_renderer), static_cast<int32_t>(rd(c, record)),
	                                            static_cast<uint8_t>(style) != 0);
}

void draw_shadow(rc::Cpu& c, uint32_t self, uint32_t good, int32_t x, int32_t y) {
	const uint32_t shade = rd(c, globals::resource_shade);
	call_method(c, civ3_sprite_draw_shaded, good_icon(c, good, 1), {surface_of(self), u32(x), u32(y), shade, 0});
}

void draw_icon(rc::Cpu& c, uint32_t self, uint32_t good, int32_t x, int32_t y) {
	call_method(c, civ3_sprite_draw, good_icon(c, good, 0), {surface_of(self), u32(x), u32(y), 0});
}

// A city of the list at `k`, or 0.
uint32_t city_at(rc::Cpu& c, int32_t k) {
	const uint32_t slots = rd(c, globals::game + city_slots);
	if (!slots || k < 0 || k > rdi(c, globals::game + city_last)) return 0;
	const uint32_t item = rd(c, slots + 4 + u32(k) * 8);
	return item && item != city_item ? item - city_item : 0;
}

bool reaches(rc::Cpu& c, uint32_t city) { return static_cast<uint8_t>(call_method(c, civ3_city_reaches_capital, city)) != 0; }
bool mine(rc::Cpu& c, uint32_t city) { return rc::rd8(c.mem, city + city_owner) == rd(c, globals::screen_player); }

// The screen's player's cities that do or don't reach its capital.
int32_t count_cities(rc::Cpu& c, bool connected) {
	int32_t count = 0;
	for (int32_t k = 0; k <= rdi(c, globals::game + city_last); ++k) {
		const uint32_t city = city_at(c, k);
		if (city && mine(c, city) && reaches(c, city) == connected) ++count;
	}
	return count;
}

// The players, from 1, in the game and not the screen's.
template <class Fn> void each_other(rc::Cpu& c, Fn&& fn) {
	for (int32_t p = 1; p < 32; ++p) {
		if (p == rdi(c, globals::screen_player)) continue;
		if (!(the_game(c).player_bits() & (1u << (player(c, u32(p)).id() & 31)))) continue;
		fn(p);
	}
}

bool trades(rc::Cpu& c, int32_t p) {
	return static_cast<uint8_t>(call_method(c, civ3_player_trades_resource_with, me(c).addr, {u32(p)})) != 0;
}

bool routed(rc::Cpu& c, int32_t p) {
	return static_cast<uint8_t>(call_method(c, civ3_player_trade_route_to, me(c).addr, {u32(p), 1})) != 0;
}

// A civilization the screen may list: one the player has met, or any
// where the debug bits' 4 is set outside a network game.
bool listed(rc::Cpu& c, int32_t p) {
	if (me(c).contact()[u32(p)] & 1) return true;
	return !static_cast<uint8_t>(call(c, civ3_is_multiplayer)) && (the_game(c).debug_bits() & 4) == 4;
}

// The civilizations listed that trade no resource with the player, with a
// route to them (or without).
int32_t count_untraded(rc::Cpu& c, bool with_route) {
	int32_t n = 0;
	each_other(c, [&](int32_t p) {
		if (listed(c, p) && !trades(c, p) && routed(c, p) == with_route) ++n;
	});
	return n;
}

int32_t count_trades(rc::Cpu& c) {
	int32_t count = 0;
	each_other(c, [&](int32_t p) { count += trades(c, p); });
	return count;
}

void show_scroll(rc::Cpu& c, uint32_t self, uint32_t bar, int32_t over, uint32_t position) {
	const uint32_t at = self + bar;
	call_method(c, civ3_scroll_bar_set_range, at, {0, u32(over)});
	call_method(c, civ3_scroll_bar_set_position, at, {rd(c, self + position)});
	call_virtual(c, at, Window::open, {0});
}

} // namespace

void trade_reset(rc::Cpu& c, uint32_t self) {
	rc::wr8(c.mem, self + 0x2124, 0);
	rc::wr8(c.mem, self + F::cursor_set, 0);
	rc::wr8(c.mem, self + F::busy, 0);
	rc::wr32(c.mem, self + 0x5ac, 0);
	rc::wr32(c.mem, self + 0x574, 0);
	rc::wr32(c.mem, self + 0x578, 0);
	rc::wr8(c.mem, self + 0x57c, 0);
	for (uint32_t k = 0; k < 0x17; ++k) rc::wr8(c.mem, self + F::heading + k * 0x104, 0);
	rc::wr32(c.mem, self + F::hover, ~0u);
	const auto box = [&](uint32_t at, int32_t l, int32_t t, int32_t r, int32_t b) {
		rc::wr32(c.mem, self + at, u32(l));
		rc::wr32(c.mem, self + at + 4, u32(t));
		rc::wr32(c.mem, self + at + 8, u32(r));
		rc::wr32(c.mem, self + at + 0xc, u32(b));
	};
	box(F::received_box, 0x54, 0x6c, 0x315, 0xac);
	box(F::spare_box, 0x54, 0xac, 0x315, 0xec);
	box(F::unused_box, 0x54, 0xec, 0x315, 300);
	const uint32_t regions = self + F::regions;
	for (int32_t k = 0, y = 0x16b; k < 7; ++k, y += 0x2c) {
		box(F::city_boxes + u32(k) * 0x10, 0x10e, y, 0x214, y + 0x2c);
		call_method(c, civ3_region_map_add, regions, {u32(k), 0, 0x10e, u32(y), 0x106, 0x2c, 0});
	}
	for (int32_t k = 0, y = 0x13f; k < 8; ++k, y += 0x2c) {
		box(F::civ_boxes + u32(k) * 0x10, 0x243, y, 0x3b7, y + 0x2c);
		call_method(c, civ3_region_map_add, regions, {u32(k + 7), 0, 0x243, u32(y), 0x174, 0x2c, 0});
	}
	rc::wr32(c.mem, self + 0x2228, call(c, civ3_font_get, {0xc, 0, 0}));
	rc::wr32(c.mem, self + F::offset_unconnected, 0);
	rc::wr32(c.mem, self + F::offset_connected, 0);
	rc::wr32(c.mem, self + 0x22e0, 0);
	for (uint32_t k = 0; k < 0x23; ++k) rc::wr32(c.mem, self + F::civ_ids + k * 4, ~0u);
	call(c, civ3_scroll_bar_defaults_small);
	static constexpr struct { uint32_t at, x, id; } bars[3] = {
	    {F::scroll_civs, 0x3c0, 0}, {F::scroll_cities, 0x216, 1}, {F::scroll_connected, 0xf4, 2}};
	for (const auto& b : bars) {
		call_method(c, civ3_scroll_bar_create, self + b.at, {b.x, 0x157, 10, 0x142, self, b.id, 0});
		call_virtual(c, self + b.at, Window::close);
	}
	const uint32_t close = self + F::close;
	call_method(c, civ3_button_create, close, {0, 10, 0x3b8, 0x2ce, 0x48, 0x30, self, 0});
	rc::wr32(c.mem, close + 0x654, globals::advisor_close_sprites);
	rc::wr32(c.mem, close + 0x658, globals::advisor_close_sprites + 0x2c);
	rc::wr32(c.mem, close + 0x65c, globals::advisor_close_sprites + 0x58);
	call_virtual(c, close, Window::close);
}

void trade_button(rc::Cpu& c, uint32_t self, int32_t id) {
	if (id == 10) call_virtual(c, rd(c, self + offsetof(WindowLayout, parent)), 0xd4, {0});
}

int32_t trade_count_routed(rc::Cpu& c, uint32_t) { return count_untraded(c, true); }
int32_t trade_count_no_route(rc::Cpu& c, uint32_t) { return count_untraded(c, false); }

void trade_arrange(rc::Cpu& c, uint32_t self) {
	const int32_t partners = count_trades(c);
	const auto routes = static_cast<int32_t>(direct<trade_count_routed>(c, self));
	const auto none = static_cast<int32_t>(direct<trade_count_no_route>(c, self));
	const int32_t lines = (routes > 0 ? 1 : routes) + partners + none + routes;
	if (lines < 8)
		call_virtual(c, self + F::scroll_civs, Window::close);
	else
		show_scroll(c, self, F::scroll_civs, lines - 7, F::offset_civs);
	if (const int32_t n = count_cities(c, false); n > 7)
		show_scroll(c, self, F::scroll_cities, n - 7, F::offset_unconnected);
	else
		call_virtual(c, self + F::scroll_cities, Window::close);
	if (const int32_t n = count_cities(c, true); n > 0x13)
		show_scroll(c, self, F::scroll_connected, n - 0x13, F::offset_connected);
	else
		call_virtual(c, self + F::scroll_connected, Window::close);
}

void trade_paint(rc::Cpu& c, uint32_t self) {
	const uint32_t own = rd(c, surface_of(self) + 4);
	call_method(c, civ3_form_clear, self, {own ? call_virtual(c, own, 0xc0) : 0xff});
	const uint32_t back = globals::advisors + Form::surface_at, picture = rd(c, back + 4);
	const uint32_t h = picture ? call_virtual(c, picture, 0xdc) : 0;
	const uint32_t w = picture ? call_virtual(c, picture, 0xd8) : 0;
	call_method(c, civ3_surface_copy_same_area, back, {surface_of(self), 0x42, 0, w - 0x42, h});
	trade_draw_heading(c, self);
	trade_draw_resources(c, self);
	trade_draw_connected(c, self);
	trade_draw_unconnected(c, self);
	trade_draw_civs(c, self);
	trade_arrange(c, self);
	call_method(c, civ3_advisor_draw, self);
}

void trade_draw_heading(rc::Cpu& c, uint32_t self) {
	// The heading's rectangle, where the original's frame has it.
	constexpr uint32_t depth = 0x20;
	const uint32_t rect = c.esp - 0x10;
	const uint32_t font = call_at(c, depth, civ3_font_get, {0x18, 0, 0});
	method_at(c, depth, civ3_surface_set_font, surface_of(self), {font, 0, 0, 0});
	virtual_at(c, depth, rd(c, globals::jgl), rgb565_slot);
	method_at(c, depth, civ3_surface_set_style0, surface_of(self), {0x80000000, ~0u, 2, 2});
	clear_temp(c);
	append_guest(c, temp(), self + F::heading);
	rc::wr32(c.mem, rect, 0xf7);
	rc::wr32(c.mem, rect + 4, 0x15);
	rc::wr32(c.mem, rect + 8, 0x309);
	rc::wr32(c.mem, rect + 0xc, 0x2f);
	call_at(c, depth, civ3_text_spread, {temp(), 0x104, 0x20, 2});
	const uint32_t back = globals::advisors + Form::surface_at, picture = rd(c, back + 4);
	const uint32_t w = picture ? virtual_at(c, depth, picture, 0xd8) : 0;
	method_at(c, depth, civ3_surface_copy_same_area, back, {surface_of(self), 0, 0x15, w, 0x1a});
	method_at(c, depth, civ3_surface_draw_text_in_rect, surface_of(self), {temp(), rect, temp_length(c)});
}

void trade_draw_resources(rc::Cpu& c, uint32_t self) {
	small_font(c, self, 0xc);
	clear_temp(c);
	append_guest(c, temp(), call_method(c, civ3_player_civ_formal_name, me(c).addr));
	append(c, temp(), " - ");
	append_guest(c, temp(), self + F::line_list);
	draw_temp(c, self, rdi(c, self + F::received_box) + 0xf, rdi(c, self + F::received_box + 4) - 0xf);
	clear_temp(c);
	trade_draw_received(c, self);
	trade_draw_spare(c, self);
	trade_draw_unused(c, self);
}

void trade_draw_connected(rc::Cpu& c, uint32_t self) {
	const uint32_t font = call(c, civ3_font_get, {0xc, 0, 0});
	call_method(c, civ3_surface_set_font, surface_of(self), {font, 0, 0, 0});
	const uint32_t colour = rgb565(c) == 1 ? 0x80001bc5 : 0x80000de5;
	call_method(c, civ3_surface_set_style0, surface_of(self), {colour, ~0u, 2, 2});
	clear_temp(c);
	append_guest(c, temp(), self + F::connected);
	draw_temp(c, self, 0x60, 0x151);
	clear_temp(c);
	auto skip = rdi(c, self + F::offset_connected);
	int32_t y = 0x16f, shown = 0;
	for (int32_t k = 0; k <= rdi(c, globals::game + city_last); ++k) {
		const uint32_t city = city_at(c, k);
		if (!city || !mine(c, city) || !reaches(c, city)) continue;
		if (skip) {
			--skip;
			continue;
		}
		if (shown > 0x12) return;
		append_guest(c, temp(), city + city_name);
		fit(c, self, 0xa0);
		draw_temp(c, self, 0x60, y);
		y += 0x10;
		++shown;
		clear_temp(c);
	}
}

void trade_draw_unconnected(rc::Cpu& c, uint32_t self) {
	auto skip = rdi(c, self + F::offset_unconnected);
	small_font(c, self, 0xc);
	clear_temp(c);
	red_text(c, self);
	append(c, temp(), " ");
	append_guest(c, temp(), self + F::unconnected);
	draw_temp(c, self, 0x123, 0x151);
	call_method(c, civ3_surface_text_width, surface_of(self), {temp()});
	clear_temp(c);
	int32_t shown = 0;
	uint32_t box = self + F::city_boxes;
	for (int32_t k = 0; k <= rdi(c, globals::game + city_last); ++k) {
		const uint32_t city = city_at(c, k);
		if (!city || !mine(c, city) || reaches(c, city)) continue;
		if (skip) {
			--skip;
			continue;
		}
		if (shown < 7) {
			append_guest(c, temp(), city + city_name);
			fit(c, self, 0x50);
			draw_temp(c, self, rdi(c, box) + 0xf, rdi(c, box + 4) + 0x11);
			clear_temp(c);
			trade_draw_city_goods(c, self, box, city);
		}
		++shown;
		box += 0x10;
	}
}

void trade_draw_civs(rc::Cpu& c, uint32_t self) {
	auto skip = rdi(c, self + F::offset_civs);
	for (uint32_t k = 0; k < 0x23; ++k) rc::wr32(c.mem, self + F::civ_ids + k * 4, ~0u);
	small_font(c, self, 0xc);
	clear_temp(c);
	const int32_t partners = count_trades(c);
	const auto routes = static_cast<int32_t>(direct<trade_count_routed>(c, self));
	const auto none = static_cast<int32_t>(direct<trade_count_no_route>(c, self));
	const auto box = [&](int32_t n) { return self + F::civ_boxes + u32(n) * 0x10; };
	const auto label = [&](uint32_t text, int32_t n) {
		append_guest(c, temp(), self + text);
		draw_temp(c, self, rdi(c, box(n)) + 10, rdi(c, box(n) + 4) + 0x11);
	};
	const auto black = [&] {
		rgb565(c);
		call_method(c, civ3_surface_set_style0, surface_of(self), {0x80000000, ~0u, 2, 2});
	};
	if (partners == 0 && routes == 0 && none == 0) {
		label(F::no_partners, 0);
		clear_temp(c);
	}
	int32_t n = 0;
	if (partners > 0 || routes > 0) {
		if (skip == 0) {
			red_text(c, self);
			label(F::trading, 0);
			n = 1;
			black();
		} else {
			--skip;
		}
	}
	// A civilization listed: one the player has met, or any in debug mode.
	const auto pass = [&](auto&& wanted) {
		each_other(c, [&](int32_t p) {
			if (!listed(c, p)) return;
			if (n >= 8 || !wanted(p)) return;
			if (skip) {
				--skip;
				return;
			}
			trade_draw_civ(c, self, box(n), p);
			rc::wr32(c.mem, self + F::civ_ids + u32(n) * 4, u32(p));
			++n;
		});
	};
	pass([&](int32_t p) { return trades(c, p); });
	pass([&](int32_t p) { return routed(c, p) && !trades(c, p); });
	if (n < 8 && none > 0) {
		red_text(c, self);
		label(F::no_route_heading, n);
		++n;
		black();
	}
	pass([&](int32_t p) { return !routed(c, p); });
}

namespace {

// Each area under the point told of it, with `pressed`; what the last says.
bool explain(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, uint32_t pressed) {
	const auto inside = [&](uint32_t box) {
		return x >= rdi(c, self + box) && x <= rdi(c, self + box + 8) && y <= rdi(c, self + box + 0xc) && y >= rdi(c, self + box + 4);
	};
	bool said = false;
	const auto tell = [&](rc::HostFn fn) {
		said = static_cast<uint8_t>(call_method(c, fn, self, {u32(x), u32(y), pressed})) != 0;
	};
	if (inside(F::received_box)) tell(civ3_trade_explain_received);
	if (inside(F::spare_box)) tell(civ3_trade_explain_spare);
	if (inside(F::unused_box)) tell(civ3_trade_explain_unused);
	for (uint32_t k = 0; k < 8; ++k)
		if (inside(F::city_boxes + k * 0x10)) tell(civ3_trade_explain_city);
	for (uint32_t k = 0; k < 8; ++k)
		if (inside(F::civ_boxes + k * 0x10)) tell(civ3_trade_explain_civ);
	return said;
}

} // namespace

namespace {

// What an explanation shows: its tip's rectangle and text, and the label it
// starts with.
constexpr uint32_t tip_rect = 0x2b1c, tip_text = 0x2124;

// The Civilopedia opened at a resource's entry, the tip hidden first.
void open_resource(rc::Cpu& c, int32_t good) {
	call(c, civ3_tooltip_hide);
	const int32_t section = direct<resource_pedia_section>(c, good);
	const uint32_t link = call_method(c, civ3_civilopedia_link, globals::civilopedia, {u32(good), u32(section)});
	call_method(c, civ3_civilopedia_show_entry, globals::civilopedia, {link, 1});
}

// The tip of the item under the pointer at (x, y), its rectangle
// invalidated, then the text `text` makes (sprintf's, in the caller's
// frame, whose address it gives), its row kept at `kept_at`; the calls go
// below the caller's frame, `depth`, which may hold the text.
template <class Text>
void show_tip(rc::Cpu& c, uint32_t depth, uint32_t self, uint32_t kept_at, int32_t row, int32_t x, int32_t y, Text&& text) {
	const uint32_t rect = self + tip_rect;
	rc::wr32(c.mem, rect, u32(x - 0x14));
	rc::wr32(c.mem, rect + 4, u32(y));
	rc::wr32(c.mem, rect + 8, u32(x));
	rc::wr32(c.mem, rect + 0xc, u32(y + 10));
	method_at(c, depth, civ3_window_invalidate, self, {rect});
	const uint32_t made = text();
	rc::wr8(c.mem, self + tip_text, 0);
	copy_str(c, self + tip_text, made);
	method_at(c, depth, civ3_window_show_tip, self, {self + tip_text, rect});
	rc::wr32(c.mem, kept_at, u32(row));
}

// The city cursor, where the preferences' 0x80000 has it, once; the call
// goes below the caller's frame.
void city_cursor(rc::Cpu& c, uint32_t depth, uint32_t self) {
	if (!(the_game(c).preferences() & 0x80000) || rc::rd8(c.mem, self + F::cursor_set)) return;
	method_at(c, depth, civ3_window_set_cursor_image, self,
	            {globals::city_cursor, rd(c, globals::city_cursor_x), rd(c, globals::city_cursor_y)});
	rc::wr8(c.mem, self + F::cursor_set, 1);
}

// The pointer's sound over an item.
void pointer_sound(rc::Cpu& c) {
	if (call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {globals::str_mouseoverright});
}

// A block of the heap of a flag per good, cleared.
uint32_t good_flags(rc::Cpu& c) {
	const uint32_t goods = rd(c, globals::scenario_good_count);
	if (!goods) return 0;
	const uint32_t block = call(c, civ3_operator_new, {goods});
	std::memset(civ3::ptr(c, block), 0, goods);
	return block;
}

} // namespace

bool trade_explain_received(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, bool pressed) {
	const uint32_t used = good_flags(c);
	const auto done = [&](bool said) {
		call(c, civ3_operator_delete, {used});
		return said;
	};
	const Player p = me(c);
	const uint32_t capital = city_at(c, p.capital());
	const int32_t left = rdi(c, self + F::received_box);
	int32_t row = left + 0x46, total = 0;
	for (int32_t g = 0; g < rdi(c, globals::scenario_good_count); ++g) {
		if (!static_cast<uint8_t>(call_method(c, civ3_player_uses_received_resource, me(c).addr, {u32(g)}))) continue;
		rc::wr8(c.mem, used + u32(g), 1);
		total += 1 + rc::rd8(c.mem, rd(c, me(c).addr + player_received) + u32(g));
	}
	const int32_t step = icon_step(total, rdi(c, self + F::received_box + 8) - left, 0x46);
	const Map map = the_map(c);
	// The distance of the city nearest the tile, kept from one tile to
	// the next until a row passes.
	int32_t nearest = 0x5f5e0ff;
	for (int32_t g = 0; g < rdi(c, globals::scenario_good_count); ++g) {
		if (!rc::rd8(c.mem, used + u32(g))) continue;
		int32_t offers = static_cast<int32_t>(call_method(c, civ3_player_count_resource_offers, me(c).addr, {u32(g)}));
		// The player's tiles of the good on the trade network: each past
		// those it offers away is a row of the city nearest it.
		for (uint32_t i = 0; i < map.tile_count(); ++i) {
			const Tile t = map::tile(c, map, static_cast<int32_t>(i));
			const uint32_t owner = tile::has_colony(c, t) ? call_virtual(c, t.addr, Tile::building_owner)
			                                              : call_virtual(c, t.addr, Tile::get_territory) & 0xff;
			if (!owner || owner != rd(c, globals::screen_player) || t.connected_city()[owner] == -1) continue;
			const auto good = static_cast<int32_t>(call_method(c, civ3_tile_resource_visible_to, t.addr, {owner}));
			if (good == -1 || good >= rdi(c, globals::scenario_good_count) ||
			    !biq::resource::is_tradable(c, Ptr<biq::Resource>(c.mem, globals::scenario_goods)[u32(good)]) || good != g)
				continue;
			const auto half = static_cast<int32_t>(map.width() >> 1);
			const auto index = static_cast<int32_t>(i & 0xffff);
			const uint32_t ty = u32(index / half) & 0xffff, tx = (u32(index / half & 1) + u32(index % half) * 2) & 0xffff;
			if (!static_cast<uint8_t>(call_method(c, civ3_trade_net_tile_connected, globals::trade_net, {capital, tx, ty})))
				continue;
			if (offers) {
				--offers;
				continue;
			}
			uint32_t city = 0;
			for (int32_t k = 0; k <= rdi(c, globals::game + city_last); ++k) {
				const uint32_t at = city_at(c, k);
				if (!at || !mine(c, at)) continue;
				const int32_t dx = static_cast<int32_t>(tx) - Field<int16_t>(c.mem, at + 0x24).get();
				const int32_t dy = static_cast<int32_t>(ty) - Field<int16_t>(c.mem, at + 0x26).get();
				if (dy * dy + dx * dx < nearest) {
					city = at;
					nearest = dy * dy + dx * dx;
				}
			}
			if (city && x > row && x < row + step - 5) {
				if (pressed) {
					open_resource(c, g);
					return done(true);
				}
				if (rdi(c, self + F::hover + 4) != row) {
					show_tip(c, 0x13c, self, self + F::hover + 4, row, x, y, [&] {
						// Where the original's frame has it, below which the calls go.
						const uint32_t text = c.esp - 0x100;
						civ3::crt::format(c, text, globals::str_two_texts, civ3::crt::string_arg(c, self + 0x1800), civ3::crt::string_arg(c, city + city_name));
						return text;
					});
					city_cursor(c, 0x13c, self);
					pointer_sound(c);
				}
				return done(true);
			}
			row += step;
			nearest = 0x98967f;
		}
	}
	return done(false);
}

bool trade_explain_spare(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, bool pressed) {
	const uint32_t spare = good_flags(c);
	const auto done = [&](bool said) {
		call(c, civ3_operator_delete, {spare});
		return said;
	};
	const auto count = [&](int32_t g) {
		return static_cast<int32_t>(call_method(c, civ3_player_count_resource_spare, me(c).addr, {u32(g)}));
	};
	const int32_t left = rdi(c, self + F::spare_box);
	int32_t row = left + 0x46, total = 0;
	for (int32_t g = 0; g < rdi(c, globals::scenario_good_count); ++g) {
		if (!count(g)) continue;
		rc::wr8(c.mem, spare + u32(g), 1);
		total += count(g);
	}
	const int32_t step = icon_step(total, rdi(c, self + F::spare_box + 8) - left, 0x46);
	for (int32_t g = 0; g < rdi(c, globals::scenario_good_count); ++g) {
		if (!rc::rd8(c.mem, spare + u32(g))) continue;
		// Each copy to spare a row; over one, the first other in the game
		// that buys the good of the player (a deal's item of kind 5 or 6)
		// and not yet passed in the row.
		bool passed[32] = {};
		for (int32_t k = 0; k < count(g); ++k) {
			for (int32_t q = 1; q < 32; ++q) {
				const Player them = player(c, u32(q));
				if (!(the_game(c).player_bits() & (1u << (u32(them.id()) & 31))) || q == rdi(c, globals::screen_player)) continue;
				if (!static_cast<uint8_t>(call_method(c, civ3_player_trades_resource_with, them.addr, {rd(c, globals::screen_player)})))
					continue;
				for (uint32_t node = rd(c, them.addr + player_deals + rd(c, globals::screen_player) * 0x10); node;
				     node = rd(c, node + 0x10)) {
					const uint32_t kind = rd(c, node + 4);
					if ((kind != 5 && kind != 6) || rdi(c, node + 8) != g) continue;
					if (!passed[q] && x > row && x < row + step - 5) {
						if (pressed) open_resource(c, g);
						if (rdi(c, self + F::hover + 8) != row) {
							show_tip(c, 0x148, self, self + F::hover + 8, row, x, y, [&] {
								// Where the original's frame has it, below which the calls go.
								const uint32_t text = c.esp - 0x100;
								const uint32_t good = rd(c, globals::scenario_goods) + u32(g) * resource_record + 4;
								const uint32_t name = call_method(c, civ3_player_civ_formal_name, them.addr);
								civ3::crt::format(c, text, globals::str_good_and_civ,
									civ3::crt::string_arg(c, self + 0x1904),
									civ3::crt::string_arg(c, good),
									civ3::crt::string_arg(c, name));
								return text;
							});
							pointer_sound(c);
						}
						city_cursor(c, 0x148, self);
						return done(true);
					}
					passed[q] = true;
				}
			}
			row += step;
		}
	}
	return done(false);
}

bool trade_explain_unused(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, bool pressed) {
	const uint32_t offered = good_flags(c);
	const auto done = [&](bool said) {
		call(c, civ3_operator_delete, {offered});
		return said;
	};
	const auto count = [&](int32_t g) {
		return static_cast<int32_t>(call_method(c, civ3_player_count_resource_offers, me(c).addr, {u32(g)}));
	};
	const int32_t left = rdi(c, self + F::unused_box);
	int32_t row = left + 0x46, total = 0;
	for (int32_t g = 0; g < rdi(c, globals::scenario_good_count); ++g) {
		if (!count(g)) continue;
		rc::wr8(c.mem, offered + u32(g), 1);
		total += count(g);
	}
	const int32_t step = icon_step(total, rdi(c, self + F::unused_box + 8) - left, 0x46);
	for (int32_t g = 0; g < rdi(c, globals::scenario_good_count); ++g) {
		if (!rc::rd8(c.mem, offered + u32(g))) continue;
		// Each offer a row; over one, the first other in the game that the
		// player sells the good to (its deal's item of kind 5 or 6) not yet
		// passed, where as many as the row's number are passed in turn.
		bool passed[32] = {};
		for (int32_t k = 0; k < count(g);) {
			int32_t left_to_pass = ++k;
			for (int32_t q = 1; q < 32; ++q) {
				const Player them = player(c, u32(q));
				if (!(the_game(c).player_bits() & (1u << (u32(them.id()) & 31))) || q == rdi(c, globals::screen_player)) continue;
				if (!static_cast<uint8_t>(call_method(c, civ3_player_trades_resource_with, me(c).addr, {u32(q)}))) continue;
				for (uint32_t node = rd(c, me(c).addr + player_deals + u32(q) * 0x10); node; node = rd(c, node + 0x10)) {
					const uint32_t kind = rd(c, node + 4);
					if ((kind != 5 && kind != 6) || rdi(c, node + 8) != g) continue;
					if (!passed[q] && x > row && x < row + step - 5) {
						if (pressed) open_resource(c, g);
						if (rdi(c, self + F::hover + 0xc) != row) {
							show_tip(c, 0x150, self, self + F::hover + 0xc, row, x, y, [&] {
								// Where the original's frame has it, below which the calls go.
								const uint32_t text = c.esp - 0x100;
								const uint32_t good = rd(c, globals::scenario_goods) + u32(g) * resource_record + 4;
								const uint32_t name = call_method(c, civ3_player_civ_formal_name, them.addr);
								civ3::crt::format(c, text, globals::str_three_texts,
									civ3::crt::string_arg(c, good),
									civ3::crt::string_arg(c, self + 0x16fc),
									civ3::crt::string_arg(c, name));
								return text;
							});
							pointer_sound(c);
						}
						city_cursor(c, 0x150, self);
						return done(true);
					}
					if (left_to_pass) {
						--left_to_pass;
						passed[q] = true;
					}
				}
			}
			row += step;
		}
	}
	return done(false);
}

bool trade_explain_city(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, bool pressed) {
	// The rows of the player's cities off the network, past those scrolled
	// by, 0x2c apart: a row's top and its line's bottom.
	int32_t skip = rdi(c, self + F::offset_unconnected);
	int32_t top = rdi(c, self + F::city_boxes + 4) + 5, bottom = rdi(c, self + F::city_boxes + 4) + 0x25;
	for (int32_t k = 0; k <= rdi(c, globals::game + city_last); ++k) {
		const uint32_t city = city_at(c, k);
		if (!city || !mine(c, city) || reaches(c, city)) continue;
		if (skip) {
			--skip;
			continue;
		}
		if (y <= bottom - 0x16 || y >= bottom) {
			top += 0x2c;
			bottom += 0x2c;
			continue;
		}
		// Whether it is on its capital's landmass.
		const Map map = the_map(c);
		const auto tile_of = [&](uint32_t at) {
			const uint32_t tx = rc::rd16(c.mem, at + 0x24), ty = rc::rd16(c.mem, at + 0x26);
			return map::tile(c, map, static_cast<int32_t>((u32(map.width() >> 1) * ty + (tx >> 1)) & 0xffff));
		};
		const Tile capital = tile_of(city_at(c, me(c).capital())), here = tile_of(city);
		const auto landmass = [&](Tile t) { return static_cast<int16_t>(call_virtual(c, t.addr, Tile::get_landmass)); };
		const int16_t its = landmass(here);
		const bool shared = landmass(capital) == its;
		if (pressed) {
			call(c, civ3_tooltip_hide);
			call_method(c, civ3_civilopedia_open, globals::civilopedia, {globals::str_gcon_trade, 1});
			return true;
		}
		// Where the original's frame has it, below which the calls go.
		const uint32_t text = c.esp - 0x100;
		civ3::crt::format(c, text, globals::str_four_texts,
			civ3::crt::string_arg(c, self + 0x15f8),
			civ3::crt::string_arg(c, self + (shared ? 0x13f0 : 0x14f4)),
			civ3::crt::string_arg(c, self + 0x16fc),
			civ3::crt::string_arg(c, city + city_name));
		if (rdi(c, self + F::hover + 0x10) != top) {
			show_tip(c, 0x11c, self, self + F::hover + 0x10, top, x, y, [&] { return text; });
			pointer_sound(c);
		}
		city_cursor(c, 0x11c, self);
		return true;
	}
	return false;
}

bool trade_explain_civ(rc::Cpu& c, uint32_t self, int32_t x, int32_t y, bool pressed) {
	// The tips' text, where the original's frame has it; the calls go below
	// its frame.
	constexpr uint32_t depth = 0x124;
	const uint32_t text = c.esp - 0x100;
	const uint32_t capital = city_at(c, me(c).capital());
	// The box under the pointer of the eight, or -1, and who it shows (from
	// the list's first, or past those scrolled by).
	const auto box_at = [&]() -> int32_t {
		for (int32_t k = 0; k < 8; ++k) {
			const uint32_t box = self + F::civ_boxes + u32(k) * 0x10;
			if (x >= rdi(c, box) && x <= rdi(c, box + 8) && y <= rdi(c, box + 0xc) && y >= rdi(c, box + 4)) return k;
		}
		return -1;
	};
	const auto civ = [&](int32_t k) { return rdi(c, self + F::civ_ids + u32(k) * 4); };
	const int32_t k = box_at();
	const int32_t over = k == -1 ? -1 : civ(k);
	if (over != rdi(c, self + F::hover)) {
		rc::wr32(c.mem, self + F::hover, u32(over));
		if (over != -1 && call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {globals::str_mouseoverdoubleclick});
	}
	if (k != -1 && over > 0 && !routed(c, over)) {
		// Why there is no route: a war, an embargo either way, or the two
		// capitals' landmasses.
		const Player them = player(c, u32(over));
		const uint32_t theirs = city_at(c, them.capital());
		if (!theirs) return true;
		const auto noun = [&] { return call_method(c, civ3_player_civ_noun, them.addr); };
		const auto arrow = [&] {
			method_at(c, depth, civ3_window_set_cursor, self, {0x7f00});
			rc::wr8(c.mem, self + F::cursor_set, 0);
		};
		if (me(c).at_war()[u32(over)]) {
			civ3::crt::format(c, text, globals::str_two_texts_exclaimed, civ3::crt::string_arg(c, self + 0x1a08), civ3::crt::string_arg(c, noun()));
			arrow();
		} else if (me(c).embargoes()[u32(over)]) {
			civ3::crt::format(c, text, globals::str_two_texts, civ3::crt::string_arg(c, self + 0x1b0c), civ3::crt::string_arg(c, noun()));
			arrow();
		} else if (them.embargoes()[rd(c, globals::screen_player)]) {
			civ3::crt::format(c, text, globals::str_two_texts, civ3::crt::string_arg(c, noun()), civ3::crt::string_arg(c, self + 0x1c10));
			arrow();
		} else {
			const Map map = the_map(c);
			const auto tile_of = [&](uint32_t at) {
				const uint32_t tx = rc::rd16(c.mem, at + 0x24), ty = rc::rd16(c.mem, at + 0x26);
				return map::tile(c, map, static_cast<int32_t>((u32(map.width() >> 1) * ty + (tx >> 1)) & 0xffff));
			};
			const Tile ours = tile_of(capital), there = tile_of(theirs);
			const auto landmass = [&](Tile t) { return static_cast<int16_t>(call_virtual(c, t.addr, Tile::get_landmass)); };
			const int16_t our_landmass = landmass(ours);
			const bool shared = our_landmass == landmass(there);
			if (pressed) {
				call(c, civ3_tooltip_hide);
				call_method(c, civ3_civilopedia_open, globals::civilopedia, {globals::str_gcon_trade, 1});
				return true;
			}
			civ3::crt::format(c, text, globals::str_four_texts,
				civ3::crt::string_arg(c, self + 0x15f8),
				civ3::crt::string_arg(c, self + (shared ? 0x13f0 : 0x14f4)),
				civ3::crt::string_arg(c, self + 0x16fc),
				civ3::crt::string_arg(c, theirs + city_name));
			city_cursor(c, depth, self);
		}
		if (rdi(c, self + F::hover + 0x18) == over || pressed) return true;
		show_tip(c, depth, self, self + F::hover + 0x18, over, x, y, [&] { return text; });
		return true;
	}
	// One with a route: the goods it can sell the player, an icon's step
	// along.
	if (k == -1) return false;
	const int32_t other = civ(k + rdi(c, self + F::offset_civs));
	if (other == -1 || !routed(c, other)) return false;
	const Player them = player(c, u32(other));
	const auto sells = [&](int32_t g) {
		return static_cast<uint8_t>(call_method(c, civ3_player_can_export, them.addr, {rd(c, globals::screen_player), u32(g), 1, 1, 1})) != 0;
	};
	const int32_t left = rdi(c, self + F::civ_boxes);
	int32_t total = 0;
	for (int32_t g = 0; g < rdi(c, globals::scenario_good_count); ++g) total += sells(g);
	const int32_t step = icon_step(total, rdi(c, self + F::civ_boxes + 8) - left, 0x5a);
	int32_t row = left + 0x5a;
	for (int32_t g = 0; g < rdi(c, globals::scenario_good_count); ++g) {
		if (!sells(g)) continue;
		if (x > row && x < row + step && rdi(c, self + F::hover + 0x14) != row) {
			if (pressed) {
				open_resource(c, g);
				return true;
			}
			const uint32_t good = rd(c, globals::scenario_goods) + u32(g) * resource_record + 4;
			const uint32_t name = call_method(c, civ3_player_civ_formal_name, them.addr);
			civ3::crt::format(c, text, globals::str_good_and_civ,
				civ3::crt::string_arg(c, self + 0x1904),
				civ3::crt::string_arg(c, good),
				civ3::crt::string_arg(c, name));
			show_tip(c, depth, self, self + F::hover + 0x14, row, x, y, [&] { return text; });
			city_cursor(c, depth, self);
		}
		row += step;
	}
	return true;
}

void trade_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	call_method(c, civ3_advisor_click, self, {u32(x), u32(y)});
	explain(c, self, x, y, 0);
}

void trade_right_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) { explain(c, self, x, y, 1); }

namespace {

// `count` icons from x, squeezed to the box, each drawn by `draw` once
// shadowed and once over the shadows.
int32_t sum_goods(rc::Cpu& c, auto&& of) {
	int32_t total = 0;
	for (int32_t g = 0; g < rdi(c, globals::scenario_good_count); ++g) total += of(u32(g));
	return total;
}

} // namespace

void trade_draw_received(rc::Cpu& c, uint32_t self) {
	const int32_t left = rdi(c, self + F::received_box);
	append_guest(c, temp(), self + F::received);
	draw_temp(c, self, left + 0xf, rdi(c, self + F::received_box + 4) + 0x1d);
	clear_temp(c);
	const int32_t top = rdi(c, self + F::received_box + 4) + 10;
	const auto used = [&](uint32_t g) { return static_cast<uint8_t>(call_method(c, civ3_player_uses_received_resource, me(c).addr, {g})) != 0; };
	const auto extra = [&](uint32_t g) { return static_cast<int32_t>(rc::rd8(c.mem, rd(c, me(c).addr + player_received) + g)); };
	const int32_t total = sum_goods(c, [&](uint32_t g) { return used(g) ? 1 + extra(g) : 0; });
	const int32_t step = icon_step(total, rdi(c, self + F::received_box + 8) - left, 0x46);
	int32_t x = left + 0x37;
	sum_goods(c, [&](uint32_t g) {
		if (used(g))
			for (int32_t k = 0; k < extra(g) + 1; ++k, x += step) draw_shadow(c, self, g, x, top);
		return 0;
	});
	x = left + 0x37;
	sum_goods(c, [&](uint32_t g) {
		if (used(g))
			for (int32_t k = 0; k < extra(g) + 1; ++k, x += step) {
				draw_icon(c, self, g, x, top);
				draw_shadow(c, self, g, x, top);
			}
		return 0;
	});
}

namespace {

// The spare and the unused goods' lists: the label, then a count of each,
// the second pass from the first box's left, as the original has it.
void draw_counted(rc::Cpu& c, uint32_t self, uint32_t box, uint32_t text, int32_t label_y, rc::HostFn counter) {
	const int32_t left = rdi(c, self + box), up = rdi(c, self + box + 4);
	append_guest(c, temp(), self + text);
	draw_temp(c, self, left + 0xf, up + label_y);
	clear_temp(c);
	const int32_t top = up + 5;
	const auto count = [&](uint32_t g) { return static_cast<int32_t>(call_method(c, counter, me(c).addr, {g})); };
	const int32_t total = sum_goods(c, count);
	const int32_t step = icon_step(total, rdi(c, self + box + 8) - left, 0x46);
	int32_t x = left + 0x37;
	sum_goods(c, [&](uint32_t g) {
		for (int32_t k = count(g); k > 0; --k, x += step) draw_shadow(c, self, g, x, top);
		return 0;
	});
	x = rdi(c, self + F::received_box) + 0x37;
	sum_goods(c, [&](uint32_t g) {
		for (int32_t k = count(g); k > 0; --k, x += step) draw_icon(c, self, g, x, top);
		return 0;
	});
}

} // namespace

void trade_draw_spare(rc::Cpu& c, uint32_t self) { draw_counted(c, self, F::spare_box, F::spare, 0x19, civ3_player_count_resource_spare); }

void trade_draw_unused(rc::Cpu& c, uint32_t self) { draw_counted(c, self, F::unused_box, F::unused, 0x14, civ3_player_count_resource_offers); }

void trade_draw_city_goods(rc::Cpu& c, uint32_t self, uint32_t box, uint32_t city) {
	if (!city) return;
	const auto has = [&](uint32_t g) { return static_cast<uint8_t>(call_method(c, civ3_city_has_resource, city, {g})) != 0; };
	const int32_t left = rdi(c, box), top = rdi(c, box + 4) - 4;
	const int32_t total = sum_goods(c, [&](uint32_t g) { return has(g) ? 1 : 0; });
	const int32_t step = icon_step(total, rdi(c, box + 8) - left, 0x5a);
	int32_t x = left + 0x5a;
	sum_goods(c, [&](uint32_t g) {
		if (has(g)) {
			draw_shadow(c, self, g, x, top);
			x += step;
		}
		return 0;
	});
	x = left + 0x5a;
	sum_goods(c, [&](uint32_t g) {
		if (has(g)) {
			draw_icon(c, self, g, x, top);
			x += step;
		}
		return 0;
	});
}

void trade_draw_civ(rc::Cpu& c, uint32_t self, uint32_t box, int32_t other) {
	const Player them = player(c, u32(other));
	const uint32_t font = call(c, civ3_font_get, {0xc, 0, 0});
	rgb565(c);
	call_method(c, civ3_surface_set_style0, surface_of(self), {0x80000000, ~0u, 2, 2});
	clear_temp(c);
	append_guest(c, temp(), call_method(c, civ3_player_civ_formal_name, them.addr));
	fit(c, self, 0x50);
	const int32_t left = rdi(c, box), up = rdi(c, box + 4);
	call_method(c, civ3_surface_draw_text_at, surface_of(self), {font, temp(), u32(left + 10), u32(up + 0x11), temp_length(c)});
	clear_temp(c);
	const auto sells = [&](uint32_t g) {
		return static_cast<uint8_t>(call_method(c, civ3_player_can_export, them.addr, {rd(c, globals::screen_player), g, 1, 1, 1})) != 0;
	};
	const int32_t total = sum_goods(c, [&](uint32_t g) { return sells(g) ? 1 : 0; });
	const int32_t step = icon_step(total, rdi(c, box + 8) - left, 0x5a);
	int32_t x = left + 0x5a;
	sum_goods(c, [&](uint32_t g) {
		if (sells(g)) {
			draw_shadow(c, self, g, x, up - 7);
			x += step;
		}
		return 0;
	});
	x = left + 0x5a;
	sum_goods(c, [&](uint32_t g) {
		if (sells(g)) {
			draw_icon(c, self, g, x, up - 7);
			x += step;
		}
		return 0;
	});
}

void trade_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	call_method(c, civ3_advisor_mouse_move, self, {u32(x), u32(y)});
	const bool said = explain(c, self, x, y, 0);
	if (!said)
		for (uint32_t k = 0; k < 7; ++k) rc::wr32(c.mem, self + F::hover + k * 4, ~0u);
	const bool taken = static_cast<uint8_t>(call_method(c, civ3_advisors_hover_tabs, globals::advisors, {u32(x), u32(y)})) != 0;
	if (taken || said) return;
	call(c, civ3_tooltip_hide);
	if (!rc::rd8(c.mem, self + F::cursor_set)) return;
	call_method(c, civ3_window_set_cursor, self, {0x7f00});
	rc::wr8(c.mem, self + F::cursor_set, 0);
}

void trade_scrolled(rc::Cpu& c, uint32_t self, int32_t which, int32_t position) {
	static constexpr uint32_t offsets[3] = {F::offset_civs, F::offset_unconnected, F::offset_connected};
	if (which >= 0 && which < 3) rc::wr32(c.mem, self + offsets[which], u32(position));
	call_virtual(c, self, Window::refresh);
}

void trade_double_click(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	const auto box = [&](uint32_t k) { return self + F::civ_boxes + k * 0x10; };
	const auto inside = [&](uint32_t k) {
		return x >= rdi(c, box(k)) && x <= rdi(c, box(k) + 8) && y <= rdi(c, box(k) + 0xc) && y >= rdi(c, box(k) + 4);
	};
	const auto first = [&]() -> int32_t {
		for (uint32_t k = 0; k < 8; ++k)
			if (inside(k)) return rdi(c, self + F::civ_ids + k * 4);
		return -1;
	};
	for (uint32_t k = 0; k < 8; ++k) {
		if (!inside(k)) continue;
		if (first() == -1 || rc::rd8(c.mem, globals::diplomacy_form_open)) continue;
		rc::wr8(c.mem, self + F::busy, 1);
		call_virtual(c, rd(c, self + offsetof(WindowLayout, parent)), Window::close);
		call_method(c, civ3_diplomacy_form_do_diplomacy, globals::diplomacy_form, {~0u, 0, u32(first()), 1, 0, 0, 0, 0});
		rc::wr8(c.mem, self + F::busy, 0);
	}
}

void trade_wheel(rc::Cpu& c, uint32_t self, int32_t delta, int32_t x, int32_t y) {
	call(c, civ3_tooltip_hide);
	const int32_t d = delta > 0 ? -1 : delta < 0 ? 1 : 0;
	if (y > 0x299 || y < 0x157) return;
	if (x >= 0 && x <= 0xf4) {
		const int32_t count = count_cities(c, true), to = rdi(c, self + F::offset_connected) + d;
		if (to < 0 || to > count - 0x13) return;
		rc::wr32(c.mem, self + F::offset_connected, u32(to));
		call_virtual(c, self, Window::refresh);
	} else if (x >= 0x100 && x <= 0x216) {
		// The count is of the cities on the network here too, and the limit
		// tests where the list was.
		const int32_t count = count_cities(c, true), now = rdi(c, self + F::offset_unconnected);
		if (now + d < 0 || now > count - 7) return;
		rc::wr32(c.mem, self + F::offset_unconnected, u32(now + d));
		call_virtual(c, self, Window::refresh);
	} else if (x >= 0x22c && x <= 0x3c0) {
		if (rdi(c, self + F::offset_civs) + d < 0) return;
		const auto routes = [&] { return static_cast<int32_t>(direct<trade_count_routed>(c, self)); };
		const auto none = [&] { return static_cast<int32_t>(direct<trade_count_no_route>(c, self)); };
		const int32_t a = routes() < 1 ? routes() : 1;
		const int32_t b = none() < 1 ? none() : 1;
		const int32_t partners = count_trades(c);
		const int32_t to = rdi(c, self + F::offset_civs) + d;
		const int32_t n = none();
		const int32_t r = routes();
		if (to > b + a + n + partners + r - 7) return;
		rc::wr32(c.mem, self + F::offset_civs, u32(to));
		call_virtual(c, self, Window::refresh);
	}
}

uint8_t trade_busy(rc::Cpu& c, uint32_t self) { return rc::rd8(c.mem, self + F::busy); }

// The advisors' base, a button (0x22e8), its regions' table (0x2b2c) and
// three scroll bars, and its vtables; the six dwords at 0x22c8 none.
namespace {
constexpr uint32_t trade_button_at = 0x22e8, trade_table_at = 0x2b2c, trade_bars[3] = {0x2b8c, 0x3f4c, 0x530c};
} // namespace
uint32_t trade_construct(rc::Cpu& c, uint32_t self) {
	construct_advisor_base(c, self);
	construct_button(c, self + trade_button_at);
	construct_table(c, self + trade_table_at);
	for (const uint32_t at : trade_bars) construct_scroll_bar(c, self + at);
	for (uint32_t k = 0; k < 6; ++k) rc::wr32(c.mem, self + 0x22c8 + 4 * k, 0xffffffffu);
	set_form_vtables(c, self, globals::trade_advisor_vtable, globals::trade_advisor_part_vtable);
	return self;
}
void trade_destruct(rc::Cpu& c, uint32_t self) {
	set_form_vtables(c, self, globals::trade_advisor_vtable, globals::trade_advisor_part_vtable);
	for (int k = 2; k >= 0; --k) destruct_scroll_bar<true>(c, self + trade_bars[k]);
	destruct_table(c, self + trade_table_at);
	destruct_button_inline(c, self + trade_button_at);
	destruct_advisor_base(c, self);
}

// The trade advisor's words' parameters (trade_advisor_advice): each counts
// what it speaks of, and of those names the one that rand picks (among the
// count's low 16 bits). Their `this` is the trade advisor, which they do
// not read.
namespace {
Player screen_player_of(rc::Cpu& c) { return player(c, rc::rd32(c.mem, globals::screen_player)); }
uint32_t pick(rc::Cpu& c, uint32_t count) {
	const uint32_t n = count & 0xffff;
	return n ? static_cast<uint32_t>(static_cast<int32_t>(call(c, civ3_rand)) % static_cast<int32_t>(n)) & 0xffff : 0;
}
void param_text(rc::Cpu& c, uint32_t index, uint32_t text) { call(c, civ3_text_param_string, {index, text, ~0u, ~0u}); }
// Whether a player is in the game and played by a person.
bool human_in_game(rc::Cpu& c, int32_t p, bool in_game_first) {
	const Game game = the_game(c);
	const uint32_t bit = 1u << (static_cast<uint32_t>(player(c, static_cast<uint32_t>(p)).id().get()) & 31);
	return in_game_first ? (game.player_bits() & bit) && (game.human_players() & bit)
	                     : (game.human_players() & bit) && (game.player_bits() & bit);
}
} // namespace

// TRADEADVICEMORE's good (0x005af690): one the screen player has
// (players::imports_resource) and none of to spare. Whether there is one.
bool trade_advisor_more_advice(rc::Cpu& c, uint32_t) {
	const int32_t goods = static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_good_count));
	const auto wanted = [&](int32_t g) {
		const Player me = screen_player_of(c);
		return direct<players::imports_resource>(c, me, g) && !me.spare_resources()[static_cast<uint32_t>(g)];
	};
	uint32_t count = 0;
	for (int32_t g = 0; g < goods; ++g)
		if (wanted(g)) ++count;
	if (!count) return false;
	uint32_t k = pick(c, count);
	for (int32_t g = 0; g < goods; ++g) {
		if (!wanted(g)) continue;
		if (!k) {
			param_text(c, 0, rc::rd32(c.mem, globals::scenario_goods) + static_cast<uint32_t>(g) * sizeof(biq::ResourceLayout) +
			                     offsetof(biq::ResourceLayout, name));
			return true;
		}
		--k;
	}
	return true;
}

// TRADEADVICEROUTE's civilization (0x005af7b0): one played by a person, in
// the game and in contact, that the screen player has no trade route to.
// The pick walks the players from 1, the count from 0, as the original's
// two loops do. Whether there is one.
bool trade_advisor_route_advice(rc::Cpu& c, uint32_t) {
	const auto candidate = [&](int32_t j) {
		const Game game = the_game(c);
		const uint32_t bit = 1u << (static_cast<uint32_t>(player(c, static_cast<uint32_t>(j)).id().get()) & 31);
		const int32_t me = static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player));
		if (!(game.human_players() & bit) || j == me || !(game.player_bits() & bit)) return false;
		if (!(player(c, static_cast<uint32_t>(me)).contact()[static_cast<uint32_t>(j)] & Player::has_contact)) return false;
		return !direct<players::trade_route_to>(c, player(c, static_cast<uint32_t>(me)), j, true);
	};
	uint32_t count = 0;
	for (int32_t j = 0; j < 32; ++j)
		if (candidate(j)) ++count;
	if (!count) return false;
	uint32_t k = pick(c, count);
	for (int32_t j = 1; j < 32; ++j) {
		if (!candidate(j)) continue;
		if (!k) {
			param_text(c, 0, direct<players::civ_noun>(c, player(c, static_cast<uint32_t>(j))).addr);
			return true;
		}
		--k;
	}
	return true;
}

// TRADEADVICEEMBARGO's two civilizations (0x005af920): one the screen
// player is at war with (its formal name the second parameter) and one it
// may sign an embargo with that one against (players::can_sign_embargo,
// its noun the first), both played by people and in the game. Whether
// there is such a pair.
bool trade_advisor_embargo_advice(rc::Cpu& c, uint32_t) {
	const auto me = [&] { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); };
	const auto enemy = [&](int32_t i) {
		return i != me() && human_in_game(c, i, true) && player(c, static_cast<uint32_t>(me())).at_war()[static_cast<uint32_t>(i)];
	};
	const auto partner = [&](int32_t i, int32_t j) {
		return i != j && j != me() && human_in_game(c, j, false) &&
		       direct<players::can_sign_embargo>(c, player(c, static_cast<uint32_t>(me())), i, j, false);
	};
	uint32_t count = 0;
	for (int32_t i = 0; i < 32; ++i)
		if (enemy(i))
			for (int32_t j = 0; j < 32; ++j)
				if (partner(i, j)) ++count;
	if (!count) return false;
	uint32_t k = pick(c, count);
	for (int32_t i = 0; i < 32; ++i) {
		if (!enemy(i)) continue;
		for (int32_t j = 0; j < 32; ++j) {
			if (!partner(i, j)) continue;
			if (!k) {
				param_text(c, 0, direct<players::civ_noun>(c, player(c, static_cast<uint32_t>(j))).addr);
				param_text(c, 1, direct<players::civ_formal_name>(c, player(c, static_cast<uint32_t>(i))).addr);
				return true;
			}
			--k;
		}
	}
	return true;
}

// TRADEADVICEWEHAVENOTHING's condition (0x005afb80): the screen player has
// none of the goods.
bool trade_advisor_has_nothing(rc::Cpu& c, uint32_t) {
	const int32_t goods = static_cast<int32_t>(rc::rd32(c.mem, globals::scenario_good_count));
	bool none = true;
	for (int32_t g = 0; g < goods; ++g)
		if (direct<players::imports_resource>(c, screen_player_of(c), g)) none = false;
	return none;
}

// The copies of a good `player` has to spare for `other` (0x005afcd0): its
// spare count, where it has the good and may export it to the other.
uint32_t trade_net_resource_amount(rc::Cpu& c, uint32_t, int32_t good, int32_t from, int32_t to) {
	const Player p = player(c, static_cast<uint32_t>(from));
	if (!direct<players::imports_resource>(c, p, good)) return 0;
	if (!direct<players::can_export>(c, p, to, good, true, 1, true)) return 0;
	return p.spare_resources()[static_cast<uint32_t>(good)];
}

uint32_t trade_delete(rc::Cpu& c, uint32_t self, uint32_t flags) {
	direct<trade_destruct>(c, self);
	if (flags & 1) call(c, civ3_operator_delete, {self});
	return self;
}

uint32_t trade_delete_from_surface(rc::Cpu& c, uint32_t surface, uint32_t flags) {
	return trade_delete(c, surface - Form::surface_at, flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(trade_explain_received, civ3::ui::trade_explain_received);
CIV3_ADAPTER(trade_explain_spare, civ3::ui::trade_explain_spare);
CIV3_ADAPTER(trade_explain_unused, civ3::ui::trade_explain_unused);
CIV3_ADAPTER(trade_explain_city, civ3::ui::trade_explain_city);
CIV3_ADAPTER(trade_explain_civ, civ3::ui::trade_explain_civ);
CIV3_ADAPTER(trade_count_routed, civ3::ui::trade_count_routed);
CIV3_ADAPTER(trade_count_no_route, civ3::ui::trade_count_no_route);
CIV3_ADAPTER(trade_advisor_more_advice, civ3::ui::trade_advisor_more_advice);
CIV3_ADAPTER(trade_advisor_route_advice, civ3::ui::trade_advisor_route_advice);
CIV3_ADAPTER(trade_advisor_embargo_advice, civ3::ui::trade_advisor_embargo_advice);
CIV3_ADAPTER(trade_advisor_has_nothing, civ3::ui::trade_advisor_has_nothing);
CIV3_ADAPTER(trade_net_resource_amount, civ3::ui::trade_net_resource_amount);
CIV3_ADAPTER(trade_construct, civ3::ui::trade_construct);
CIV3_ADAPTER(trade_destruct, civ3::ui::trade_destruct);
CIV3_ADAPTER(trade_reset, civ3::ui::trade_reset);
CIV3_ADAPTER(trade_button, civ3::ui::trade_button);
CIV3_ADAPTER(trade_arrange, civ3::ui::trade_arrange);
CIV3_ADAPTER(trade_paint, civ3::ui::trade_paint);
CIV3_ADAPTER(trade_draw_heading, civ3::ui::trade_draw_heading);
CIV3_ADAPTER(trade_draw_resources, civ3::ui::trade_draw_resources);
CIV3_ADAPTER(trade_draw_connected, civ3::ui::trade_draw_connected);
CIV3_ADAPTER(trade_draw_unconnected, civ3::ui::trade_draw_unconnected);
CIV3_ADAPTER(trade_draw_civs, civ3::ui::trade_draw_civs);
CIV3_ADAPTER(trade_click, civ3::ui::trade_click);
CIV3_ADAPTER(trade_right_click, civ3::ui::trade_right_click);
CIV3_ADAPTER(trade_draw_received, civ3::ui::trade_draw_received);
CIV3_ADAPTER(trade_draw_spare, civ3::ui::trade_draw_spare);
CIV3_ADAPTER(trade_draw_unused, civ3::ui::trade_draw_unused);
CIV3_ADAPTER(trade_draw_city_goods, civ3::ui::trade_draw_city_goods);
CIV3_ADAPTER(trade_draw_civ, civ3::ui::trade_draw_civ);
CIV3_ADAPTER(trade_move, civ3::ui::trade_move);
CIV3_ADAPTER(trade_scrolled, civ3::ui::trade_scrolled);
CIV3_ADAPTER(trade_double_click, civ3::ui::trade_double_click);
CIV3_ADAPTER(trade_wheel, civ3::ui::trade_wheel);
CIV3_ADAPTER(trade_busy, civ3::ui::trade_busy);
CIV3_ADAPTER(trade_delete, civ3::ui::trade_delete);
CIV3_ADAPTER(trade_delete_from_surface, civ3::ui::trade_delete_from_surface);

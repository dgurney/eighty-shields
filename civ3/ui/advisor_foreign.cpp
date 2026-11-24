// The foreign advisor's screen (civ3/include/civ3/ui/advisor_foreign.h).

#include "civ3/net/poll.h"
#include "civ3/guest/view.h"
#include "platform/input.h"
#include "platform/timer.h"
#include "civ3/ui/advisor_foreign.h"

#include <algorithm>
#include <charconv>
#include <cstring>
#include <utility>

#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/attitude.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/ui/advisor_culture.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/check_box.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/scroll_bar.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_right);
CIV3_HAND_WRITTEN(surface_draw_text_centered_in);
CIV3_HAND_WRITTEN(surface_draw_text_right_width_with_font);
CIV3_HAND_WRITTEN(surface_draw_text_left_rect_with_font);
CIV3_HAND_WRITTEN(surface_draw_text_right_rect_with_font);
CIV3_HAND_WRITTEN(surface_draw_wrapped_text_with_font);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_baseline_height);
CIV3_HAND_WRITTEN(surface_set_clip_size);
CIV3_HAND_WRITTEN(surface_copy_same_area);
CIV3_HAND_WRITTEN(window_fill_rect);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_set_cursor_image);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(opengl_init);
CIV3_HAND_WRITTEN(opengl_set_opacity);
CIV3_HAND_WRITTEN(opengl_set_line_width);
CIV3_HAND_WRITTEN(opengl_set_color);
CIV3_HAND_WRITTEN(opengl_stipple_on);
CIV3_HAND_WRITTEN(opengl_stipple_off);
CIV3_HAND_WRITTEN(opengl_draw_line);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(check_box_set_checked);
CIV3_HAND_WRITTEN(player_civ_formal_name);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(player_leader_name);
CIV3_HAND_WRITTEN(player_leader_title);
CIV3_HAND_WRITTEN(player_trade_route_to);
CIV3_HAND_WRITTEN(scroll_bar_defaults_large);
CIV3_HAND_WRITTEN(player_text_color);
CIV3_HAND_WRITTEN(text_spread);
CIV3_HAND_WRITTEN(deal_item_text);
CIV3_HAND_WRITTEN(advisor_mouse_move);
CIV3_HAND_WRITTEN(advisor_click);
CIV3_HAND_WRITTEN(advisor_draw);
CIV3_HAND_WRITTEN(advisor_poll);
CIV3_HAND_WRITTEN(advisors_hover_tabs);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(surface_reset_links);
CIV3_HAND_WRITTEN(window_refresh);

namespace civ3::ui {

namespace {

using S = ForeignScreen;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t i32(rc::Cpu& c, uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); }
int32_t me(rc::Cpu& c) { return i32(c, globals::screen_player); }
bool in_game(rc::Cpu& c, int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, u32(p)).id() & 31))) != 0; }
uint32_t treaties(rc::Cpu& c, int32_t a, int32_t b) { return rc::rd32(c.mem, player(c, u32(a)).addr + S::player_treaties + 4 * u32(b)); }
bool met(rc::Cpu& c, int32_t a, int32_t b) { return (player(c, u32(a)).contact()[u32(b)] & 1) != 0; }
uint32_t deals(rc::Cpu& c, int32_t a, int32_t b) { return rc::rd32(c.mem, player(c, u32(a)).addr + S::player_deals + 0x10 * u32(b)); }

// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
// for each, even for those of both formats, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

void append(rc::Cpu& c, uint32_t at, uint32_t text) { copy_str(c, at + u32(std::strlen(ptr(c, at))), text); }
void set(rc::Cpu& c, uint32_t at, uint32_t text) {
	rc::wr8(c.mem, at, 0);
	append(c, at, text);
}
uint32_t length(rc::Cpu& c, uint32_t at) { return u32(static_cast<int32_t>(std::strlen(ptr(c, at)))); }

// Where a compared player's leader is, by its place.
int32_t leader_x(int32_t k) {
	if (k == 3) return 0x6b;
	if (k == 1 || k == 5) return 0xb9;
	if (k == 0 || k == 7) return 0x16b;
	if (k == 2 || k == 6) return 0x210;
	return 0x263;
}
int32_t leader_y(int32_t k) {
	if (k == 0) return 0x63;
	if (k == 1 || k == 2) return 0xad;
	if (k == 3 || k == 4) return 0x15e;
	if (k == 5 || k == 6) return 0x20e;
	return 0x255;
}

// The place of a player in the list, the screen's player first, or -1.
int32_t place_of(rc::Cpu& c, uint32_t self, int32_t p) {
	if (p == me(c)) return 0;
	for (int32_t k = 0; k < 8; ++k)
		if (i32(c, self + S::compared + 4 * u32(k)) == p) return k;
	return -1;
}

bool in_box(rc::Cpu& c, uint32_t box, int32_t x, int32_t y) {
	return x >= i32(c, box) && x <= i32(c, box + 8) && y <= i32(c, box + 0xc) && y >= i32(c, box + 4);
}

// A check box's window, the virtual base at its vbtable's second place.
uint32_t box_base(rc::Cpu& c, uint32_t box) { return box + rc::rd32(c.mem, rc::rd32(c.mem, box) + 4); }

void set_city_cursor(rc::Cpu& c, uint32_t self) {
	if (rc::rd8(c.mem, self + S::cursor_set)) return;
	call_method(c, civ3_window_set_cursor_image, self,
	            {globals::city_cursor, rc::rd32(c.mem, globals::city_cursor_x), rc::rd32(c.mem, globals::city_cursor_y)});
	rc::wr8(c.mem, self + S::cursor_set, 1);
}

// Whether the screen may tell of the two: the debug bits' 4 outside a network
// game, one of them the player, or both met with an embassy or spy with one.
bool debug_shows(rc::Cpu& c) {
	if (static_cast<uint8_t>(call(c, civ3_is_multiplayer))) return false;
	Game game = the_game(c);
	if (static_cast<uint8_t>(call(c, civ3_is_multiplayer))) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

} // namespace

bool foreign_advisor_knows_pair(rc::Cpu& c, uint32_t, int32_t a, int32_t b) {
	if (debug_shows(c)) return true;
	const int32_t m = me(c);
	if (a == m || b == m) return true;
	if (!met(c, m, a) || !met(c, m, b)) return false;
	const Player mine = player(c, u32(m));
	return direct<players::embassy_or_spy>(c, mine, a) || direct<players::embassy_or_spy>(c, mine, b);
}

bool foreign_advisor_knows_triple(rc::Cpu& c, uint32_t, int32_t a, int32_t b, int32_t d) {
	if (debug_shows(c)) return true;
	const int32_t m = me(c);
	if (a == m || b == m || d == m) return true;
	if (!met(c, m, a) || !met(c, m, b) || !met(c, m, d)) return false;
	const Player mine = player(c, u32(m));
	return direct<players::embassy_or_spy>(c, mine, a) || direct<players::embassy_or_spy>(c, mine, b) ||
	       direct<players::embassy_or_spy>(c, mine, d);
}

void foreign_advisor_count_crossing(rc::Cpu& c, uint32_t self, int32_t a, int32_t b, int32_t d) {
	const int32_t lo = std::min(std::min(a, b), d), hi = std::max(std::max(a, b), d);
	int32_t mid = a;
	if (b != lo && b != hi) mid = b;
	if (d != lo && d != hi) mid = d;
	const auto pair = [&](uint32_t x, uint32_t y) {
		Field<int32_t> one(c.mem, self + S::line_counts + 4 * (x * 8 + y)), other(c.mem, self + S::line_counts + 4 * (y * 8 + x));
		one = one.get() + 1;
		other = other.get() + 1;
	};
	switch (lo * 100 + mid * 10 + hi) {
	case 16: pair(0, 7); pair(1, 4); return;
	case 27: pair(2, 5); pair(0, 6); return;
	case 36: pair(1, 6); return;
	case 45: pair(2, 5); return;
	case 56: pair(0, 7); return;
	case 57: pair(2, 5); pair(1, 7); return;
	case 127: pair(0, 7); return;
	case 134: pair(1, 6); pair(2, 3); return;
	case 145: pair(3, 4); return;
	case 147: pair(1, 6); return;
	case 167: pair(0, 7); pair(3, 6); return;
	case 235: pair(3, 4); pair(0, 5); return;
	case 236: pair(3, 4); return;
	case 237: pair(2, 5); return;
	case 245: pair(2, 5); pair(3, 4); return;
	case 346: pair(4, 5); pair(1, 6); return;
	default: return;
	}
}

void foreign_advisor_draw_line(rc::Cpu& c, uint32_t self, int32_t a, int32_t b, uint32_t color) {
	const uint32_t gl = globals::opengl_renderer;
	const auto xs = [&](int32_t k) { return i32(c, self + S::leader_xs + 4 * u32(k)); };
	const auto ys = [&](int32_t k) { return i32(c, self + S::leader_ys + 4 * u32(k)); };
	int32_t x1 = xs(a), y1 = ys(a), x2 = xs(b), y2 = ys(b);
	if (x1 >= x2) {
		std::swap(x1, x2);
		std::swap(y1, y2);
	}
	// Lines already between the two move this one aside, across the slope.
	const int32_t shift = i32(c, self + S::line_counts + 4 * u32(b + a * 8)) * 0xc;
	if (shift) {
		if (x1 == x2) {
			x1 += shift;
			x2 = x1;
		} else {
			if (y1 == y2) {
				y1 = y2 + shift;
				y2 = y1;
			} else if (y2 > y1) {
				y1 -= shift;
				y2 -= shift;
			} else {
				y1 += shift;
				y2 += shift;
			}
		}
	}
	call_method(c, civ3_opengl_set_line_width, gl, {3});
	call_method(c, civ3_opengl_set_color, gl, {color});
	call_method(c, civ3_opengl_draw_line, gl, {u32(x1), u32(y1), u32(x2), u32(y2)});
	for (const int32_t at : {b + a * 8, a + b * 8}) {
		Field<int32_t> count(c.mem, self + S::line_counts + 4 * u32(at));
		count = count.get() + 1;
	}
}

void foreign_advisor_draw_triangle(rc::Cpu& c, uint32_t self, int32_t a, int32_t b, int32_t d, uint32_t color) {
	const uint32_t gl = globals::opengl_renderer;
	const auto xs = [&](int32_t k) { return i32(c, self + S::leader_xs + 4 * u32(k)); };
	const auto ys = [&](int32_t k) { return i32(c, self + S::leader_ys + 4 * u32(k)); };
	int32_t x1 = xs(a), y1 = ys(a), x2 = xs(b), y2 = ys(b);
	if (x1 >= x2) {
		std::swap(x1, x2);
		std::swap(y1, y2);
	}
	const int32_t x3 = xs(d), y3 = ys(d);
	const int32_t cx = (x3 + x2 + x1) / 3, cy = (y2 + y3 + y1) / 3;
	const auto covered = [&] {
		for (const int32_t k : {a, b, d})
			if (in_box(c, self + S::leader_boxes + 0x10 * u32(k), cx, cy)) return true;
		return false;
	};
	// A meeting point under a leader moves halfway to the screen's middle.
	const int32_t to_x = covered() ? cx + (0x16b - cx) / 2 : cx;
	const int32_t to_y = covered() ? cy + (0x15e - cy) / 2 : cy;
	direct<foreign_advisor_count_crossing>(c, self, a, b, d);
	call_method(c, civ3_opengl_set_line_width, gl, {3});
	call_method(c, civ3_opengl_set_color, gl, {color});
	call_method(c, civ3_opengl_stipple_on, gl);
	call_method(c, civ3_opengl_draw_line, gl, {u32(x1), u32(y1), u32(to_x), u32(to_y)});
	call_method(c, civ3_opengl_draw_line, gl, {u32(x2), u32(y2), u32(to_x), u32(to_y)});
	call_method(c, civ3_opengl_stipple_off, gl);
	call_method(c, civ3_opengl_draw_line, gl, {u32(x3), u32(y3), u32(to_x), u32(to_y)});
}

namespace {

// Calls `f(a, b, ia, ib)` for each pair of the players after the barbarians
// that are both in the list, a below b.
template <class F>
void each_listed_pair(rc::Cpu& c, uint32_t self, F f) {
	for (int32_t a = 1; a < 32; ++a) {
		if (!in_game(c, a)) continue;
		for (int32_t b = 1; b < 32; ++b) {
			if (!in_game(c, b) || a >= b) continue;
			const int32_t ia = place_of(c, self, a), ib = place_of(c, self, b);
			if (ia != -1 && ib != -1) f(a, b, ia, ib);
		}
	}
}

// The same of three, with `d` any player in the game, for what a holds of b
// against d in the player's `field`, shown by the flag at `shown`.
void draw_triples(rc::Cpu& c, uint32_t self, uint32_t field, uint32_t shown) {
	const auto flag = [&](int32_t k) { return rc::rd8(c.mem, self + S::flags + u32(k)) != 0; };
	for (int32_t a = 1; a < 32; ++a) {
		if (!in_game(c, a)) continue;
		for (int32_t b = 1; b < 32; ++b) {
			if (!in_game(c, b) || a >= b) continue;
			for (int32_t d = 1; d < 32; ++d) {
				if (!in_game(c, d)) continue;
				const int32_t ia = place_of(c, self, a), ib = place_of(c, self, b), id = place_of(c, self, d);
				if (ia == -1 || ib == -1 || id == -1) continue;
				if (!(rc::rd32(c.mem, player(c, u32(a)).addr + field + 4 * u32(d)) & (1u << (b & 31)))) continue;
				if (!flag(ia) && !flag(ib) && !flag(id)) continue;
				if (!rc::rd8(c.mem, self + shown)) continue;
				if (!direct<foreign_advisor_knows_triple>(c, self, a, b, d)) continue;
				const uint32_t color = 0x80007984;
				direct<foreign_advisor_draw_triangle>(c, self, ia, ib, id, color);
			}
		}
	}
}

void clear_lines(rc::Cpu& c, uint32_t self) { civ3::guest_fill(c, self + S::line_counts, 0, 0x100); }

} // namespace

void foreign_advisor_draw_relations(rc::Cpu& c, uint32_t self) {
	clear_lines(c, self);
	draw_triples(c, self, S::player_alliances, 0x604);
	const auto flag = [&](int32_t k) { return rc::rd8(c.mem, self + S::flags + u32(k)) != 0; };
	const auto shown = [&](uint32_t at) { return rc::rd8(c.mem, self + at) != 0; };
	each_listed_pair(c, self, [&](int32_t a, int32_t b, int32_t ia, int32_t ib) {
		const bool either = flag(ia) || flag(ib);
		const auto line = [&](uint32_t color) { direct<foreign_advisor_draw_line>(c, self, ia, ib, color); };
		const auto knows = [&] { return direct<foreign_advisor_knows_pair>(c, self, a, b); };
		const bool war = player(c, u32(a)).at_war()[u32(b)] != 0;
		if (war && either && shown(0x600) && knows()) line(0x80007c00);
		if (!war && met(c, a, b) && either && shown(0x601) && knows()) line(0x8000001f);
		if ((treaties(c, a, b) & 5) && met(c, a, b) && either && shown(0x602) && knows()) line(0x80000210);
		if ((treaties(c, a, b) & 2) && met(c, a, b) && either && shown(0x603) && knows()) line(0x80000200);
		if (shown(0x605) && (treaties(c, a, b) & 4) && met(c, a, b) && either) line(0x80004210);
	});
}

void foreign_advisor_draw_trade(rc::Cpu& c, uint32_t self) {
	clear_lines(c, self);
	draw_triples(c, self, S::player_embargoes, 0x608);
	const auto flag = [&](int32_t k) { return rc::rd8(c.mem, self + S::flags + u32(k)) != 0; };
	const auto shown = [&](uint32_t at) { return rc::rd8(c.mem, self + at) != 0; };
	each_listed_pair(c, self, [&](int32_t a, int32_t b, int32_t ia, int32_t ib) {
		const Player pa = player(c, u32(a));
		const auto trades = [&] { return direct<players::trades_resource_with>(c, pa, b); };
		const auto knows = [&] { return direct<foreign_advisor_knows_pair>(c, self, a, b); };
		if (trades() && (flag(ia) || flag(ib)) && shown(0x606) && knows())
			direct<foreign_advisor_draw_line>(c, self, ia, ib, 0x8000001f);
		if (met(c, a, b) && static_cast<uint8_t>(call_method(c, civ3_player_trade_route_to, pa.addr, {u32(b), 1})) && !trades() &&
		    (flag(ia) || flag(ib)) && shown(0x607) && knows())
			direct<foreign_advisor_draw_line>(c, self, ia, ib, 0x80004200);
	});
}

void foreign_advisor_draw_leaders(rc::Cpu& c, uint32_t self) {
	// The palette's buffer, where the original's frame has it; the calls go
	// below it.
	// Its entries leave bytes unset, which the art's palette folds into a
	// checksum; with the buffer poisoned, the golden master's hashes and
	// saves stay the same, so nothing reads that as a decision.
	constexpr uint32_t depth = 0x314;
	const uint32_t buffer = c.esp - 0x300, surface = self + Form::surface_at;
	const auto draw = [&](uint32_t sprite, int32_t x, int32_t y) {
		method_at(c, depth, civ3_sprite_draw, sprite, {surface, u32(x), u32(y), 0});
	};
	const auto slot = [&](int32_t k) { return i32(c, self + S::compared + 4 * u32(k)); };
	const int32_t hot = i32(c, self + S::hover_leader);
	if (hot != -1 && !rc::rd8(c.mem, self + S::flags + u32(hot)))
		draw(rc::rd32(c.mem, self + S::highlight_hover), leader_x(hot) - 5, leader_y(hot) - 5);
	// The highlight of the leaders shown, in each player's colours.
	static constexpr struct { int32_t x, y; } marks[8] = {{0x166, 0x5e},  {0xb4, 0xa8},   {0x20b, 0xa8}, {0x66, 0x159},
	                                                      {0x25e, 0x159}, {0xb4, 0x209}, {0x20b, 0x209}, {0x166, 0x250}};
	for (int32_t k = 0; k < 8; ++k) {
		if (!rc::rd8(c.mem, self + S::flags + u32(k)) || slot(k) == -1) continue;
		const uint32_t color = u32(i32(c, player(c, u32(slot(k))).addr + S::player_color));
		if (const uint32_t palette = rc::rd32(c.mem, rc::rd32(c.mem, globals::player_palettes + 4 * color) + 4))
			virtual_at(c, depth, palette, 0x10, {buffer, 0, 0x40});
		const uint32_t art = rc::rd32(c.mem, rc::rd32(c.mem, self + S::highlight) + 4);
		const uint32_t target = virtual_at(c, depth, art, 0x14);
		virtual_at(c, depth, target, 0x14, {buffer, 0, 0x40});
		draw(rc::rd32(c.mem, self + S::highlight), marks[k].x, marks[k].y);
	}
	// The leaders' pictures, by era and mood; an embassy's mark on those known.
	const auto picture = [&](int32_t p, uint32_t face) {
		const Player who = player(c, u32(p));
		const uint32_t index = u32(who.era().get()) + u32(who.race().get()) * 4;
		return globals::leader_pictures + (index * 3 + face) * 0x2c;
	};
	uint32_t face = 0;
	for (int32_t k = 0; k < 8; ++k) {
		const int32_t p = slot(k);
		if (p == -1 || !in_game(c, p)) continue;
		const int32_t m = me(c);
		if (p == m) {
			draw(picture(m, 0), 0x16b, 0x63);
			continue;
		}
		if (!met(c, m, p)) {
			draw(globals::leader_pictures, leader_x(k), leader_y(k));
			continue;
		}
		switch (direct_at<players::mood_toward>(c, depth, player(c, u32(p)), m, 0)) {
		case 0:
		case 1: face = 0; break;
		case 2: face = 1; break;
		case 3:
		case 4: face = 2; break;
		default: break;
		}
		draw(picture(p, face), leader_x(k), leader_y(k));
		if (direct_at<players::embassy_or_spy>(c, depth, player(c, u32(me(c))), slot(k)))
			draw(globals::embassy_picture, leader_x(k) - 10, leader_y(k) - 10);
	}
}

namespace {

struct Legend {
	rc::Cpu& c;
	uint32_t self, buffer;
	uint32_t font;

	// The legend's text, centred over its line, whose ends reach the text from
	// each side, with a tick at each end. `dashed` dashes the line's left part.
	void show(uint32_t text, int32_t y, uint32_t colour, bool dashed = false) {
		const uint32_t surface = self + Form::surface_at, gl = globals::opengl_renderer;
		call_method(c, civ3_surface_set_style0, surface, {colour, ~0u, 2, 2});
		set(c, buffer, text);
		call_method(c, civ3_surface_draw_text_centered_in, surface, {font, buffer, 0x302, u32(y), 0xb4, length(c, buffer)});
		const auto width = static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface, {buffer}));
		const int32_t inset = (0x9b - width) / 2;
		call_method(c, civ3_opengl_set_color, gl, {colour});
		const int32_t left = inset + 0x302, right = 0x3b6 - inset;
		if (dashed) call_method(c, civ3_opengl_stipple_on, gl);
		call_method(c, civ3_opengl_draw_line, gl, {0x302, u32(y + 5), u32(left), u32(y + 5)});
		if (dashed) call_method(c, civ3_opengl_stipple_off, gl);
		call_method(c, civ3_opengl_set_line_width, gl, {1});
		call_method(c, civ3_opengl_draw_line, gl, {u32(left), u32(y), u32(left), u32(y + 10)});
		call_method(c, civ3_opengl_draw_line, gl, {u32(right), u32(y), u32(right), u32(y + 10)});
		call_method(c, civ3_opengl_set_line_width, gl, {3});
		call_method(c, civ3_opengl_draw_line, gl, {u32(right), u32(y + 5), 0x3b6, u32(y + 5)});
	}

	// The dashed legend's second line: the words under it.
	void words(int32_t y) {
		const uint32_t surface = self + Form::surface_at;
		font = call(c, civ3_font_get, {10, 0, 0});
		set(c, buffer, self + S::text_triangle);
		call_method(c, civ3_surface_draw_text_at, surface, {font, buffer, 0x302, u32(y), length(c, buffer)});
		set(c, buffer, self + S::text_triangle_right);
		call_method(c, civ3_surface_draw_text_right_width_with_font, surface, {font, buffer, 0x302, u32(y), 0xb4, length(c, buffer)});
	}
};

void refresh_box(rc::Cpu& c, uint32_t box) { call_virtual(c, box_base(c, box), 0x124); }
void show_box(rc::Cpu& c, uint32_t box) {
	call_virtual(c, box_base(c, box), Window::open_slot, {0});
	refresh_box(c, box);
}

void tab_sprite(rc::Cpu& c, uint32_t self, uint32_t sprite) {
	call_method(c, civ3_sprite_draw, sprite, {self + Form::surface_at, 0x2df, 0x122, 0});
}

// A tab's title: the hovered or plain colour's text at x.
void tab_title(rc::Cpu& c, uint32_t self, uint32_t font, uint32_t text, int32_t x, int32_t hover) {
	const uint32_t surface = self + Form::surface_at, temp = globals::temp_str;
	set(c, temp, self + text);
	const uint32_t color = i32(c, self + S::hover_tab) == hover ? 0x80005960 : 0x80000000;
	call_method(c, civ3_surface_set_style0, surface, {color, ~0u, 2, 2});
	call_method(c, civ3_surface_draw_text_at, surface, {font, temp, u32(x), 0x128, length(c, temp)});
}

// The title of the tab shown.
void this_tab(rc::Cpu& c, uint32_t self, uint32_t font, uint32_t text, int32_t x) {
	const uint32_t surface = self + Form::surface_at, temp = globals::temp_str;
	rc::wr8(c.mem, temp, 0);
	call_method(c, civ3_surface_set_style0, surface, {0x800001d7, ~0u, 2, 2});
	append(c, temp, self + text);
	call_method(c, civ3_surface_draw_text_at, surface, {font, temp, u32(x), 0x128, length(c, temp)});
}

} // namespace

void foreign_advisor_draw_relations_panel(rc::Cpu& c, uint32_t self) {
	// The legend's buffer, where the original's frame has it; the calls go
	// below it.
	const uint32_t buffer = c.esp - 0x100, surface = self + Form::surface_at;
	const uint32_t saved_esp = c.esp;
	c.esp -= 0x130;
	tab_sprite(c, self, globals::foreign_tab_sprite);
	uint32_t font = call(c, civ3_font_get, {0xc, 0, 0});
	this_tab(c, self, font, S::text_tab_relations, 0x2e7);
	tab_title(c, self, font, S::text_tab_trade, 0x32f, 0);
	tab_title(c, self, font, S::text_tab_deals, 0x37b, 2);
	call_method(c, civ3_surface_set_font, surface, {font, 0, 0, 0});
	call_method(c, civ3_opengl_set_line_width, globals::opengl_renderer, {3});
	font = call(c, civ3_font_get, {0xe, 0, 0});
	Legend legend{c, self, buffer, font};

	legend.show(self + S::text_war, 0x14e, 0x80007c00);
	refresh_box(c, self + S::box_war);
	legend.show(self + S::text_peace, 0x16f, 0x8000001f);
	refresh_box(c, self + S::box_peace);

	bool any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!in_game(c, a)) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !in_game(c, b)) continue;
			if (direct<players::can_sign_pact>(c, player(c, u32(a)), b, 0) || (treaties(c, a, b) & 5)) any = true;
		}
	}
	if (any) {
		legend.show(self + S::text_pact, 400, 0x80000210);
		show_box(c, self + S::box_pact);
	} else {
		call_virtual(c, box_base(c, self + S::box_pact), Window::close_slot);
	}
	any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!in_game(c, a)) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !in_game(c, b)) continue;
			if (direct<players::can_sign_passage>(c, player(c, u32(a)), b, 0) || (treaties(c, a, b) & 2)) any = true;
		}
	}
	if (any) {
		legend.show(self + S::text_passage, 0x1b1, 0x80000200);
		show_box(c, self + S::box_passage);
	} else {
		call_virtual(c, box_base(c, self + S::box_passage), Window::close_slot);
	}
	any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!in_game(c, a)) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !in_game(c, b)) continue;
			for (int32_t d = 0; d < 32; ++d) {
				if (d == a || d == b || !in_game(c, d)) continue;
				if (direct<players::can_sign_alliance>(c, player(c, u32(a)), b, d, 0) ||
				    (rc::rd32(c.mem, player(c, u32(a)).addr + S::player_alliances + 4 * u32(d)) & (1u << (b & 31))))
					any = true;
			}
		}
	}
	if (any) {
		legend.show(self + S::text_alliance, 0x1d2, 0x80007984, true);
		legend.words(0x1dc);
		show_box(c, self + S::box_alliance);
	} else {
		call_virtual(c, box_base(c, self + S::box_alliance), Window::close_slot);
	}
	legend.show(self + S::text_mpp, 499, 0x80004210);
	show_box(c, self + S::box_mpp);
	c.esp = saved_esp;
}

void foreign_advisor_draw_trade_panel(rc::Cpu& c, uint32_t self) {
	// The legend's buffer, where the original's frame has it; the calls go
	// below it.
	const uint32_t buffer = c.esp - 0x100, surface = self + Form::surface_at;
	const uint32_t saved_esp = c.esp;
	c.esp -= 0x130;
	tab_sprite(c, self, globals::foreign_tab_sprite + 0x2c);
	uint32_t font = call(c, civ3_font_get, {0xc, 0, 0});
	this_tab(c, self, font, S::text_tab_trade, 0x32f);
	font = call(c, civ3_font_get, {0xc, 0, 0});
	tab_title(c, self, font, S::text_tab_relations, 0x2e7, 1);
	tab_title(c, self, font, S::text_tab_deals, 0x37b, 2);
	font = call(c, civ3_font_get, {0xe, 0, 0});
	call_method(c, civ3_surface_set_font, surface, {font, 0, 0, 0});
	call_method(c, civ3_opengl_set_line_width, globals::opengl_renderer, {3});
	font = call(c, civ3_font_get, {0xe, 0, 0});
	Legend legend{c, self, buffer, font};
	legend.show(self + S::text_trading, 0x14e, 0x8000001f);
	refresh_box(c, self + S::box_trading);
	legend.show(self + S::text_route, 0x16f, 0x80004200);
	refresh_box(c, self + S::box_route);
	bool any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!in_game(c, a)) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !in_game(c, b)) continue;
			for (int32_t d = 0; d < 32; ++d) {
				if (d == a || d == b || !in_game(c, d)) continue;
				if (direct<players::can_sign_embargo>(c, player(c, u32(a)), b, d, 0) ||
				    (rc::rd32(c.mem, player(c, u32(a)).addr + S::player_embargoes + 4 * u32(d)) & (1u << (b & 31))))
					any = true;
			}
		}
	}
	if (!any) {
		call_virtual(c, box_base(c, self + S::box_embargo), Window::close_slot);
		c.esp = saved_esp;
		return;
	}
	legend.show(self + S::text_embargo, 400, 0x80007984, true);
	legend.words(0x19a);
	show_box(c, self + S::box_embargo);
	c.esp = saved_esp;
}

void foreign_advisor_draw_deals_panel(rc::Cpu& c, uint32_t self) {
	const uint32_t surface = self + Form::surface_at, temp = globals::temp_str;
	tab_sprite(c, self, globals::foreign_deals_sprite);
	uint32_t font = call(c, civ3_font_get, {0xc, 0, 0});
	this_tab(c, self, font, S::text_tab_deals, 0x37a);
	font = call(c, civ3_font_get, {0xc, 0, 0});
	tab_title(c, self, font, S::text_tab_trade, 0x32f, 0);
	tab_title(c, self, font, S::text_tab_relations, 0x2e7, 1);
	call_method(c, civ3_surface_set_font, surface, {font, 0, 0, 0});

	const auto wrapped = [&](uint32_t text, int32_t y) {
		const int32_t width = i32(c, globals::foreign_deals_sprite + 0x18) - 0x14;
		set(c, temp, self + text);
		call_method(c, civ3_surface_draw_wrapped_at, surface, {temp, 0x2e9, u32(y), u32(width)});
	};
	const int16_t chosen = static_cast<int16_t>(rc::rd16(c.mem, self + S::deals_of));
	if (chosen == -1) {
		wrapped(S::text_deals_choose, 0x145);
		return;
	}
	const int32_t other = i32(c, self + S::compared + 4 * static_cast<uint32_t>(static_cast<int32_t>(chosen)));
	const int32_t m = me(c);
	if (!(((other != m && deals(c, m, other)) || deals(c, other, m)) && in_game(c, other) && in_game(c, m))) {
		wrapped(S::text_deals_none, 0x149);
		return;
	}
	const int32_t top = 0x155 - i32(c, self + S::deals_scroll);
	uint32_t theirs = deals(c, other, m), ours = deals(c, m, other);
	call_method(c, civ3_surface_set_clip_size, surface, {0x2e9, 0x155, 0xcc, 0xb2});
	int32_t y = top;
	// A deal's item: its colour fades as its turns run out; its turns left, in
	// brackets, before its text.
	const auto item = [&](uint32_t node, int32_t until, bool right) {
		const int32_t now = the_game(c).turn();
		uint32_t color = 0x80000000;
		if (now < until) {
			// A grey's green (0x8000294a's), darker by a twentieth of it for
			// each turn since the 20th before `until`.
			constexpr uint32_t green = (0x8000294au >> 2) & 0xf8;
			const int32_t step = static_cast<int32_t>(u32(the_game(c).turn().get() - until + 0x14) * green) / 0x14;
			const uint32_t w = ((green - u32(step)) & 0xff) >> 3;
			color = (((w | 0xffe00000u) << 5 | w) << 5) | w;
		}
		call_method(c, civ3_surface_set_style0, surface, {color, ~0u, 2, 2});
		const int32_t left = the_game(c).turn();
		rc::wr8(c.mem, temp, 0);
		if (left < until) {
			append(c, temp, globals::str_open_paren);
			char digits[12];
			*std::to_chars(digits, digits + 11, until - left).ptr = 0;
			civ3::guest_strcat(c, temp, digits);
			append(c, temp, globals::str_close_paren);
			append(c, temp, globals::str_space);
		}
		call_method(c, civ3_deal_item_text, globals::diplomacy_form, {temp, rc::rd32(c.mem, node + 4), rc::rd32(c.mem, node + 8), rc::rd32(c.mem, node + 0xc)});
		const uint32_t n = length(c, temp);
		if (right)
			call_method(c, civ3_surface_draw_text_right, surface, {temp, 0x3b5, u32(y), n});
		else
			call_method(c, civ3_surface_draw_text, surface, {temp, 0x2e9, u32(y), n});
		y += static_cast<int32_t>(call_method(c, civ3_surface_line_height, surface));
	};
	if (theirs) {
		while (ours) {
			const int32_t their_count = i32(c, theirs + 8), our_count = i32(c, ours + 8), until = i32(c, ours + 0xc);
			theirs = rc::rd32(c.mem, theirs + 0x10);
			ours = rc::rd32(c.mem, ours + 0x10);
			for (int32_t k = their_count; k > 0; --k) {
				item(theirs, until, false);
				theirs = rc::rd32(c.mem, theirs + 0x10);
			}
			for (int32_t k = our_count; k > 0; --k) {
				item(ours, until, true);
				ours = rc::rd32(c.mem, ours + 0x10);
			}
			if (!theirs) break;
			if (ours) {
				call_method(c, civ3_window_fill_rect, self, {0x2e9, u32(y), 0xcc, 4, 0x80007e94});
				y += static_cast<int32_t>(call_method(c, civ3_surface_baseline_height, surface));
			}
		}
	}
	if (const uint32_t jgl = rc::rd32(c.mem, surface + 4)) call_virtual(c, jgl, 0xc4);
	if (y - top > 0xb2) {
		call(c, civ3_scroll_bar_defaults_large);
		const ScrollBar bar(c, self + S::scroll_bar);
		direct<scroll_bar_set_range>(c, bar, 0, y - top - 0xb2);
		direct<scroll_bar_set_position>(c, bar, i32(c, self + S::deals_scroll));
		call_virtual(c, bar.addr, Window::open_slot, {0});
	}
	if (deals(c, other, m)) {
		call_method(c, civ3_surface_set_style0, surface, {0x8000001f, ~0u, 2, 2});
		rc::wr8(c.mem, temp, 0);
		append(c, temp, call_method(c, civ3_player_leader_name, player(c, u32(other)).addr));
		append(c, temp, globals::str_space);
		append(c, temp, label(c, 0, 0x344));
		call_method(c, civ3_surface_draw_text, surface, {temp, 0x2e9, 0x145, length(c, temp)});
	}
	if (!deals(c, m, other)) return;
	call_method(c, civ3_surface_set_style0, surface, {0x8000001f, ~0u, 2, 2});
	rc::wr8(c.mem, temp, 0);
	append(c, temp, label(c, 0, 0x32c));
	append(c, temp, globals::str_space);
	append(c, temp, label(c, 0, 0x340));
	call_method(c, civ3_surface_draw_text_right, surface, {temp, 0x3b5, 0x145, length(c, temp)});
}

void foreign_advisor_draw_title(rc::Cpu& c, uint32_t self) {
	// The title's box, where the original's frame has it; the calls go below.
	constexpr uint32_t depth = 0x20;
	const uint32_t box = c.esp - 0x10, surface = self + Form::surface_at, temp = globals::temp_str;
	method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {0x18, 0, 0}), 0, 0, 0});
	method_at(c, depth, civ3_surface_set_style0, surface, {0x80000000, ~0u, 2, 2});
	set(c, temp, self + S::text_title);
	static constexpr int32_t rect[] = {0xf7, 0x15, 0x309, 0x2f};
	for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, box + 4 * k, u32(rect[k]));
	call_at(c, depth, civ3_text_spread, {temp, 0x104, 0x20, 2});
	const uint32_t art = rc::rd32(c.mem, globals::advisor_background + 4);
	const uint32_t width = art ? virtual_at(c, depth, art, 0xd8) : 0;
	method_at(c, depth, civ3_surface_copy_same_area, globals::advisor_background, {surface, 0, 0x15, width, 0x2f - 0x15});
	method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {temp, box, length(c, temp)});
}

void foreign_advisor_draw_names(rc::Cpu& c, uint32_t self) {
	// The name's box, where the original's frame has it; the calls go below.
	constexpr uint32_t depth = 0x30;
	const uint32_t box = c.esp - 0x10, surface = self + Form::surface_at, temp = globals::temp_str;
	const uint32_t font = call_at(c, depth, civ3_font_get, {0xc, 1, 0});
	const auto name_of = [&](int32_t p) {
		const uint32_t who = player(c, u32(p)).addr;
		rc::wr8(c.mem, temp, 0);
		append(c, temp, method_at(c, depth, civ3_player_leader_title, who));
		append(c, temp, globals::str_space);
		append(c, temp, method_at(c, depth, civ3_player_leader_name, who));
		append(c, temp, globals::str_space);
		append(c, temp, self + S::text_of);
		append(c, temp, globals::str_space);
		append(c, temp, method_at(c, depth, civ3_player_civ_formal_name, who));
	};
	const auto color_of = [&](int32_t p) {
		method_at(c, depth, civ3_surface_set_style0, surface, {method_at(c, depth, civ3_player_text_color, player(c, u32(p)).addr), ~0u, 2, 2});
	};
	const auto show = [&](int32_t l, int32_t t, int32_t r, int32_t b) {
		const int32_t rect[] = {l, t, r, b};
		for (uint32_t k = 0; k < 4; ++k) rc::wr32(c.mem, box + 4 * k, u32(rect[k]));
		method_at(c, depth, civ3_surface_draw_wrapped_text_with_font, surface, {font, temp, box});
	};
	const int32_t m = me(c);
	rc::wr8(c.mem, temp, 0);
	color_of(m);
	name_of(m);
	rc::wr32(c.mem, self + S::compared, u32(me(c)));
	show(0x16b, 0xe4, 0x1dd, 0x134);
	for (int32_t p = 0; p < 32; ++p) {
		if (!in_game(c, p) || player(c, u32(p)).id() == 0 || p == me(c)) continue;
		int32_t k = 0;
		for (; k < 8; ++k)
			if (i32(c, self + S::compared + 4 * u32(k)) == p) break;
		if (k == 8) continue;
		if (!met(c, me(c), p) && !debug_shows(c)) continue;
		name_of(p);
		const int32_t x = leader_x(k), top = leader_y(k) + (k != 7 ? 0xae : 0) - 0x2d;
		color_of(p);
		show(x, top, x + 0x72, top + 0x50);
	}
}

void foreign_advisor_draw_buttons(rc::Cpu& c, uint32_t self) {
	if (i32(c, self + S::mode) == 2) return;
	const uint32_t surface = self + Form::surface_at, temp = globals::temp_str;
	const uint32_t font = call(c, civ3_font_get, {0xc, 0, 0});
	const auto style = [&](uint32_t at) {
		const uint32_t color = rc::rd8(c.mem, self + at) ? 0x80005960 : 0x80000000;
		call_method(c, civ3_surface_set_style0, surface, {color, ~0u, 2, 2});
	};
	style(S::hover_all);
	set(c, temp, self + S::text_all);
	call_method(c, civ3_surface_draw_text_left_rect_with_font, surface, {font, temp, self + S::box_all, length(c, temp)});
	rc::wr8(c.mem, temp, 0);
	style(S::hover_none);
	set(c, temp, self + S::text_none);
	call_method(c, civ3_surface_draw_text_right_rect_with_font, surface, {font, temp, self + S::box_none, length(c, temp)});
	rc::wr8(c.mem, temp, 0);
}

void foreign_advisor_draw(rc::Cpu& c, uint32_t self) {
	const uint32_t surface = self + Form::surface_at;
	for (uint32_t k = 0; k < 6; ++k)
		rc::wr8(c.mem, self + 0x600 + k, direct<check_box_marked_id>(c, CheckBox(c, self + S::box_war + 0x694 * k), 0) != 0);
	for (uint32_t k = 0; k < 3; ++k)
		rc::wr8(c.mem, self + 0x606 + k, direct<check_box_marked_id>(c, CheckBox(c, self + S::box_trading + 0x694 * k), 0) != 0);
	const uint32_t jgl = rc::rd32(c.mem, self + 0x278);
	call_method(c, civ3_form_clear, self, {jgl ? call_virtual(c, jgl, 0xc0) : 0xff});
	const uint32_t art = rc::rd32(c.mem, globals::advisor_background + 4);
	const uint32_t height = art ? call_virtual(c, art, 0xdc) : 0;
	const uint32_t art_2 = rc::rd32(c.mem, globals::advisor_background + 4);
	const int32_t width = art_2 ? static_cast<int32_t>(call_virtual(c, art_2, 0xd8)) : 0;
	call_method(c, civ3_surface_copy_same_area, globals::advisor_background, {surface, 0x42, 0, u32(width - 0x42), height});
	direct<foreign_advisor_draw_title>(c, self);
	call_method(c, civ3_opengl_init, globals::opengl_renderer, {surface});
	call_method(c, civ3_opengl_set_opacity, globals::opengl_renderer, {0x80});
	direct<foreign_advisor_draw_names>(c, self);
	const int32_t mode = i32(c, self + S::mode);
	if (mode == 0)
		direct<foreign_advisor_draw_relations>(c, self);
	else
		direct<foreign_advisor_draw_trade>(c, self);
	direct<foreign_advisor_draw_leaders>(c, self);
	if (mode == 0)
		direct<foreign_advisor_draw_relations_panel>(c, self);
	else if (mode == 1)
		direct<foreign_advisor_draw_trade_panel>(c, self);
	else
		direct<foreign_advisor_draw_deals_panel>(c, self);
	direct<foreign_advisor_draw_buttons>(c, self);
	call_method(c, civ3_advisor_draw, self);
}

int32_t foreign_advisor_poll(rc::Cpu& c, uint32_t self) {
	civ3::direct<civ3::net::poll>(c);
	const auto changed = [&](uint32_t box, uint32_t flag) {
		const CheckBox one(c, self + box);
		const bool was = rc::rd8(c.mem, self + flag) != 0;
		const bool differs = direct<check_box_marked_id>(c, one, 0) != 0 ? !was : (direct<check_box_marked_id>(c, one, 0) == 0 && was);
		if (differs) {
			call(c, civ3_play_sound_effect, {0xd});
			call_virtual(c, self, Window::refresh_slot);
			call_virtual(c, self, 0x128);
		}
	};
	for (uint32_t k = 0; k < 6; ++k) changed(S::box_war + 0x694 * k, 0x600 + k);
	for (uint32_t k = 0; k < 3; ++k) changed(S::box_trading + 0x694 * k, 0x606 + k);
	call_method(c, civ3_advisor_poll, self);
	return 1;
}

bool foreign_advisor_can_close(rc::Cpu& c, uint32_t self) {
	if (!rc::rd8(c.mem, self + S::in_diplomacy)) {
		for (const uint32_t at : {S::highlight, S::highlight_hover}) {
			if (const uint32_t sprite = rc::rd32(c.mem, self + at)) {
				call_virtual(c, sprite, 0, {1});
				rc::wr32(c.mem, self + at, 0);
			}
		}
		call_virtual(c, self + S::scroll_bar, Window::close_slot);
	}
	return true;
}

int32_t foreign_advisor_kind(rc::Cpu&, uint32_t) { return 3; }

bool foreign_advisor_in_diplomacy(rc::Cpu& c, uint32_t self) { return rc::rd8(c.mem, self + S::in_diplomacy) != 0; }

void foreign_advisor_scrolled(rc::Cpu& c, uint32_t self, int32_t, int32_t position) {
	rc::wr32(c.mem, self + S::deals_scroll, u32(position));
	direct<foreign_advisor_draw_deals_panel>(c, self);
}

void foreign_advisor_on_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	call_method(c, civ3_advisor_mouse_move, self, {u32(x), u32(y)});
	bool over_tab = false, over_leader = false;
	const bool cursors = (the_game(c).preferences() & 0x80000) != 0;
	const auto refresh = [&] { call_virtual(c, self, Window::refresh_slot); };
	const bool tab_row = y >= 0x122 && y < 0x136;
	if (x >= 0x2df && x < 0x327 && tab_row) {
		if (cursors) {
			set_city_cursor(c, self);
			over_tab = true;
			if (!rc::rd8(c.mem, self + S::sounded)) {
				if (call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {globals::str_mouseoverleftright});
				rc::wr8(c.mem, self + S::sounded, 1);
			}
		}
	} else if (tab_row && ((x >= 0x32b && x < 0x373) || (x >= 0x377 && x < 0x3bf))) {
		if (cursors) {
			set_city_cursor(c, self);
			over_tab = true;
		}
	}
	for (int32_t k = 0; k < 8; ++k) {
		const int32_t p = i32(c, self + S::compared + 4 * u32(k));
		if (p == -1 || !in_box(c, self + S::leader_boxes + 0x10 * u32(k), x, y)) continue;
		if (!in_game(c, p)) continue;
		if (!met(c, me(c), p) && p != me(c)) continue;
		if (!rc::rd8(c.mem, self + S::spoken + u32(k))) {
			if (k != 0) {
				rc::wr8(c.mem, self + S::spoken + u32(k), 1);
				Field<int32_t> said(c.mem, self + S::said);
				said = said.get() + 1;
				if (said.get() == 3) said = 0;
				call_method(c, civ3_foreign_advice_text, self, {u32(k), u32(said.get())});
			}
			rc::wr32(c.mem, self + S::hover_leader, u32(k));
			if (i32(c, self + S::shown_leader) != k) rc::wr32(c.mem, self + S::shown_leader, u32(k));
			refresh();
		}
		over_leader = true;
	}
	if (!over_leader) {
		rc::wr32(c.mem, self + S::hover_leader, ~0u);
		if (i32(c, self + S::shown_leader) != -1) {
			rc::wr32(c.mem, self + S::shown_leader, ~0u);
			refresh();
		}
	}
	if (!over_tab) {
		if (i32(c, self + S::hover_leader) != -1) {
			if (cursors) set_city_cursor(c, self);
		} else if (rc::rd8(c.mem, self + S::cursor_set)) {
			call_method(c, civ3_window_set_cursor, self, {0x7f00});
			rc::wr8(c.mem, self + S::cursor_set, 0);
		}
	}
	const auto hover_button = [&](uint32_t box, uint32_t on, uint32_t was) {
		const bool over = in_box(c, self + box, x, y);
		rc::wr8(c.mem, self + on, over);
		if ((rc::rd8(c.mem, self + was) != 0) != over) {
			rc::wr8(c.mem, self + was, over);
			refresh();
		}
	};
	hover_button(S::box_all, S::hover_all, S::was_all);
	hover_button(S::box_none, S::hover_none, S::was_none);
	int32_t tab = -1;
	if (in_box(c, self + S::tab_boxes + 0x10, x, y))
		tab = 0;
	else if (in_box(c, self + S::tab_boxes, x, y))
		tab = 1;
	else if (in_box(c, self + S::tab_boxes + 0x20, x, y))
		tab = 2;
	rc::wr32(c.mem, self + S::hover_tab, u32(tab));
	if (i32(c, self + S::shown_tab) != tab) {
		rc::wr32(c.mem, self + S::shown_tab, u32(tab));
		refresh();
	}
	if (!over_leader) civ3::guest_fill(c, self + S::spoken, 0, 8);
	if (!static_cast<uint8_t>(call_method(c, civ3_advisors_hover_tabs, globals::advisors, {u32(x), u32(y)})) && !over_leader) call(c, civ3_tooltip_hide);
}

void foreign_advisor_reset(rc::Cpu& c, uint32_t self) {
	const auto dword = [&](uint32_t at, int32_t v) { rc::wr32(c.mem, self + at, u32(v)); };
	dword(S::said, 0);
	rc::wr8(c.mem, self + 0x34e4, 0);
	dword(S::shown_leader, -1);
	rc::wr8(c.mem, self + S::in_diplomacy, 0);
	dword(0x5ac, 0);
	dword(0x574, 0);
	dword(0x578, 0);
	rc::wr8(c.mem, self + 0x57c, 0);
	rc::wr8(c.mem, self + S::cursor_set, 0);
	for (uint32_t k = 0; k < 8; ++k) dword(S::compared + 4 * k, -1);
	dword(S::highlight, 0);
	dword(S::highlight_hover, 0);
	dword(S::hover_tab, -1);
	dword(S::shown_tab, -1);
	dword(S::hover_leader, -1);
	rc::wr16(c.mem, self + S::deals_of, 0xffff);
	static constexpr int32_t tabs[3][2] = {{0x2df, 0x327}, {0x32b, 0x373}, {0x377, 0x3bf}};
	for (uint32_t k = 0; k < 3; ++k) {
		dword(S::tab_boxes + 0x10 * k, tabs[k][0]);
		dword(S::tab_boxes + 0x10 * k + 8, tabs[k][1]);
		dword(S::tab_boxes + 0x10 * k + 4, 0x122);
		dword(S::tab_boxes + 0x10 * k + 0xc, 0x136);
	}
	rc::wr32(c.mem, self + 0x35e8, call(c, civ3_font_get, {8, 0, 0}));
	rc::wr32(c.mem, self + 0x35f0, call(c, civ3_font_get, {0xc, 1, 0}));
	rc::wr32(c.mem, self + 0x35ec, call(c, civ3_font_get, {8, 4, 0}));
	rc::wr32(c.mem, self + 0x35fc, 0x800024a5);
	dword(0x3600, static_cast<int32_t>(0x80000010));
	dword(0x3604, static_cast<int32_t>(0x8000001f));
	rc::wr32(c.mem, self + 0x3608, 0x80007c00);
	rc::wr32(c.mem, self + 0x360c, 0x800024a5);
	dword(S::box_all + 4, 0x219);
	dword(S::box_all + 0xc, 0x229);
	dword(S::box_none + 4, 0x219);
	dword(S::box_none + 0xc, 0x229);
	dword(0x3610, static_cast<int32_t>(0x80000000));
	dword(S::box_all, 0x2e9);
	dword(S::box_all + 8, 0x333);
	dword(S::box_none, 0x36c);
	dword(S::box_none + 8, 0x3b6);
	for (const uint32_t at : {S::hover_all, S::hover_none, S::was_all, S::was_none}) rc::wr8(c.mem, self + at, 0);
	for (uint32_t k = 0; k < 0x20; ++k) dword(0x3758 + 4 * k, -1);
	const Button button(c, self + S::close_button);
	direct<button_create>(c, button, gaddr<const char>(0), 0x17, 0x3b8, 0x2ce, 0x48, 0x30, gaddr<void>(self), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = globals::advisor_close_sprites + 0x2c * k;
	set(c, globals::temp_str, label(c, 0, 0x6f0));
	direct<button_set_tooltip>(c, button, gaddr<const char>(globals::temp_str));
	call_virtual(c, button.addr, Window::close_slot);
}

void foreign_advisor_on_left(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	call(c, civ3_tooltip_hide);
	const auto hide = [&](uint32_t first, uint32_t n) {
		for (uint32_t k = 0; k < n; ++k) {
			const uint32_t base = box_base(c, self + first + 0x694 * k);
			if (call_method(c, civ3_window_shown, base)) call_virtual(c, base, Window::close_slot);
		}
	};
	const auto show = [&](uint32_t first, uint32_t n, bool refresh) {
		for (uint32_t k = 0; k < n; ++k) {
			const uint32_t base = box_base(c, self + first + 0x694 * k);
			if (call_method(c, civ3_window_shown, base)) continue;
			call_virtual(c, base, Window::open_slot, {0});
			if (refresh) call_virtual(c, box_base(c, self + first + 0x694 * k), 0x124);
		}
	};
	if (in_box(c, self + S::tab_boxes + 0x10, x, y)) {
		call_virtual(c, self + S::scroll_bar, Window::close_slot);
		call(c, civ3_play_sound_effect, {0x15});
		hide(S::box_war, 6);
		show(S::box_trading, 3, true);
		rc::wr32(c.mem, self + S::mode, 1);
	}
	if (in_box(c, self + S::tab_boxes, x, y)) {
		call_virtual(c, self + S::scroll_bar, Window::close_slot);
		call(c, civ3_play_sound_effect, {0x15});
		hide(S::box_trading, 3);
		show(S::box_war, 6, false);
		rc::wr32(c.mem, self + S::mode, 0);
	}
	if (in_box(c, self + S::tab_boxes + 0x20, x, y)) {
		hide(S::box_trading, 3);
		hide(S::box_war, 6);
		civ3::guest_fill(c, self + S::flags, 0, 8);
		const uint16_t chosen = rc::rd16(c.mem, self + S::deals_of);
		if (chosen != 0xffff) rc::wr8(c.mem, self + S::flags + u32(static_cast<int16_t>(chosen)), 1);
		rc::wr32(c.mem, self + S::mode, 2);
	}
	for (int32_t k = 0; k < 8; ++k) {
		if (!in_box(c, self + S::leader_boxes + 0x10 * u32(k), x, y)) continue;
		const int32_t p = i32(c, self + S::compared + 4 * u32(k));
		if (p == -1 || (p != me(c) && !met(c, me(c), p))) continue;
		call_virtual(c, self + S::scroll_bar, Window::close_slot);
		call(c, civ3_play_sound_effect, {0x19});
		rc::wr32(c.mem, self + S::deals_scroll, 0);
		const uint32_t flag = self + S::flags + u32(k);
		const uint8_t was = rc::rd8(c.mem, flag);
		const uint32_t shift = platform::input::asynchronous_key_state(c, 0x10);
		if ((shift & 0xff00) && i32(c, self + S::mode) != 2) {
			bool other = !was;
			for (int32_t j = 0; !other && j < 8; ++j)
				if (j != k && rc::rd8(c.mem, self + S::flags + u32(j))) other = true;
			if (other) rc::wr8(c.mem, flag, !was);
		} else {
			civ3::guest_fill(c, self + S::flags, 0, 8);
			rc::wr8(c.mem, flag, 1);
			if (i32(c, self + S::mode) == 2)
				rc::wr16(c.mem, self + S::deals_of, static_cast<uint16_t>(i32(c, self + S::compared + 4 * u32(k)) == me(c) ? -1 : k));
		}
	}
	const auto mark = [&](uint32_t box, uint32_t on) {
		if (!in_box(c, self + box, x, y)) return;
		const int32_t mode = i32(c, self + S::mode);
		if (mode != 0 && mode != 1) return;
		call(c, civ3_play_sound_effect, {0xd});
		const uint32_t first = mode == 0 ? S::box_war : S::box_trading;
		for (uint32_t k = 0, n = mode == 0 ? 6 : 3; k < n; ++k) {
			const uint32_t one = self + first + 0x694 * k;
			if (call_method(c, civ3_window_shown, box_base(c, one))) call_method(c, civ3_check_box_set_checked, one, {on});
		}
	};
	mark(S::box_all, 1);
	mark(S::box_none, 0);
	call_method(c, civ3_advisor_click, self, {u32(x), u32(y)});
	call_virtual(c, self, Window::refresh_slot);
	call_virtual(c, self, 0x128);
}

namespace {

// Each other civilization in the game that the player met and that the list
// lacks, by a call of f.
template <class F>
void each_unlisted(rc::Cpu& c, uint32_t self, F f) {
	for (int32_t p = 0; p < 32; ++p) {
		if (!in_game(c, p) || player(c, u32(p)).id() == 0 || p == me(c)) continue;
		bool listed = false;
		for (uint32_t k = 0; k < 8; ++k)
			if (i32(c, self + S::compared + 4 * k) == p) listed = true;
		if (listed || !met(c, me(c), p)) continue;
		if (f(p)) return;
	}
}

} // namespace

void foreign_advisor_on_button(rc::Cpu& c, uint32_t self, int32_t id) {
	// The menu and the popup, where the original's frame has them; the calls
	// go below them.
	constexpr uint32_t depth = 0x4894;
	const uint32_t menu = c.esp - 0x4874;
	const GamePopup popup(c, c.esp - 0x26c0);
	method_at(c, depth, civ3_context_menu_construct, menu);
	if (id == 0x17) {
		virtual_at(c, depth, rc::rd32(c.mem, self + 0x130), 0xd4, {0});
		method_at(c, depth, civ3_context_menu_destruct, menu);
		return;
	}
	const int32_t mode = i32(c, self + S::mode);
	if (mode == 0 && id > -1 && id < 6) {
		const uint32_t at = self + 0x600 + u32(id);
		rc::wr8(c.mem, at, !rc::rd8(c.mem, at));
	} else if (mode == 1 && id > -1 && id < 3) {
		const uint32_t at = self + 0x606 + u32(id);
		rc::wr8(c.mem, at, !rc::rd8(c.mem, at));
	}
	if (id == 0x16) {
		method_at(c, depth, civ3_context_menu_make_window, menu, {0});
		int32_t items = 0;
		each_unlisted(c, self, [&](int32_t p) {
			const uint32_t name = method_at(c, depth, civ3_player_civ_formal_name, player(c, u32(p)).addr);
			method_at(c, depth, civ3_context_menu_add_item, menu, {u32(items), name, 0, 0});
			++items;
			return false;
		});
		if (items > 0) {
			// The one shown alone is the place the choice takes.
			int32_t alone = -1;
			for (int32_t k = 0; k < 8; ++k) {
				if (!rc::rd8(c.mem, self + S::flags + u32(k))) continue;
				bool other = false;
				for (int32_t j = 0; j < 8; ++j)
					if (j != k && rc::rd8(c.mem, self + S::flags + u32(j))) other = true;
				if (!other) alone = k;
			}
			method_at(c, depth, civ3_context_menu_open, menu, {0x50, 0x7e, 0});
			const auto chosen = static_cast<int32_t>(method_at(c, depth, civ3_context_menu_chosen, menu));
			const int32_t item = chosen < 0x100 && chosen >= 0 ? i32(c, menu + 0x580 + 0x1c * u32(chosen)) : -1;
			if (alone > 0) {
				if (item > -1) {
					int32_t n = 0;
					each_unlisted(c, self, [&](int32_t p) {
						if (n != item) {
							++n;
							return false;
						}
						rc::wr32(c.mem, self + S::compared + 4 * u32(alone), u32(p));
						virtual_at(c, depth, self, Window::refresh_slot);
						return true;
					});
				}
			} else {
				construct_game_popup(c, depth, popup);
				virtual_at(c, depth, popup.addr, 0x170, {globals::script_path, globals::str_more_civs, ~0u, 0, 0, 0});
				method_at(c, depth, civ3_popup_show, popup.addr, {0, 0});
				destroy_game_popup(c, depth, popup);
			}
		}
	}
	virtual_at(c, depth, self, Window::refresh_slot);
	virtual_at(c, depth, self, 0x128);
	method_at(c, depth, civ3_context_menu_destruct, menu);
}

void foreign_advisor_on_double(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	for (int32_t k = 0; k < 8; ++k) {
		if (!in_box(c, self + S::leader_boxes + 0x10 * u32(k), x, y)) continue;
		const auto p = [&] { return i32(c, self + S::compared + 4 * u32(k)); };
		if (p() == -1 || !met(c, me(c), p())) continue;
		if (rc::rd8(c.mem, globals::diplomacy_form_is_open)) {
			if (p() == i32(c, globals::diplomacy_form_other)) call_virtual(c, rc::rd32(c.mem, self + 0x130), Window::close_slot);
			continue;
		}
		if (!direct<players::would_meet_with>(c, player(c, u32(p())), me(c))) {
			const uint32_t form = direct<get_popup_form>(c).addr;
			call(c, civ3_text_param_string, {0, call_method(c, civ3_player_civ_noun, player(c, u32(p())).addr), ~0u, ~0u});
			const uint32_t flag = static_cast<uint8_t>(call(c, civ3_is_multiplayer)) ? 0x4000 : 0;
			call_virtual(c, form, 0x170, {globals::script_path, globals::str_no_diplomacy, ~0u, 0, flag, 0});
			call_method(c, civ3_popup_show, form, {0, 0});
			continue;
		}
		rc::wr8(c.mem, self + S::in_diplomacy, 1);
		call_virtual(c, rc::rd32(c.mem, self + 0x130), Window::close_slot);
		call_virtual(c, self, Window::close_slot);
		direct<diplomacy_form_do_diplomacy>(c, DiplomacyForm(c, globals::diplomacy_form), ~0u, 0u, p(), 1u, 0u, 0u, 0u, 0u);
		call_virtual(c, globals::advisors, 0x110, {2, 0, 0});
		direct<window_open>(c, Window(c, globals::advisors), 0u);
		direct<window_open>(c, Window(c, self), 0u);
		rc::wr8(c.mem, self + S::in_diplomacy, 0);
	}
}

void foreign_advisor_on_right(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	// The menu, where the original's frame has it; the calls go below it.
	constexpr uint32_t depth = 0x21e0;
	const uint32_t menu = c.esp - 0x21c0;
	method_at(c, depth, civ3_context_menu_construct, menu);
	const bool row = y >= 0x122 && y < 0x136;
	const Civilopedia pedia(c, globals::civilopedia);
	if (row && x >= 0x2df && x < 0x327) {
		direct_at<civilopedia_open>(c, depth, pedia, globals::str_gcon_agreements, static_cast<uint8_t>(1));
	} else if (row && x >= 0x32b && x < 0x373) {
		direct_at<civilopedia_open>(c, depth, pedia, globals::str_gcon_trade, static_cast<uint8_t>(1));
	} else if (row && x >= 0x377 && x < 0x3bf) {
		direct_at<civilopedia_open>(c, depth, pedia, globals::str_gcon_agreements, static_cast<uint8_t>(1));
	} else {
		for (int32_t k = 0; k < 8; ++k) {
			if (!in_box(c, self + S::leader_boxes + 0x10 * u32(k), x, y)) continue;
			if ((static_cast<uint16_t>(civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10)) & 0xff00) && k != 0) {
				method_at(c, depth, civ3_context_menu_make_window, menu, {0});
				int32_t items = 0;
				each_unlisted(c, self, [&](int32_t p) {
					const uint32_t name = method_at(c, depth, civ3_player_civ_formal_name, player(c, u32(p)).addr);
					method_at(c, depth, civ3_context_menu_add_item, menu, {u32(items), name, 0, 0});
					++items;
					return false;
				});
				if (items > 0) {
					method_at(c, depth, civ3_context_menu_open, menu, {u32(x), u32(y), 0});
					const auto chosen = static_cast<int32_t>(method_at(c, depth, civ3_context_menu_chosen, menu));
					const int32_t item = chosen < 0x100 && chosen >= 0 ? i32(c, menu + 0x580 + 0x1c * u32(chosen)) : -1;
					int32_t n = 0;
					each_unlisted(c, self, [&](int32_t p) {
						if (n != item) {
							++n;
							return false;
						}
						rc::wr32(c.mem, self + S::compared + 4 * u32(k), u32(p));
						virtual_at(c, depth, self, Window::refresh_slot);
						return true;
					});
				}
			} else {
				const int32_t p = i32(c, self + S::compared + 4 * u32(k));
				if (p == me(c) || met(c, me(c), p)) {
					const int32_t link = direct_at<civilopedia_link>(c, depth, pedia, player(c, u32(p)).race().get(), 0xc);
					direct_at<civilopedia_show_entry>(c, depth, pedia, link, static_cast<uint8_t>(1));
				}
			}
			break;
		}
	}
	method_at(c, depth, civ3_context_menu_destruct, menu);
}

int32_t foreign_advisor_next_word_kind(rc::Cpu& c, uint32_t self) {
	Field<int32_t> said(c.mem, self + S::said);
	said = said.get() + 1;
	if (said.get() == 3) said = 0;
	return said;
}

int32_t foreign_advisor_first_spoken(rc::Cpu& c, uint32_t self) {
	for (int32_t k = 0; k < 8; ++k)
		if (rc::rd8(c.mem, self + S::spoken + u32(k))) return k;
	return 0;
}

bool foreign_advice_text(rc::Cpu& c, uint32_t self, int32_t which, int32_t kind) {
	// Its frame's 0x14 bytes and four registers saved.
	constexpr uint32_t depth = 0x24;
	const auto compared = [&](int32_t k) { return i32(c, self + S::compared + 4 * u32(k)); };
	if (which == -1) {
		const auto known = [&](int32_t k) { return compared(k) != -1 && met(c, me(c), compared(k)); };
		int32_t count = 0;
		for (int32_t k = 1; k < 8; ++k)
			if (known(k)) ++count;
		if (!count) return false;
		int32_t left = static_cast<int32_t>(call_at(c, depth, civ3_rand)) % count;
		for (int32_t k = 1; k < 8; ++k) {
			if (!known(k)) continue;
			if (left == 0) {
				kind = static_cast<int32_t>(call_at(c, depth, civ3_rand)) % 3;
				which = k;
			}
			--left;
		}
		if (which == -1) return false;
	}
	const int32_t other = compared(which);
	const Player them = player(c, u32(other));
	method_at(c, depth, civ3_surface_reset_links, self + 0x274);
	// The text parameters' last two arguments go on the stack before the
	// text is asked for.
	const auto param = [&](uint32_t n, uint32_t text) { call_at(c, depth, civ3_text_param_string, {n, text, ~0u, ~0u}); };
	const auto adjective = [&] { return direct_at<players::civ_adjective>(c, depth + 8, them).addr; };
	const auto noun = [&] { return direct_at<players::civ_noun>(c, depth + 8, them).addr; };
	const auto advisor_key = [&](uint32_t key) {
		const auto advisor = static_cast<int32_t>(virtual_at(c, depth + 4, self, 0x170));
		direct_at<advisor_say_key>(c, depth, AdvisorWords(c, globals::advisor_words), advisor, key);
	};
	const auto opened = [&] {
		rc::wr32(c.mem, self + 0x5ac, platform::timer::milliseconds(c));
		rc::wr8(c.mem, self + 0x57c, 0);
	};
	const auto say = [&](uint32_t key) {
		opened();
		advisor_key(key);
		method_at(c, depth, civ3_window_refresh, self);
		return true;
	};
	const bool relations = rc::rd32(c.mem, self + S::mode) == 0;
	if (kind == 0) {
		// Its mood toward the player, in the words of the labels' lines
		// 0x1c to 0x20.
		param(0, noun());
		const int32_t mood = direct_at<players::mood_toward>(c, depth, them, me(c), 0);
		const auto line = [&](uint32_t k) { return self + 0x62c + 0x104 * k; };
		const auto mood_word = [&](uint32_t k, int32_t value, uint32_t key) {
			param(1, line(k));
			Field<int32_t>(c.mem, globals::advice_value) = value;
			method_at(c, depth, civ3_window_refresh, globals::advisors);
			advisor_key(key);
		};
		if (mood == 0 || mood == 1) mood_word(0x1c + (mood != 0), 0, globals::str_fa_happiness_1);
		if (mood == 2) mood_word(0x1e, 0, globals::str_fa_happiness_1);
		else if (mood == 3 || mood == 4) mood_word(0x1f + (mood != 3), 2, globals::str_fa_happiness_2);
		opened();
		method_at(c, depth, civ3_window_refresh, self);
		return true;
	}
	const Player mine = player(c, rc::rd32(c.mem, globals::screen_player));
	if (relations && kind == 1) {
		// The strongest attack of the units of theirs that the player sees
		// or knows of through an embassy or spy, kept by player.
		Field<int32_t> best(c.mem, self + 0x3758 + 4 * u32(other));
		const civ3::Ptr<civ3::biq::UnitType> types = the_scenario(c).unit_types();
		const Map map = the_map(c);
		const IdList units = the_unit_list(c);
		for (int32_t k = 0; k <= units.last(); ++k) {
			const Unit u = find_unit(units, k);
			if (!u || u.owner() != other) continue;
			const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xffff) >> 1)) & 0xffff);
			const Tile at = map::tile(c, map, index), on = map::tile_at(c, u.x(), u.y());
			const uint32_t seen = at.visible()[0] | at.visible()[1] | on.visible()[2] | on.visible_by_recon();
			if (!(seen & (1u << (u32(mine.id()) & 31))) && !direct_at<players::embassy_or_spy>(c, depth, mine, other))
				continue;
			if (best == -1 || types[u32(u.type())].attack() > types[u32(best.get())].attack()) best = u.type();
		}
		if (best == -1) {
			param(0, adjective());
			return say(globals::str_fa_no_knowledge);
		}
		param(0, noun());
		param(1, types[u32(best.get())].name().addr);
		return say(globals::str_fa_best_unit);
	}
	if (relations && kind == 2) {
		param(0, adjective());
		param(1, direct_at<culture_compare_text>(c, depth + 8, globals::unknown_00a2a7e8, mine.culture().total(),
		                                         them.culture().total()));
		return say(globals::str_fa_cultural);
	}
	if (relations || (kind != 1 && kind != 2)) return true;
	// Trade: a good that they could sell the player (1) or the player them
	// (2), with a trade route between them.
	if (!direct_at<players::trade_route_to>(c, depth, mine, other, true)) {
		param(0, adjective());
		return say(globals::str_fa_no_can_trade);
	}
	const Player seller = kind == 1 ? them : mine;
	const int32_t buyer = kind == 1 ? me(c) : other;
	for (int32_t g = 0; g < the_scenario(c).resource_count(); ++g) {
		if (!direct_at<players::can_export>(c, depth, seller, buyer, g, true, 1, true)) continue;
		param(0, noun());
		param(1, the_scenario(c).resources()[u32(g)].name().addr);
		return say(kind == 1 ? globals::str_fa_import_good : globals::str_fa_export_good);
	}
	param(0, noun());
	return say(kind == 1 ? globals::str_fa_no_surplus : globals::str_fa_we_no_surplus);
}

void foreign_advisor_arrange(rc::Cpu& c, uint32_t self) {
	call_virtual(c, self + ForeignScreen::close_button, Window::open_slot, {0});
	const int32_t sp = me(c);
	const uint32_t bits = the_game(c).player_bits();
	int32_t met = 0;
	for (int32_t p = 0; p < 32; ++p) {
		const int32_t id = player(c, u32(p)).id();
		if ((bits & (1u << (id & 31))) && id != 0 && p != sp && (player(c, u32(sp)).contact()[u32(p)] & 1)) ++met;
	}
	if (met > 7) call_virtual(c, self + ForeignScreen::more_civs_button, Window::open_slot, {0});
}

} // namespace civ3::ui

CIV3_ADAPTER(foreign_advisor_arrange, civ3::ui::foreign_advisor_arrange);

CIV3_ADAPTER(foreign_advisor_knows_pair, civ3::ui::foreign_advisor_knows_pair);
CIV3_ADAPTER(foreign_advisor_knows_triple, civ3::ui::foreign_advisor_knows_triple);
CIV3_ADAPTER(foreign_advisor_count_crossing, civ3::ui::foreign_advisor_count_crossing);
CIV3_ADAPTER(foreign_advisor_draw_line, civ3::ui::foreign_advisor_draw_line);
CIV3_ADAPTER(foreign_advisor_draw_triangle, civ3::ui::foreign_advisor_draw_triangle);
CIV3_ADAPTER(foreign_advisor_draw_relations, civ3::ui::foreign_advisor_draw_relations);
CIV3_ADAPTER(foreign_advisor_draw_trade, civ3::ui::foreign_advisor_draw_trade);
CIV3_ADAPTER(foreign_advisor_draw_leaders, civ3::ui::foreign_advisor_draw_leaders);
CIV3_ADAPTER(foreign_advisor_draw_relations_panel, civ3::ui::foreign_advisor_draw_relations_panel);
CIV3_ADAPTER(foreign_advisor_draw_trade_panel, civ3::ui::foreign_advisor_draw_trade_panel);
CIV3_ADAPTER(foreign_advisor_draw_deals_panel, civ3::ui::foreign_advisor_draw_deals_panel);
CIV3_ADAPTER(foreign_advisor_draw_title, civ3::ui::foreign_advisor_draw_title);
CIV3_ADAPTER(foreign_advisor_draw_names, civ3::ui::foreign_advisor_draw_names);
CIV3_ADAPTER(foreign_advisor_draw_buttons, civ3::ui::foreign_advisor_draw_buttons);
CIV3_ADAPTER(foreign_advisor_draw, civ3::ui::foreign_advisor_draw);
CIV3_ADAPTER(foreign_advisor_poll, civ3::ui::foreign_advisor_poll);
CIV3_ADAPTER(foreign_advisor_can_close, civ3::ui::foreign_advisor_can_close);
CIV3_ADAPTER(foreign_advisor_kind, civ3::ui::foreign_advisor_kind);
CIV3_ADAPTER(foreign_advisor_in_diplomacy, civ3::ui::foreign_advisor_in_diplomacy);
CIV3_ADAPTER(foreign_advisor_scrolled, civ3::ui::foreign_advisor_scrolled);
CIV3_ADAPTER(foreign_advisor_reset, civ3::ui::foreign_advisor_reset);
CIV3_ADAPTER(foreign_advisor_on_move, civ3::ui::foreign_advisor_on_move);
CIV3_ADAPTER(foreign_advisor_on_left, civ3::ui::foreign_advisor_on_left);
CIV3_ADAPTER(foreign_advisor_on_button, civ3::ui::foreign_advisor_on_button);
CIV3_ADAPTER(foreign_advisor_on_double, civ3::ui::foreign_advisor_on_double);
CIV3_ADAPTER(foreign_advisor_on_right, civ3::ui::foreign_advisor_on_right);
CIV3_ADAPTER(foreign_advisor_next_word_kind, civ3::ui::foreign_advisor_next_word_kind);
CIV3_ADAPTER(foreign_advisor_first_spoken, civ3::ui::foreign_advisor_first_spoken);
CIV3_ADAPTER(foreign_advice_text, civ3::ui::foreign_advice_text);

// A scroll bar's tracking (slot 0xe4, of this form and of others): taken
// as its setting, slot 0xe8 of the same window.
CIV3_THISCALL(window_scroll_tracked, 2) { return civ3::call_virtual(c, c.ecx, 0xe8, {A(0), A(1)}); }

// The screen's members: the advisors' base, a DataIO (0x5b8, "FAXX",
// ForeignRecord below), two buttons (0x38f0 and 0x3fc4), two arrays of check
// boxes (six at 0x4698, three at 0x6e10) and a scroll bar (0x81cc).
namespace {
constexpr uint32_t faxx_at = 0x5b8;

// The FAXX record's object at the screen's 0x5b8, which advisors.cpp's
// set-up of the screen reads by the screen's offsets (in brackets).
struct ForeignRecordLayout {
	civ3::embed<civ3::DataIO> io;      // 0x00 [0x5b8], "FAXX"
	int32_t mode;                      // 0x1c [0x5d4], which group of check boxes shows: 0 or 1; 0 when made
	int32_t compared[8];               // 0x20 [0x5d8], the players it compares, -1 for none
	uint8_t compared_flags[8];         // 0x40 [0x5f8], a flag of each (the other is the screen's 0x37f1); the first 1 when made
	uint8_t mode_0_boxes[6];           // 0x48 [0x600], the first group's check boxes: the first two set when made
	uint8_t mode_1_boxes[3];           // 0x4e [0x606], the second's
	uint8_t pad0[0x54 - 0x51];
	// The screen player, then for each of the players 1 to 7 the last player
	// from it on who is in the game, played by a person and not the screen
	// player, as made.
	int32_t people[8];                 // 0x54 [0x60c]
};
static_assert(offsetof(ForeignRecordLayout, mode) == 0x1c);
static_assert(offsetof(ForeignRecordLayout, compared) == 0x20);
static_assert(offsetof(ForeignRecordLayout, compared_flags) == 0x40);
static_assert(offsetof(ForeignRecordLayout, mode_0_boxes) == 0x48);
static_assert(offsetof(ForeignRecordLayout, mode_1_boxes) == 0x4e);
static_assert(offsetof(ForeignRecordLayout, people) == 0x54);
static_assert(sizeof(ForeignRecordLayout) == 0x74);

struct ForeignRecord : civ3::View<ForeignRecord, ForeignRecordLayout> {
	using View::View;
	CIV3_FIELDS(io, mode, compared, compared_flags, mode_0_boxes, mode_1_boxes, people)
};

// Its block, from the mode to the people.
constexpr civ3::SavedRange<ForeignRecord> foreign_block = CIV3_SAVED(ForeignRecord, mode, people);
constexpr uint32_t foreign_buttons[2] = {0x38f0, 0x3fc4}, foreign_bar_at = 0x81cc;
struct BoxArray {
	uint32_t at, count;
};
constexpr BoxArray foreign_boxes[2] = {{0x4698, 6}, {0x6e10, 3}};
constexpr uint32_t check_box_size = 0x694;
// The leaders' places, by the slot of the screen: the corners of each
// leader's box (0x3830, 16 bytes each, their right and bottom 0x72 past
// their left and top) and the two dwords at 0x3614 and 0x3634.
constexpr int32_t leader_left[8] = {0x16b, 0xb9, 0x210, 0x6b, 0x263, 0xb9, 0x210, 0x16b};
constexpr int32_t leader_top[8] = {0x63, 0xad, 0xad, 0x15e, 0x15e, 0x20e, 0x20e, 0x255};
constexpr int32_t leader_3614[8] = {0x1a4, 0xf2, 0x249, 0xa4, 0x29c, 0xf2, 0x249, 0x1a4};
constexpr int32_t leader_3634[8] = {0x9c, 0xe6, 0xe6, 0x197, 0x197, 0x247, 0x247, 0x28e};
} // namespace

CIV3_THISCALL(foreign_advisor_construct, 0) {
	const uint32_t a = c.ecx;
	civ3::ui::construct_advisor_base(c, a);
	civ3::call_method(c, civ3_dataio_construct, a + faxx_at);
	for (const uint32_t at : foreign_buttons) civ3::ui::construct_button(c, a + at);
	for (const BoxArray& b : foreign_boxes)
		civ3::direct<civ3::crt::eh_vector_vb_constructor_iterator>(c, civ3::gaddr<void>(a + b.at), check_box_size,
			static_cast<int32_t>(b.count), civ3::entries::check_box_construct,
			civ3::entries::check_box_complete_destruct);
	civ3::ui::construct_scroll_bar(c, a + foreign_bar_at);
	civ3::ui::set_form_vtables(c, a, civ3::globals::foreign_advisor_vtable, civ3::globals::foreign_advisor_part_vtable);
	ForeignRecord(c, a + faxx_at).io().vtable() = civ3::globals::foreign_advisor_dataio_vtable;
	for (uint32_t k = 0; k < 0x2c; ++k) rc::wr8(c.mem, a + 0x62c + 0x104 * k, 0);
	for (uint32_t k = 0; k < 6; ++k) rc::wr32(c.mem, a + 0x35fc + 4 * k, 0xffffffffu);
	// The screen player, then for each of the players 1 to 7 the last
	// player from it on who is in the game, played by a person and not the
	// screen player (the original's loop, which starts each search at the
	// slot's own player).
	const int32_t me = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::screen_player));
	const ForeignRecord record(c, a + faxx_at);
	record.people()[0] = me;
	const civ3::Game game = civ3::the_game(c);
	for (int32_t k = 1; k < 8; ++k)
		for (int32_t j = k; j < 32; ++j) {
			const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::the_players(c)[static_cast<uint32_t>(j)].id().get()) & 31);
			if ((game.player_bits() & bit) && j != me && (game.human_players() & bit))
				record.people()[static_cast<uint32_t>(k)] = j;
		}
	for (uint32_t k = 0; k < 8; ++k) {
		rc::wr8(c.mem, a + 0x37f1 + k, 0);
		record.compared_flags()[k] = 0;
		const uint32_t box = a + 0x3830 + 16 * k;
		rc::wr32(c.mem, box, static_cast<uint32_t>(leader_left[k]));
		rc::wr32(c.mem, box + 4, static_cast<uint32_t>(leader_top[k]));
		rc::wr32(c.mem, box + 8, static_cast<uint32_t>(leader_left[k] + 0x72));
		rc::wr32(c.mem, box + 12, static_cast<uint32_t>(leader_top[k] + 0x72));
		rc::wr32(c.mem, a + 0x3614 + 4 * k, static_cast<uint32_t>(leader_3614[k]));
		rc::wr32(c.mem, a + 0x3634 + 4 * k, static_cast<uint32_t>(leader_3634[k]));
	}
	record.compared_flags()[0] = 1;
	for (uint32_t k = 0; k < 6; ++k) record.mode_0_boxes()[k] = k < 2 ? 1 : 0;
	for (uint32_t k = 0; k < 3; ++k) record.mode_1_boxes()[k] = k < 2 ? 1 : 0;
	record.mode() = 0;
	record.io().fourcc() = civ3::record_code(c.mem + civ3::globals::str_faxx, true);
	record.io().set_block(c, record, foreign_block);
	return a;
}

// The members' destructors, the last first; it leaves the vtables as they
// are.
CIV3_THISCALL(foreign_advisor_destruct, 0) {
	const uint32_t a = c.ecx;
	civ3::ui::destruct_scroll_bar<true>(c, a + foreign_bar_at);
	for (int k = 1; k >= 0; --k)
		civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(a + foreign_boxes[k].at), check_box_size,
		                                                       foreign_boxes[k].count,
		                                                       civ3::entries::check_box_complete_destruct);
	civ3::ui::destruct_button_inline(c, a + foreign_buttons[1]);
	civ3::ui::destruct_button_inline(c, a + foreign_buttons[0]);
	civ3::call_method(c, civ3_dataio_destruct, a + faxx_at);
	civ3::ui::destruct_advisor_base(c, a);
	return c.eax;
}

// The deleting destructor (the vtable's slot 0).
CIV3_THISCALL(foreign_advisor_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	civ3::call_method(c, civ3_foreign_advisor_destruct, self);
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}

// The same from the second base's vtable (0x66c91c, slot 0xc).
CIV3_THISCALL(foreign_advisor_base_delete, 1) {
	const uint32_t flags = A(0);
	c.ecx -= 0x274;
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_foreign_advisor_destruct, self);
	if (flags & 1) civ3::call(c, civ3_operator_delete, {self});
	return self;
}

// The same from its DataIO base's vtable (0x66c908, slot 0), the base at
// 0x5b8: a jump to the deleting destructor.
CIV3_THISCALL(foreign_advisor_dataio_delete, 1) {
	return civ3::call_method(c, civ3_foreign_advisor_delete, c.ecx - 0x5b8, {A(0)});
}

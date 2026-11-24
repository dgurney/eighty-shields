// The foreign advisor's screen (civ3/include/civ3/ui/advisor_foreign.h).

#include "civ3/ui/art_assets.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/city_form.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/guest/code.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/game/audio.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/native/advisor_foreign.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/diplomacy_draw.h"
#include "civ3/ui/popup.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_fa_best_unit, "FA_BEST_UNIT");
CIV3_STRING(str_fa_cultural, "FA_CULTURAL");
CIV3_STRING(str_fa_export_good, "FA_EXPORT_GOOD");
CIV3_STRING(str_fa_happiness_1, "FA_HAPPINESS_1");
CIV3_STRING(str_fa_happiness_2, "FA_HAPPINESS_2");
CIV3_STRING(str_fa_import_good, "FA_IMPORT_GOOD");
CIV3_STRING(str_fa_no_can_trade, "FA_NO_CAN_TRADE");
CIV3_STRING(str_fa_no_knowledge, "FA_NO_KNOWLEDGE");
CIV3_STRING(str_fa_no_surplus, "FA_NO_SURPLUS");
CIV3_STRING(str_fa_we_no_surplus, "FA_WE_NO_SURPLUS");
CIV3_STRING(str_faxx, "FAXX");
CIV3_STRING(str_more_civs, "MORE_CIVS_FA_1");

} // namespace source_literals
} // namespace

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

// The panel strings' order in the screen's 46 loaded labels.
enum Label : uint32_t {
	triangle = 8,
	alliance = 12,
	tab_relations = 14,
	tab_trade = 15,
	tab_deals = 16,
	title = 17,
	trading = 18,
	route = 19,
	embargo = 20,
	triangle_right = 21,
	war = 22,
	peace = 23,
	pact = 24,
	passage = 25,
	of = 33,
	all = 34,
	none = 35,
	deals_choose = 41,
	deals_none = 42,
	mpp = 43,
};

enum class RelationBox : uint32_t { war, peace, pact, passage, alliance, mpp, trading, route, embargo };


CIV3_GLOBAL(foreign_background, advisor_background, Surface);
CIV3_GLOBAL(foreign_lines, opengl_renderer, LineRenderer);
CIV3_GLOBAL(foreign_cursor, city_cursor, Sprite);
CIV3_GLOBAL(foreign_cursor_x, city_cursor_x, int32_t);
CIV3_GLOBAL(foreign_cursor_y, city_cursor_y, int32_t);
CIV3_GLOBAL(relations_tab_art, foreign_tab_sprite, Sprite);
CIV3_GLOBAL(trade_tab_art, foreign_trade_tab_sprite, Sprite);
CIV3_GLOBAL(deals_tab_art, foreign_deals_sprite, Sprite);
CIV3_GLOBAL(embassy_art, embassy_picture, Sprite);
// culture_compare_text ignores this receiver, but the original passes it.
CIV3_GLOBAL(culture_comparison_receiver, unknown_00a2a7e8, uint8_t);

struct HighlightSprite : View<HighlightSprite, FlcMediaObjectLayout> {
	using View::View;
	CIV3_VIRTUAL(palette, jgl_sprite::palette, gaddr<JglPalette>())
};

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t me(rc::Cpu& c) { return civ3::the_main_screen(c).screen_player().get(); }
bool in_game(rc::Cpu& c, int32_t p) { return (the_game(c).player_bits() & (1u << (player(c, u32(p)).id() & 31))) != 0; }
uint32_t treaties(rc::Cpu& c, int32_t a, int32_t b) { return player(c, u32(a)).treaties()[b]; }
bool met(rc::Cpu& c, int32_t a, int32_t b) { return (player(c, u32(a)).contact()[u32(b)] & 1) != 0; }
uint32_t deals(rc::Cpu& c, int32_t a, int32_t b) { return player(c, u32(a)).lists()[u32(b)].head().get(); }

// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
// for each, even for those of both formats, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[offset / sizeof(uint32_t)].get()).addr;
}

void append(rc::Cpu& c, uint32_t at, uint32_t text) { Bytes(c, at).strcat(Bytes(c, text)); }
void set(rc::Cpu& c, uint32_t at, uint32_t text) {
	Bytes(c, at).at<uint8_t>(0) = 0;
	append(c, at, text);
}
uint32_t length(rc::Cpu& c, uint32_t at) { return u32(static_cast<int32_t>(Bytes(c, at).str().size())); }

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
		if (ForeignAdvisor(c, self).record().compared()[u32(k)].get() == p) return k;
	return -1;
}

bool in_box(UiRect rect, int32_t x, int32_t y) {
	return x >= rect.left() && x <= rect.right() && y <= rect.bottom() && y >= rect.top();
}

void set_city_cursor(rc::Cpu& c, uint32_t self) {
	if (ForeignAdvisor(c, self).cursor_set().get()) return;
	civ3::direct<civ3::engine::window_set_cursor_image>(c, civ3::Window(c, self), gaddr<Sprite>(foreign_cursor(c).addr), foreign_cursor_x(c).get(), foreign_cursor_y(c).get());
	ForeignAdvisor(c, self).cursor_set() = 1;
}

// Whether the screen may tell of the two: the debug bits' 4 outside a network
// game, one of them the player, or both met with an embassy or spy with one.
bool debug_shows(rc::Cpu& c) {
	if (civ3::direct<civ3::net::is_multiplayer>(c)) return false;
	Game game = the_game(c);
	if (civ3::direct<civ3::net::is_multiplayer>(c)) game.debug_bits() &= ~0x0cu;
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
		Field<int32_t> one = ForeignAdvisor(c, self).line_counts()[(x * 8 + y)], other = ForeignAdvisor(c, self).line_counts()[(y * 8 + x)];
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
	const LineRenderer gl = foreign_lines(c);
	const auto xs = [&](int32_t k) { return ForeignAdvisor(c, self).leader_xs()[u32(k)].get(); };
	const auto ys = [&](int32_t k) { return ForeignAdvisor(c, self).leader_ys()[u32(k)].get(); };
	int32_t x1 = xs(a), y1 = ys(a), x2 = xs(b), y2 = ys(b);
	if (x1 >= x2) {
		std::swap(x1, x2);
		std::swap(y1, y2);
	}
	// Lines already between the two move this one aside, across the slope.
	const int32_t shift = ForeignAdvisor(c, self).line_counts()[u32(b + a * 8)].get() * 0xc;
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
	civ3::direct<civ3::engine::opengl_set_line_width>(c, gl, 3);
	civ3::direct<civ3::engine::opengl_set_color>(c, gl, color);
	civ3::direct<civ3::engine::opengl_draw_line>(c, gl, x1, y1, x2, y2);
	for (const int32_t at : {b + a * 8, a + b * 8}) {
		Field<int32_t> count = ForeignAdvisor(c, self).line_counts()[u32(at)];
		count = count.get() + 1;
	}
}

void foreign_advisor_draw_triangle(rc::Cpu& c, uint32_t self, int32_t a, int32_t b, int32_t d, uint32_t color) {
	const LineRenderer gl = foreign_lines(c);
	const auto xs = [&](int32_t k) { return ForeignAdvisor(c, self).leader_xs()[u32(k)].get(); };
	const auto ys = [&](int32_t k) { return ForeignAdvisor(c, self).leader_ys()[u32(k)].get(); };
	int32_t x1 = xs(a), y1 = ys(a), x2 = xs(b), y2 = ys(b);
	if (x1 >= x2) {
		std::swap(x1, x2);
		std::swap(y1, y2);
	}
	const int32_t x3 = xs(d), y3 = ys(d);
	const int32_t cx = (x3 + x2 + x1) / 3, cy = (y2 + y3 + y1) / 3;
	const auto covered = [&] {
		for (const int32_t k : {a, b, d})
			if (in_box(ForeignAdvisor(c, self).leader_boxes()[u32(k)], cx, cy)) return true;
		return false;
	};
	// A meeting point under a leader moves halfway to the screen's middle.
	const int32_t to_x = covered() ? cx + (0x16b - cx) / 2 : cx;
	const int32_t to_y = covered() ? cy + (0x15e - cy) / 2 : cy;
	direct<foreign_advisor_count_crossing>(c, self, a, b, d);
	civ3::direct<civ3::engine::opengl_set_line_width>(c, gl, 3);
	civ3::direct<civ3::engine::opengl_set_color>(c, gl, color);
	civ3::direct<civ3::engine::opengl_stipple_on>(c, gl.addr);
	civ3::direct<civ3::engine::opengl_draw_line>(c, gl, x1, y1, to_x, to_y);
	civ3::direct<civ3::engine::opengl_draw_line>(c, gl, x2, y2, to_x, to_y);
	civ3::direct<civ3::engine::opengl_stipple_off>(c, gl.addr);
	civ3::direct<civ3::engine::opengl_draw_line>(c, gl, x3, y3, to_x, to_y);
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
void draw_triples(rc::Cpu& c, uint32_t self, bool embargo, Field<uint8_t> shown) {
	const auto flag = [&](int32_t k) { return ForeignAdvisor(c, self).record().compared_flags()[u32(k)].get() != 0; };
	for (int32_t a = 1; a < 32; ++a) {
		if (!in_game(c, a)) continue;
		for (int32_t b = 1; b < 32; ++b) {
			if (!in_game(c, b) || a >= b) continue;
			for (int32_t d = 1; d < 32; ++d) {
				if (!in_game(c, d)) continue;
				const int32_t ia = place_of(c, self, a), ib = place_of(c, self, b), id = place_of(c, self, d);
				if (ia == -1 || ib == -1 || id == -1) continue;
				const Player owner = player(c, u32(a));
				const uint32_t targets = (embargo ? owner.embargoes()[u32(d)] : owner.alliances()[u32(d)]).get();
				if (!(targets & (1u << (b & 31)))) continue;
				if (!flag(ia) && !flag(ib) && !flag(id)) continue;
				if (!shown.get()) continue;
				if (!direct<foreign_advisor_knows_triple>(c, self, a, b, d)) continue;
				const uint32_t color = 0x80007984;
				direct<foreign_advisor_draw_triangle>(c, self, ia, ib, id, color);
			}
		}
	}
}

void clear_lines(rc::Cpu& c, uint32_t self) { Bytes(c, ForeignAdvisor(c, self).line_counts().addr).fill(0, 0x100); }

} // namespace

void foreign_advisor_draw_relations(rc::Cpu& c, uint32_t self) {
	clear_lines(c, self);
	draw_triples(c, self, false, ForeignAdvisor(c, self).record().mode_0_boxes()[4]);
	const auto flag = [&](int32_t k) { return ForeignAdvisor(c, self).record().compared_flags()[u32(k)].get() != 0; };
	const ForeignRecord record = ForeignAdvisor(c, self).record();
	each_listed_pair(c, self, [&](int32_t a, int32_t b, int32_t ia, int32_t ib) {
		const bool either = flag(ia) || flag(ib);
		const auto line = [&](uint32_t color) { direct<foreign_advisor_draw_line>(c, self, ia, ib, color); };
		const auto knows = [&] { return direct<foreign_advisor_knows_pair>(c, self, a, b); };
		const bool war = player(c, u32(a)).at_war()[u32(b)] != 0;
		if (war && either && record.mode_0_boxes()[0].get() && knows()) line(0x80007c00);
		if (!war && met(c, a, b) && either && record.mode_0_boxes()[1].get() && knows()) line(0x8000001f);
		if ((treaties(c, a, b) & 5) && met(c, a, b) && either && record.mode_0_boxes()[2].get() && knows()) line(0x80000210);
		if ((treaties(c, a, b) & 2) && met(c, a, b) && either && record.mode_0_boxes()[3].get() && knows()) line(0x80000200);
		if (record.mode_0_boxes()[5].get() && (treaties(c, a, b) & 4) && met(c, a, b) && either) line(0x80004210);
	});
}

void foreign_advisor_draw_trade(rc::Cpu& c, uint32_t self) {
	clear_lines(c, self);
	draw_triples(c, self, true, ForeignAdvisor(c, self).record().mode_1_boxes()[2]);
	const auto flag = [&](int32_t k) { return ForeignAdvisor(c, self).record().compared_flags()[u32(k)].get() != 0; };
	const ForeignRecord record = ForeignAdvisor(c, self).record();
	each_listed_pair(c, self, [&](int32_t a, int32_t b, int32_t ia, int32_t ib) {
		const Player pa = player(c, u32(a));
		const auto trades = [&] { return direct<players::trades_resource_with>(c, pa, b); };
		const auto knows = [&] { return direct<foreign_advisor_knows_pair>(c, self, a, b); };
		if (trades() && (flag(ia) || flag(ib)) && record.mode_1_boxes()[0].get() && knows())
			direct<foreign_advisor_draw_line>(c, self, ia, ib, 0x8000001f);
		if (met(c, a, b) && static_cast<uint8_t>(civ3::direct<civ3::players::trade_route_to>(c,
			civ3::Player(c, pa.addr), b, true)) && !trades() &&
		    (flag(ia) || flag(ib)) && record.mode_1_boxes()[1].get() && knows())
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
	const uint32_t buffer = Frame(c).local<uint8_t[0x300]>(0x300).addr;
	const Surface surface = ForeignAdvisor(c, self).form().surface();
	const auto draw = [&](Sprite sprite, int32_t x, int32_t y) {
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, sprite, surface,
			u32(x), u32(y), civ3::Palette(c, 0));
	};
	const auto slot = [&](int32_t k) { return ForeignAdvisor(c, self).record().compared()[u32(k)].get(); };
	const int32_t hot = ForeignAdvisor(c, self).hover_leader().get();
	if (hot != -1 && !ForeignAdvisor(c, self).record().compared_flags()[u32(hot)].get())
		draw(*ForeignAdvisor(c, self).highlight_hover(), leader_x(hot) - 5, leader_y(hot) - 5);
	// The highlight of the leaders shown, in each player's colours.
	static constexpr struct { int32_t x, y; } marks[8] = {{0x166, 0x5e},  {0xb4, 0xa8},   {0x20b, 0xa8}, {0x66, 0x159},
	                                                      {0x25e, 0x159}, {0xb4, 0x209}, {0x20b, 0x209}, {0x166, 0x250}};
	for (int32_t k = 0; k < 8; ++k) {
		if (!ForeignAdvisor(c, self).record().compared_flags()[u32(k)].get() || slot(k) == -1) continue;
		const int32_t color = player(c, u32(slot(k))).colour();
		if (const uint32_t palette = player_palette(c, color).jgl_palette())
			JglPalette(c, palette).get_entries_at(c, depth, buffer, 0, 0x40);
		const Sprite highlight = *ForeignAdvisor(c, self).highlight();
		const gaddr<JglPalette> target = HighlightSprite(c, highlight.jgl_sprite().get()).palette_at(c, depth);
		JglPalette(c, target.addr).set_entries_at(c, depth, buffer, 0, 0x40);
		draw(*ForeignAdvisor(c, self).highlight(), marks[k].x, marks[k].y);
	}
	// The leaders' pictures, by era and mood; an embassy's mark on those known.
	const auto picture = [&](int32_t p, uint32_t face) {
		const Player who = player(c, u32(p));
		const uint32_t index = u32(who.era().get()) + u32(who.race().get()) * 4;
		return art_assets::leader_pictures(c)[index * 3 + face];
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
			draw(art_assets::leader_pictures(c)[0], leader_x(k), leader_y(k));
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
			draw(embassy_art(c), leader_x(k) - 10, leader_y(k) - 10);
	}
}

namespace {

struct Legend {
	rc::Cpu& c;
	uint32_t self, buffer;
	uint32_t font;
	uint32_t depth;

	// The legend's text, centred over its line, whose ends reach the text from
	// each side, with a tick at each end. `dashed` dashes the line's left part.
	void show(uint32_t text, int32_t y, uint32_t colour, bool dashed = false) {
		const Surface surface = ForeignAdvisor(c, self).form().surface();
		const LineRenderer gl = foreign_lines(c);
		direct_at<civ3::engine::surface_set_style0>(c, depth, surface, colour, ~0u, 2, 2);
		set(c, buffer, text);
		civ3::direct_at<civ3::engine::surface_draw_text_centered_in>(c, depth, surface,
			civ3::DrawingFont(c, font), buffer, 0x302, u32(y), 0xb4, static_cast<int32_t>(length(c, buffer)));
		const auto width = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
			surface, buffer));
		const int32_t inset = (0x9b - width) / 2;
		direct_at<civ3::engine::opengl_set_color>(c, depth, gl, colour);
		const int32_t left = inset + 0x302, right = 0x3b6 - inset;
		if (dashed) direct_at<civ3::engine::opengl_stipple_on>(c, depth, gl.addr);
		direct_at<civ3::engine::opengl_draw_line>(c, depth, gl, 0x302, y + 5, left, y + 5);
		if (dashed) direct_at<civ3::engine::opengl_stipple_off>(c, depth, gl.addr);
		direct_at<civ3::engine::opengl_set_line_width>(c, depth, gl, 1);
		direct_at<civ3::engine::opengl_draw_line>(c, depth, gl, left, y, left, y + 10);
		direct_at<civ3::engine::opengl_draw_line>(c, depth, gl, right, y, right, y + 10);
		direct_at<civ3::engine::opengl_set_line_width>(c, depth, gl, 3);
		direct_at<civ3::engine::opengl_draw_line>(c, depth, gl, right, y + 5, 0x3b6, y + 5);
	}

	// The dashed legend's second line: the words under it.
	void words(int32_t y) {
		const Surface surface = ForeignAdvisor(c, self).form().surface();
		font = civ3::ui::font_get_at(c, depth, 10, 0, 0).addr;
		set(c, buffer, ForeignAdvisor(c, self).labels()[Label::triangle].addr);
		civ3::direct_at<civ3::engine::surface_draw_text_at>(c, depth, surface,
			civ3::DrawingFont(c, font), buffer, 0x302, u32(y), static_cast<int32_t>(length(c, buffer)));
		set(c, buffer, ForeignAdvisor(c, self).labels()[Label::triangle_right].addr);
		civ3::direct_at<civ3::engine::surface_draw_text_right_width_with_font>(c, depth, surface,
			civ3::DrawingFont(c, font), buffer, 0x302, u32(y), 0xb4, static_cast<int32_t>(length(c, buffer)));
	}
};

void refresh_box(rc::Cpu& c, CheckBox box, uint32_t depth) { box.window().window().refresh_at(c, depth); }
void show_box(rc::Cpu& c, CheckBox box, uint32_t depth) {
	box.window().window().open_at(c, depth, 0);
	refresh_box(c, box, depth);
}

void tab_sprite(rc::Cpu& c, uint32_t self, Sprite sprite, uint32_t depth = 0) {
	direct_at<civ3::engine::sprite_draw>(c, depth, sprite, ForeignAdvisor(c, self).form().surface(),
		0x2df, 0x122, civ3::Palette(c, 0));
}

// A tab's title: the hovered or plain colour's text at x.
void tab_title(rc::Cpu& c, uint32_t self, uint32_t font, uint32_t text, int32_t x, int32_t hover, uint32_t depth = 0) {
	const Surface surface = ForeignAdvisor(c, self).form().surface();
	const uint32_t temp = civ3::temp_str(c).addr;
	set(c, temp, ForeignAdvisor(c, self).labels()[text].addr);
	const uint32_t color = ForeignAdvisor(c, self).hover_tab().get() == hover ? 0x80005960 : 0x80000000;
	direct_at<civ3::engine::surface_set_style0>(c, depth, surface, color, ~0u, 2, 2);
	civ3::direct_at<civ3::engine::surface_draw_text_at>(c, depth, surface,
		civ3::DrawingFont(c, font), temp, u32(x), 0x128, static_cast<int32_t>(length(c, temp)));
}

// The title of the tab shown.
void this_tab(rc::Cpu& c, uint32_t self, uint32_t font, uint32_t text, int32_t x, uint32_t depth = 0) {
	const Surface surface = ForeignAdvisor(c, self).form().surface();
	const uint32_t temp = civ3::temp_str(c).addr;
	civ3::temp_str(c).bytes()[0] = 0;
	direct_at<civ3::engine::surface_set_style0>(c, depth, surface, 0x800001d7, ~0u, 2, 2);
	append(c, temp, ForeignAdvisor(c, self).labels()[text].addr);
	civ3::direct_at<civ3::engine::surface_draw_text_at>(c, depth, surface,
		civ3::DrawingFont(c, font), temp, u32(x), 0x128, static_cast<int32_t>(length(c, temp)));
}

} // namespace

void foreign_advisor_draw_relations_panel(rc::Cpu& c, uint32_t self) {
	// The legend's buffer, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x130;
	const auto buffer = Frame(c).local<char[0x100]>(0x100);
	const Surface surface = Form(c, self).surface();
	tab_sprite(c, self, relations_tab_art(c), depth);
	uint32_t font = civ3::ui::font_get_at(c, depth, 0xc, 0, 0).addr;
	this_tab(c, self, font, Label::tab_relations, 0x2e7, depth);
	tab_title(c, self, font, Label::tab_trade, 0x32f, 0, depth);
	tab_title(c, self, font, Label::tab_deals, 0x37b, 2, depth);
	direct_at<civ3::engine::surface_set_font>(c, depth, surface, civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	direct_at<civ3::engine::opengl_set_line_width>(c, depth, foreign_lines(c), 3);
	font = civ3::ui::font_get_at(c, depth, 0xe, 0, 0).addr;
	Legend legend{c, self, buffer.addr, font, depth};

	legend.show(ForeignAdvisor(c, self).labels()[Label::war].addr, 0x14e, 0x80007c00);
	refresh_box(c, ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::war)], depth);
	legend.show(ForeignAdvisor(c, self).labels()[Label::peace].addr, 0x16f, 0x8000001f);
	refresh_box(c, ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::peace)], depth);

	bool any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!in_game(c, a)) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !in_game(c, b)) continue;
			if (direct_at<players::can_sign_pact>(c, depth, player(c, u32(a)), b, 0) || (treaties(c, a, b) & 5)) any = true;
		}
	}
	if (any) {
		legend.show(ForeignAdvisor(c, self).labels()[Label::pact].addr, 400, 0x80000210);
		show_box(c, ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::pact)], depth);
	} else {
		ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::pact)].window().window().close_at(c, depth);
	}
	any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!in_game(c, a)) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !in_game(c, b)) continue;
			if (direct_at<players::can_sign_passage>(c, depth, player(c, u32(a)), b, 0) || (treaties(c, a, b) & 2)) any = true;
		}
	}
	if (any) {
		legend.show(ForeignAdvisor(c, self).labels()[Label::passage].addr, 0x1b1, 0x80000200);
		show_box(c, ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::passage)], depth);
	} else {
		ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::passage)].window().window().close_at(c, depth);
	}
	any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!in_game(c, a)) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !in_game(c, b)) continue;
			for (int32_t d = 0; d < 32; ++d) {
				if (d == a || d == b || !in_game(c, d)) continue;
				if (direct_at<players::can_sign_alliance>(c, depth, player(c, u32(a)), b, d, 0) ||
				    (player(c, u32(a)).alliances()[d] & (1u << (b & 31))))
					any = true;
			}
		}
	}
	if (any) {
		legend.show(ForeignAdvisor(c, self).labels()[Label::alliance].addr, 0x1d2, 0x80007984, true);
		legend.words(0x1dc);
		show_box(c, ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::alliance)], depth);
	} else {
		ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::alliance)].window().window().close_at(c, depth);
	}
	legend.show(ForeignAdvisor(c, self).labels()[Label::mpp].addr, 499, 0x80004210);
	show_box(c, ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::mpp)], depth);
}

void foreign_advisor_draw_trade_panel(rc::Cpu& c, uint32_t self) {
	// The legend's buffer, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x130;
	const auto buffer = Frame(c).local<char[0x100]>(0x100);
	const Surface surface = Form(c, self).surface();
	tab_sprite(c, self, trade_tab_art(c), depth);
	uint32_t font = civ3::ui::font_get_at(c, depth, 0xc, 0, 0).addr;
	this_tab(c, self, font, Label::tab_trade, 0x32f, depth);
	font = civ3::ui::font_get_at(c, depth, 0xc, 0, 0).addr;
	tab_title(c, self, font, Label::tab_relations, 0x2e7, 1, depth);
	tab_title(c, self, font, Label::tab_deals, 0x37b, 2, depth);
	font = civ3::ui::font_get_at(c, depth, 0xe, 0, 0).addr;
	direct_at<civ3::engine::surface_set_font>(c, depth, surface, civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	direct_at<civ3::engine::opengl_set_line_width>(c, depth, foreign_lines(c), 3);
	font = civ3::ui::font_get_at(c, depth, 0xe, 0, 0).addr;
	Legend legend{c, self, buffer.addr, font, depth};
	legend.show(ForeignAdvisor(c, self).labels()[Label::trading].addr, 0x14e, 0x8000001f);
	refresh_box(c, ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::trading)], depth);
	legend.show(ForeignAdvisor(c, self).labels()[Label::route].addr, 0x16f, 0x80004200);
	refresh_box(c, ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::route)], depth);
	bool any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!in_game(c, a)) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !in_game(c, b)) continue;
			for (int32_t d = 0; d < 32; ++d) {
				if (d == a || d == b || !in_game(c, d)) continue;
				if (direct_at<players::can_sign_embargo>(c, depth, player(c, u32(a)), b, d, 0) ||
				    (player(c, u32(a)).embargoes()[d] & (1u << (b & 31))))
					any = true;
			}
		}
	}
	if (!any) {
		ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::embargo)].window().window().close_at(c, depth);
		return;
	}
	legend.show(ForeignAdvisor(c, self).labels()[Label::embargo].addr, 400, 0x80007984, true);
	legend.words(0x19a);
	show_box(c, ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(RelationBox::embargo)], depth);
}

void foreign_advisor_draw_deals_panel(rc::Cpu& c, uint32_t self) {
	const Surface surface = ForeignAdvisor(c, self).form().surface();
	const uint32_t temp = civ3::temp_str(c).addr;
	tab_sprite(c, self, deals_tab_art(c));
	uint32_t font = civ3::ui::font_get_at(c, 0, 0xc, 0, 0).addr;
	this_tab(c, self, font, Label::tab_deals, 0x37a);
	font = civ3::ui::font_get_at(c, 0, 0xc, 0, 0).addr;
	tab_title(c, self, font, Label::tab_trade, 0x32f, 0);
	tab_title(c, self, font, Label::tab_relations, 0x2e7, 1);
	civ3::direct<civ3::engine::surface_set_font>(c, surface, civ3::DrawingFont(c, font),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));

	const auto wrapped = [&](uint32_t text, int32_t y) {
		const int32_t width = deals_tab_art(c).width().get() - 0x14;
		set(c, temp, ForeignAdvisor(c, self).labels()[text].addr);
		civ3::direct<civ3::engine::surface_draw_wrapped_at>(c, surface, temp, 0x2e9, y, width);
	};
	const int16_t chosen = ForeignAdvisor(c, self).deals_of().get();
	if (chosen == -1) {
		wrapped(Label::deals_choose, 0x145);
		return;
	}
	const int32_t other = ForeignAdvisor(c, self).record().compared()[static_cast<uint32_t>(static_cast<int32_t>(chosen))].get();
	const int32_t m = me(c);
	if (!(((other != m && deals(c, m, other)) || deals(c, other, m)) && in_game(c, other) && in_game(c, m))) {
		wrapped(Label::deals_none, 0x149);
		return;
	}
	const int32_t top = 0x155 - ForeignAdvisor(c, self).deals_scroll().get();
	uint32_t theirs = deals(c, other, m), ours = deals(c, m, other);
	civ3::direct<civ3::engine::surface_set_clip_size>(c, surface, 0x2e9, 0x155, 0xcc, 0xb2);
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
		civ3::direct<civ3::engine::surface_set_style0>(c, surface, color, ~0u, 2, 2);
		const int32_t left = the_game(c).turn();
		temp_str(c).bytes()[0] = 0;
		if (left < until) {
			append(c, temp, ::civ3::source_literals::str_open_paren.ptr().addr);
			char digits[12];
			*std::to_chars(digits, digits + 11, until - left).ptr = 0;
			Bytes(c, temp).strcat(digits);
			append(c, temp, ::civ3::source_literals::str_close_paren.ptr().addr);
			append(c, temp, ::civ3::source_literals::str_space.ptr().addr);
		}
		civ3::direct<civ3::ui::deal_item_text>(c, the_diplomacy_form(c), temp,
			TripleNode(c, node).item()[0].get(), TripleNode(c, node).item()[1].get(), TripleNode(c, node).item()[2].get());
		const uint32_t n = length(c, temp);
		if (right)
			civ3::direct<civ3::engine::surface_draw_text_right>(c, surface, temp, 0x3b5, u32(y),
				static_cast<int32_t>(n));
		else
			civ3::direct<civ3::engine::surface_draw_text>(c, surface, temp, 0x2e9, u32(y),
				static_cast<int32_t>(n));
		y += static_cast<int32_t>(civ3::direct<civ3::engine::surface_line_height>(c, surface));
	};
	if (theirs) {
		while (ours) {
			const int32_t their_count = TripleNode(c, theirs).item()[1].get(), our_count = TripleNode(c, ours).item()[1].get(), until = TripleNode(c, ours).item()[2].get();
			theirs = TripleNode(c, theirs).next().get();
			ours = TripleNode(c, ours).next().get();
			for (int32_t k = their_count; k > 0; --k) {
				item(theirs, until, false);
				theirs = TripleNode(c, theirs).next().get();
			}
			for (int32_t k = our_count; k > 0; --k) {
				item(ours, until, true);
				ours = TripleNode(c, ours).next().get();
			}
			if (!theirs) break;
			if (ours) {
				civ3::direct<civ3::engine::window_fill_rect>(c, civ3::Form(c, self), 0x2e9, u32(y), 0xcc, 4,
					0x80007e94);
				y += static_cast<int32_t>(civ3::direct<civ3::engine::surface_baseline_height>(c,
					surface));
			}
		}
	}
	if (const uint32_t jgl = surface.jgl_surface().get()) JglSurface(c, jgl).reset_clip(c);
	if (y - top > 0xb2) {
		civ3::direct<civ3::ui::scroll_bar_defaults_large>(c);
		const ScrollBar bar = ForeignAdvisor(c, self).deals_bar();
		direct<scroll_bar_set_range>(c, bar, 0, y - top - 0xb2);
		direct<scroll_bar_set_position>(c, bar, ForeignAdvisor(c, self).deals_scroll().get());
		::civ3::Window(c, bar.addr).open(c, 0);
	}
	if (deals(c, other, m)) {
		civ3::direct<civ3::engine::surface_set_style0>(c, surface, 0x8000001f, ~0u, 2, 2);
		temp_str(c).bytes()[0] = 0;
		append(c, temp, civ3::direct<civ3::players::leader_name>(c, civ3::Player(c, player(c, u32(other)).addr)).addr);
		append(c, temp, ::civ3::source_literals::str_space.ptr().addr);
		append(c, temp, label(c, 0, 0x344));
		civ3::direct<civ3::engine::surface_draw_text>(c, surface, temp, 0x2e9, 0x145,
			static_cast<int32_t>(length(c, temp)));
	}
	if (!deals(c, m, other)) return;
	civ3::direct<civ3::engine::surface_set_style0>(c, surface, 0x8000001f, ~0u, 2, 2);
	temp_str(c).bytes()[0] = 0;
	append(c, temp, label(c, 0, 0x32c));
	append(c, temp, ::civ3::source_literals::str_space.ptr().addr);
	append(c, temp, label(c, 0, 0x340));
	civ3::direct<civ3::engine::surface_draw_text_right>(c, surface, temp, 0x3b5, 0x145,
		static_cast<int32_t>(length(c, temp)));
}

void foreign_advisor_draw_title(rc::Cpu& c, uint32_t self) {
	// The title's box, where the original's frame has it; the calls go below.
	constexpr uint32_t depth = 0x20;
	const UiRect box = Frame(c).local<UiRect>(0x10);
	const Surface surface = ForeignAdvisor(c, self).form().surface();
	const uint32_t temp = civ3::temp_str(c).addr;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface,
		civ3::ui::font_get_at(c, depth, 0x18, 0, 0), civ3::DrawingFont(c, 0),
		civ3::DrawingFont(c, 0), civ3::DrawingFont(c, 0));
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, surface, 0x80000000, ~0u, 2, 2);
	set(c, temp, ForeignAdvisor(c, self).labels()[Label::title].addr);
	box.left() = 0xf7;
	box.top() = 0x15;
	box.right() = 0x309;
	box.bottom() = 0x2f;
	civ3::direct_at<civ3::engine::text_spread>(c, depth, temp, 0x104, 0x20, 2);
	const uint32_t art = foreign_background(c).jgl_surface().get();
	const uint32_t width = art ? civ3::engine::WindowSurface(c, art).width_at(c, depth) : 0;
	civ3::direct_at<civ3::engine::surface_copy_same_area>(c, depth, foreign_background(c),
		surface, 0, 0x15, width, 0x2f - 0x15);
	civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, surface, temp,
		civ3::Clip(c, box.addr), static_cast<int32_t>(length(c, temp)));
}

void foreign_advisor_draw_names(rc::Cpu& c, uint32_t self) {
	// The name's box, where the original's frame has it; the calls go below.
	constexpr uint32_t depth = 0x30;
	const UiRect box = Frame(c).local<UiRect>(0x10);
	const Surface surface = ForeignAdvisor(c, self).form().surface();
	const uint32_t temp = civ3::temp_str(c).addr;
	const uint32_t font = civ3::ui::font_get_at(c, depth, 0xc, 1, 0).addr;
	const auto name_of = [&](int32_t p) {
		const uint32_t who = player(c, u32(p)).addr;
		temp_str(c).bytes()[0] = 0;
		append(c, temp, civ3::direct_at<civ3::players::leader_title>(c, depth, civ3::Player(c, who)).addr);
		append(c, temp, ::civ3::source_literals::str_space.ptr().addr);
		append(c, temp, civ3::direct_at<civ3::players::leader_name>(c, depth, civ3::Player(c, who)).addr);
		append(c, temp, ::civ3::source_literals::str_space.ptr().addr);
		append(c, temp, ForeignAdvisor(c, self).labels()[Label::of].addr);
		append(c, temp, ::civ3::source_literals::str_space.ptr().addr);
		append(c, temp, civ3::direct_at<civ3::players::civ_formal_name>(c, depth, civ3::Player(c, who)).addr);
	};
	const auto color_of = [&](int32_t p) {
		const uint32_t color = direct_at<players::text_color>(c, depth, player(c, u32(p)));
		direct_at<engine::surface_set_style0>(c, depth, surface, color, ~0u, 2, 2);
	};
	const auto show = [&](int32_t l, int32_t t, int32_t r, int32_t b) {
		box.left() = l;
		box.top() = t;
		box.right() = r;
		box.bottom() = b;
		civ3::direct_at<civ3::engine::surface_draw_wrapped_text_with_font>(c, depth, surface,
			civ3::DrawingFont(c, font), temp, civ3::Clip(c, box.addr));
	};
	const int32_t m = me(c);
	temp_str(c).bytes()[0] = 0;
	color_of(m);
	name_of(m);
	ForeignAdvisor(c, self).record().compared()[0] = me(c);
	show(0x16b, 0xe4, 0x1dd, 0x134);
	for (int32_t p = 0; p < 32; ++p) {
		if (!in_game(c, p) || player(c, u32(p)).id() == 0 || p == me(c)) continue;
		int32_t k = 0;
		for (; k < 8; ++k)
			if (ForeignAdvisor(c, self).record().compared()[u32(k)].get() == p) break;
		if (k == 8) continue;
		if (!met(c, me(c), p) && !debug_shows(c)) continue;
		name_of(p);
		const int32_t x = leader_x(k), top = leader_y(k) + (k != 7 ? 0xae : 0) - 0x2d;
		color_of(p);
		show(x, top, x + 0x72, top + 0x50);
	}
}

void foreign_advisor_draw_buttons(rc::Cpu& c, uint32_t self) {
	if (ForeignAdvisor(c, self).record().mode().get() == 2) return;
	const Surface surface = ForeignAdvisor(c, self).form().surface();
	const uint32_t temp = civ3::temp_str(c).addr;
	const uint32_t font = civ3::ui::font_get_at(c, 0, 0xc, 0, 0).addr;
	const auto style = [&](bool hovered) {
		const uint32_t color = hovered ? 0x80005960 : 0x80000000;
		civ3::direct<civ3::engine::surface_set_style0>(c, surface, color, ~0u, 2, 2);
	};
	style(ForeignAdvisor(c, self).hover_all().get() != 0);
	set(c, temp, ForeignAdvisor(c, self).labels()[Label::all].addr);
	civ3::direct<civ3::engine::surface_draw_text_left_rect_with_font>(c, surface,
		civ3::DrawingFont(c, font), temp, civ3::Clip(c, ForeignAdvisor(c, self).box_all().addr), static_cast<int32_t>(length(c, temp)));
	temp_str(c).bytes()[0] = 0;
	style(ForeignAdvisor(c, self).hover_none().get() != 0);
	set(c, temp, ForeignAdvisor(c, self).labels()[Label::none].addr);
	civ3::direct<civ3::engine::surface_draw_text_right_rect_with_font>(c, surface,
		civ3::DrawingFont(c, font), temp, civ3::Clip(c, ForeignAdvisor(c, self).box_none().addr), static_cast<int32_t>(length(c, temp)));
	temp_str(c).bytes()[0] = 0;
}

void foreign_advisor_draw(rc::Cpu& c, uint32_t self) {
	const Surface surface = ForeignAdvisor(c, self).form().surface();
	for (uint32_t k = 0; k < 6; ++k)
		ForeignAdvisor(c, self).record().mode_0_boxes()[k] =
		    direct<check_box_marked_id>(c, ForeignAdvisor(c, self).check_boxes()[k], 0) != 0;
	for (uint32_t k = 0; k < 3; ++k)
		ForeignAdvisor(c, self).record().mode_1_boxes()[k] =
		    direct<check_box_marked_id>(c, ForeignAdvisor(c, self).check_boxes()[k + 6], 0) != 0;
	const uint32_t jgl = ForeignAdvisor(c, self).form().surface().jgl_surface().get();
	civ3::direct<civ3::engine::form_clear>(c, civ3::Form(c, self),
		jgl ? civ3::engine::WindowSurface(c, jgl).clear_colour(c) : 0xff);
	const uint32_t art = foreign_background(c).jgl_surface().get();
	const uint32_t height = art ? civ3::engine::WindowSurface(c, art).height(c) : 0;
	const uint32_t art_2 = foreign_background(c).jgl_surface().get();
	const int32_t width = art_2 ? static_cast<int32_t>(civ3::engine::WindowSurface(c, art_2).width(c)) : 0;
	civ3::direct<civ3::engine::surface_copy_same_area>(c, foreign_background(c),
		surface, 0x42, 0, u32(width - 0x42), height);
	direct<foreign_advisor_draw_title>(c, self);
	civ3::direct<civ3::engine::opengl_init>(c, foreign_lines(c),
		surface);
	civ3::direct<civ3::engine::opengl_set_opacity>(c, foreign_lines(c), 0x80);
	direct<foreign_advisor_draw_names>(c, self);
	const int32_t mode = ForeignAdvisor(c, self).record().mode().get();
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
	civ3::direct<civ3::ui::advisor_draw>(c, civ3::Advisor(c, self));
}

int32_t foreign_advisor_poll(rc::Cpu& c, uint32_t self) {
	civ3::direct<civ3::net::poll>(c);
	const auto changed = [&](CheckBox one, Field<uint8_t> flag) {
		const bool was = flag.get() != 0;
		const bool differs = direct<check_box_marked_id>(c, one, 0) != 0 ? !was : (direct<check_box_marked_id>(c, one, 0) == 0 && was);
		if (differs) {
			civ3::direct<civ3::game::play_sound_effect>(c, 0xd);
			::civ3::Window(c, self).refresh(c);
			Window(c, self).present(c);
		}
	};
	for (uint32_t k = 0; k < 6; ++k) changed(ForeignAdvisor(c, self).check_boxes()[k], ForeignAdvisor(c, self).record().mode_0_boxes()[k]);
	for (uint32_t k = 0; k < 3; ++k) changed(ForeignAdvisor(c, self).check_boxes()[k + 6], ForeignAdvisor(c, self).record().mode_1_boxes()[k]);
	civ3::direct<civ3::ui::advisor_poll>(c, civ3::Advisor(c, self));
	return 1;
}

bool foreign_advisor_can_close(rc::Cpu& c, uint32_t self) {
	if (!ForeignAdvisor(c, self).in_diplomacy().get()) {
		const ForeignAdvisor screen(c, self);
		for (const Ptr<Sprite>& highlight : {screen.highlight(), screen.highlight_hover()}) {
			if (const uint32_t sprite = highlight.get()) {
				Sprite(c, sprite).delete_vector(c, 1);
				highlight.set(0);
			}
		}
		ForeignAdvisor(c, self).deals_bar().form().window().close(c);
	}
	return true;
}

int32_t foreign_advisor_kind(rc::Cpu&, uint32_t) { return 3; }

bool foreign_advisor_in_diplomacy(rc::Cpu& c, uint32_t self) { return ForeignAdvisor(c, self).in_diplomacy().get() != 0; }

void foreign_advisor_scrolled(rc::Cpu& c, uint32_t self, int32_t, int32_t position) {
	ForeignAdvisor(c, self).deals_scroll() = position;
	direct<foreign_advisor_draw_deals_panel>(c, self);
}

void foreign_advisor_on_move(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	civ3::direct<civ3::ui::advisor_mouse_move>(c, civ3::Advisor(c, self), x, y);
	bool over_tab = false, over_leader = false;
	const bool cursors = (the_game(c).preferences() & 0x80000) != 0;
	const auto refresh = [&] { ::civ3::Window(c, self).refresh(c); };
	const bool tab_row = y >= 0x122 && y < 0x136;
	if (x >= 0x2df && x < 0x327 && tab_row) {
		if (cursors) {
			set_city_cursor(c, self);
			over_tab = true;
			if (!ForeignAdvisor(c, self).sounded().get()) {
				if (civ3::direct<civ3::engine::feedback_on>(c)) civ3::direct<civ3::engine::feedback_play>(c,
					::civ3::source_literals::str_mouseoverleftright.ptr().addr);
				ForeignAdvisor(c, self).sounded() = 1;
			}
		}
	} else if (tab_row && ((x >= 0x32b && x < 0x373) || (x >= 0x377 && x < 0x3bf))) {
		if (cursors) {
			set_city_cursor(c, self);
			over_tab = true;
		}
	}
	for (int32_t k = 0; k < 8; ++k) {
		const int32_t p = ForeignAdvisor(c, self).record().compared()[u32(k)].get();
		if (p == -1 || !in_box(ForeignAdvisor(c, self).leader_boxes()[u32(k)], x, y)) continue;
		if (!in_game(c, p)) continue;
		if (!met(c, me(c), p) && p != me(c)) continue;
		if (!ForeignAdvisor(c, self).spoken()[u32(k)].get()) {
			if (k != 0) {
				ForeignAdvisor(c, self).spoken()[u32(k)] = 1;
				Field<int32_t> said = ForeignAdvisor(c, self).said();
				said = said.get() + 1;
				if (said.get() == 3) said = 0;
				civ3::direct<civ3::ui::foreign_advice_text>(c, self, k, said.get());
			}
			ForeignAdvisor(c, self).hover_leader() = k;
			if (ForeignAdvisor(c, self).shown_leader().get() != k) ForeignAdvisor(c, self).shown_leader() = k;
			refresh();
		}
		over_leader = true;
	}
	if (!over_leader) {
		ForeignAdvisor(c, self).hover_leader() = -1;
		if (ForeignAdvisor(c, self).shown_leader().get() != -1) {
			ForeignAdvisor(c, self).shown_leader() = -1;
			refresh();
		}
	}
	if (!over_tab) {
		if (ForeignAdvisor(c, self).hover_leader().get() != -1) {
			if (cursors) set_city_cursor(c, self);
		} else if (ForeignAdvisor(c, self).cursor_set().get()) {
			civ3::direct<civ3::engine::window_set_cursor>(c, civ3::Window(c, self), 0x7f00);
			ForeignAdvisor(c, self).cursor_set() = 0;
		}
	}
	const auto hover_button = [&](UiRect box, Field<uint8_t> on, Field<uint8_t> was) {
		const bool over = in_box(box, x, y);
		on = over;
		if ((was.get() != 0) != over) {
			was = over;
			refresh();
		}
	};
	hover_button(ForeignAdvisor(c, self).box_all(), ForeignAdvisor(c, self).hover_all(), ForeignAdvisor(c, self).was_all());
	hover_button(ForeignAdvisor(c, self).box_none(), ForeignAdvisor(c, self).hover_none(), ForeignAdvisor(c, self).was_none());
	int32_t tab = -1;
	if (in_box(ForeignAdvisor(c, self).tab_boxes()[1], x, y))
		tab = 0;
	else if (in_box(ForeignAdvisor(c, self).tab_boxes()[0], x, y))
		tab = 1;
	else if (in_box(ForeignAdvisor(c, self).tab_boxes()[2], x, y))
		tab = 2;
	ForeignAdvisor(c, self).hover_tab() = tab;
	if (ForeignAdvisor(c, self).shown_tab().get() != tab) {
		ForeignAdvisor(c, self).shown_tab() = tab;
		refresh();
	}
	if (!over_leader) Bytes(c, ForeignAdvisor(c, self).spoken().addr).fill(0, 8);
	if (!civ3::direct<civ3::ui::advisors_hover_tabs>(c,
		civ3::the_advisors(c), x, y) && !over_leader) civ3::direct<civ3::engine::tooltip_hide>(c);
}

void foreign_advisor_reset(rc::Cpu& c, uint32_t self) {
	ForeignAdvisor(c, self).said() = 0;
	ForeignAdvisor(c, self).first_input() = 0;
	ForeignAdvisor(c, self).shown_leader() = -1;
	ForeignAdvisor(c, self).in_diplomacy() = 0;
	Advisor(c, self).said_at() = 0;
	Advisor(c, self).faded_at() = 0;
	Advisor(c, self).fade() = 0;
	Advisor(c, self).fading() = 0;
	ForeignAdvisor(c, self).cursor_set() = 0;
	for (uint32_t k = 0; k < 8; ++k) ForeignAdvisor(c, self).record().compared()[k] = -1;
	ForeignAdvisor(c, self).highlight().set(0);
	ForeignAdvisor(c, self).highlight_hover().set(0);
	ForeignAdvisor(c, self).hover_tab() = -1;
	ForeignAdvisor(c, self).shown_tab() = -1;
	ForeignAdvisor(c, self).hover_leader() = -1;
	ForeignAdvisor(c, self).deals_of() = 0xffff;
	static constexpr int32_t tabs[3][2] = {{0x2df, 0x327}, {0x32b, 0x373}, {0x377, 0x3bf}};
	for (uint32_t k = 0; k < 3; ++k) {
		ForeignAdvisor(c, self).tab_boxes()[k].left() = tabs[k][0];
		ForeignAdvisor(c, self).tab_boxes()[k].right() = tabs[k][1];
		ForeignAdvisor(c, self).tab_boxes()[k].top() = 0x122;
		ForeignAdvisor(c, self).tab_boxes()[k].bottom() = 0x136;
	}
	ForeignAdvisor(c, self).fonts()[0].set(civ3::ui::font_get_at(c, 0, 8, 0, 0).addr);
	ForeignAdvisor(c, self).fonts()[2].set(civ3::ui::font_get_at(c, 0, 0xc, 1, 0).addr);
	ForeignAdvisor(c, self).fonts()[1].set(civ3::ui::font_get_at(c, 0, 8, 4, 0).addr);
	ForeignAdvisor(c, self).relation_colors()[0] = 0x800024a5;
	ForeignAdvisor(c, self).relation_colors()[1] = static_cast<int32_t>(0x80000010);
	ForeignAdvisor(c, self).relation_colors()[2] = static_cast<int32_t>(0x8000001f);
	ForeignAdvisor(c, self).relation_colors()[3] = 0x80007c00;
	ForeignAdvisor(c, self).relation_colors()[4] = 0x800024a5;
	ForeignAdvisor(c, self).box_all().top() = 0x219;
	ForeignAdvisor(c, self).box_all().bottom() = 0x229;
	ForeignAdvisor(c, self).box_none().top() = 0x219;
	ForeignAdvisor(c, self).box_none().bottom() = 0x229;
	ForeignAdvisor(c, self).relation_colors()[5] = static_cast<int32_t>(0x80000000);
	ForeignAdvisor(c, self).box_all().left() = 0x2e9;
	ForeignAdvisor(c, self).box_all().right() = 0x333;
	ForeignAdvisor(c, self).box_none().left() = 0x36c;
	ForeignAdvisor(c, self).box_none().right() = 0x3b6;
	ForeignAdvisor(c, self).hover_all() = 0;
	ForeignAdvisor(c, self).hover_none() = 0;
	ForeignAdvisor(c, self).was_all() = 0;
	ForeignAdvisor(c, self).was_none() = 0;
	for (uint32_t k = 0; k < 0x20; ++k) ForeignAdvisor(c, self).best_unit()[k] = -1;
	const Button button = ForeignAdvisor(c, self).close_button();
	direct<button_create>(c, button, gaddr<const char>(0), 0x17, 0x3b8, 0x2ce, 0x48, 0x30, gaddr<void>(self), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = advisor_close_sprites(c)[k].addr;
	set(c, civ3::temp_str(c).addr, label(c, 0, 0x6f0));
	direct<button_set_tooltip>(c, button, gaddr<const char>(civ3::temp_str(c).addr));
	::civ3::Window(c, button.addr).close(c);
}

void foreign_advisor_on_left(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	civ3::direct<civ3::engine::tooltip_hide>(c);
	const auto hide = [&](RelationBox first, uint32_t n) {
		for (uint32_t k = 0; k < n; ++k) {
			const Window window = ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(first) + k].window().window();
			if (civ3::direct<civ3::engine::window_shown>(c, window)) window.close(c);
		}
	};
	const auto show = [&](RelationBox first, uint32_t n, bool refresh) {
		for (uint32_t k = 0; k < n; ++k) {
			const Window window = ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(first) + k].window().window();
			if (civ3::direct<civ3::engine::window_shown>(c, window)) continue;
			window.open(c, 0);
			if (refresh) ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(first) + k].window().window().refresh(c);
		}
	};
	if (in_box(ForeignAdvisor(c, self).tab_boxes()[1], x, y)) {
		ForeignAdvisor(c, self).deals_bar().form().window().close(c);
		civ3::direct<civ3::game::play_sound_effect>(c, 0x15);
		hide(RelationBox::war, 6);
		show(RelationBox::trading, 3, true);
		ForeignAdvisor(c, self).record().mode() = 1;
	}
	if (in_box(ForeignAdvisor(c, self).tab_boxes()[0], x, y)) {
		ForeignAdvisor(c, self).deals_bar().form().window().close(c);
		civ3::direct<civ3::game::play_sound_effect>(c, 0x15);
		hide(RelationBox::trading, 3);
		show(RelationBox::war, 6, false);
		ForeignAdvisor(c, self).record().mode() = 0;
	}
	if (in_box(ForeignAdvisor(c, self).tab_boxes()[2], x, y)) {
		hide(RelationBox::trading, 3);
		hide(RelationBox::war, 6);
		Bytes(c, ForeignAdvisor(c, self).record().compared_flags().addr).fill(0, 8);
		const uint16_t chosen = static_cast<uint16_t>(ForeignAdvisor(c, self).deals_of().get());
		if (chosen != 0xffff) ForeignAdvisor(c, self).record().compared_flags()[u32(static_cast<int16_t>(chosen))] = 1;
		ForeignAdvisor(c, self).record().mode() = 2;
	}
	for (int32_t k = 0; k < 8; ++k) {
		if (!in_box(ForeignAdvisor(c, self).leader_boxes()[u32(k)], x, y)) continue;
		const int32_t p = ForeignAdvisor(c, self).record().compared()[u32(k)].get();
		if (p == -1 || (p != me(c) && !met(c, me(c), p))) continue;
		ForeignAdvisor(c, self).deals_bar().form().window().close(c);
		civ3::direct<civ3::game::play_sound_effect>(c, 0x19);
		ForeignAdvisor(c, self).deals_scroll() = 0;
		Field<uint8_t> flag = ForeignAdvisor(c, self).record().compared_flags()[u32(k)];
		const uint8_t was = flag.get();
		const uint32_t shift = platform::input::asynchronous_key_state(c, 0x10);
		if ((shift & 0xff00) && ForeignAdvisor(c, self).record().mode().get() != 2) {
			bool other = !was;
			for (int32_t j = 0; !other && j < 8; ++j)
				if (j != k && ForeignAdvisor(c, self).record().compared_flags()[u32(j)].get()) other = true;
			if (other) flag = !was;
		} else {
			Bytes(c, ForeignAdvisor(c, self).record().compared_flags().addr).fill(0, 8);
			flag = 1;
			if (ForeignAdvisor(c, self).record().mode().get() == 2)
				ForeignAdvisor(c, self).deals_of() = static_cast<uint16_t>(ForeignAdvisor(c, self).record().compared()[u32(k)].get() == me(c) ? -1 : k);
		}
	}
	const auto mark = [&](UiRect box, uint32_t on) {
		if (!in_box(box, x, y)) return;
		const int32_t mode = ForeignAdvisor(c, self).record().mode().get();
		if (mode != 0 && mode != 1) return;
		civ3::direct<civ3::game::play_sound_effect>(c, 0xd);
		const RelationBox first = mode == 0 ? RelationBox::war : RelationBox::trading;
		for (uint32_t k = 0, n = mode == 0 ? 6 : 3; k < n; ++k) {
			const CheckBox one = ForeignAdvisor(c, self).check_boxes()[static_cast<uint32_t>(first) + k];
			if (civ3::direct<civ3::engine::window_shown>(c, one.window().window())) civ3::direct<civ3::ui::check_box_set_checked>(c,
				one, on);
		}
	};
	mark(ForeignAdvisor(c, self).box_all(), 1);
	mark(ForeignAdvisor(c, self).box_none(), 0);
	civ3::direct<civ3::ui::advisor_click>(c, civ3::Advisor(c, self), x, y);
	::civ3::Window(c, self).refresh(c);
	Window(c, self).present(c);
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
			if (ForeignAdvisor(c, self).record().compared()[k].get() == p) listed = true;
		if (listed || !met(c, me(c), p)) continue;
		if (f(p)) return;
	}
}

} // namespace

void foreign_advisor_on_button(rc::Cpu& c, uint32_t self, int32_t id) {
	// The menu and the popup, where the original's frame has them; the calls
	// go below them.
	constexpr uint32_t depth = 0x4894;
	const ContextMenu menu = Frame(c).local<ContextMenu>(0x4874);
	const GamePopup popup = Frame(c).local<GamePopup>(0x26c0);
	civ3::direct_at<civ3::ui::context_menu_construct>(c, depth, menu);
	if (id == 0x17) {
		Window(c, Window(c, self).parent()).invoke_button_at(c, depth, 0);
		civ3::direct_at<civ3::ui::context_menu_destruct>(c, depth, menu);
		return;
	}
	const int32_t mode = ForeignAdvisor(c, self).record().mode().get();
	if (mode == 0 && id > -1 && id < 6) {
		Field<uint8_t> flag = ForeignAdvisor(c, self).record().mode_0_boxes()[u32(id)];
		flag = !flag.get();
	} else if (mode == 1 && id > -1 && id < 3) {
		Field<uint8_t> flag = ForeignAdvisor(c, self).record().mode_1_boxes()[u32(id)];
		flag = !flag.get();
	}
	if (id == 0x16) {
		civ3::direct_at<civ3::ui::context_menu_create>(c, depth, menu, 0);
		int32_t items = 0;
		each_unlisted(c, self, [&](int32_t p) {
			const uint32_t name = civ3::direct_at<civ3::players::civ_formal_name>(c, depth,
				civ3::Player(c, player(c, u32(p)).addr)).addr;
			civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, items, name,
				false, 0);
			++items;
			return false;
		});
		if (items > 0) {
			// The one shown alone is the place the choice takes.
			int32_t alone = -1;
			for (int32_t k = 0; k < 8; ++k) {
				if (!ForeignAdvisor(c, self).record().compared_flags()[u32(k)].get()) continue;
				bool other = false;
				for (int32_t j = 0; j < 8; ++j)
					if (j != k && ForeignAdvisor(c, self).record().compared_flags()[u32(j)].get()) other = true;
				if (!other) alone = k;
			}
			civ3::direct_at<civ3::ui::context_menu_open>(c, depth, menu, 0x50, 0x7e, 0);
			const auto chosen = civ3::direct_at<civ3::ui::context_menu_chosen>(c, depth,
				menu);
			const int32_t item = chosen < 0x100 && chosen >= 0 ? menu.items()[u32(chosen)].id().get() : -1;
			if (alone > 0) {
				if (item > -1) {
					int32_t n = 0;
					each_unlisted(c, self, [&](int32_t p) {
						if (n != item) {
							++n;
							return false;
						}
						ForeignAdvisor(c, self).record().compared()[u32(alone)] = p;
						::civ3::Window(c, self).refresh_at(c, depth);
						return true;
					});
				}
			} else {
				construct_game_popup(c, depth, popup);
				Popup(c, popup.addr).set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_more_civs.ptr().addr, -1, 0, 0, 0);
				civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup.addr), 0, 0);
				destroy_game_popup(c, depth, popup);
			}
		}
	}
	::civ3::Window(c, self).refresh_at(c, depth);
	Window(c, self).present_at(c, depth);
	civ3::direct_at<civ3::ui::context_menu_destruct>(c, depth, menu);
}

void foreign_advisor_on_double(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	for (int32_t k = 0; k < 8; ++k) {
		if (!in_box(ForeignAdvisor(c, self).leader_boxes()[u32(k)], x, y)) continue;
		const auto p = [&] { return ForeignAdvisor(c, self).record().compared()[u32(k)].get(); };
		if (p() == -1 || !met(c, me(c), p())) continue;
		if (net::net_globals::diplomacy_form_is_open(c).get()) {
			if (p() == the_diplomacy_form(c).other().get()) ::civ3::Window(c, Window(c, self).parent().get()).close(c);
			continue;
		}
		if (!direct<players::would_meet_with>(c, player(c, u32(p())), me(c))) {
			const uint32_t form = direct<get_popup_form>(c).addr;
			const gaddr<const char> noun = direct<players::civ_noun>(c, player(c, u32(p()))).as<const char>();
			direct<engine::text_param_string>(c, 0, noun, -1, -1);
			const uint32_t flag = static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) ? 0x4000 : 0;
			Popup(c, form).set_script_text(c, civ3::script_path(c).addr, ::civ3::source_literals::str_no_diplomacy.ptr().addr, -1, 0, flag, 0);
			civ3::direct<civ3::ui::popup_show>(c, civ3::Popup(c, form), 0, 0);
			continue;
		}
		ForeignAdvisor(c, self).in_diplomacy() = 1;
		::civ3::Window(c, Window(c, self).parent().get()).close(c);
		::civ3::Window(c, self).close(c);
		direct<diplomacy_form_do_diplomacy>(c, the_diplomacy_form(c), ~0u, 0u, p(), 1u, 0u, 0u, 0u, 0u);
		Window(c, civ3::the_advisors(c).addr).run(c, 2, 0, 0);
		direct<window_open>(c, civ3::the_advisors(c).form().window(), 0u);
		direct<window_open>(c, Window(c, self), 0u);
		ForeignAdvisor(c, self).in_diplomacy() = 0;
	}
}

void foreign_advisor_on_right(rc::Cpu& c, uint32_t self, int32_t x, int32_t y) {
	// The menu, where the original's frame has it; the calls go below it.
	constexpr uint32_t depth = 0x21e0;
	const ContextMenu menu = Frame(c).local<ContextMenu>(0x21c0);
	civ3::direct_at<civ3::ui::context_menu_construct>(c, depth, menu);
	const bool row = y >= 0x122 && y < 0x136;
	const Civilopedia pedia = civ3::the_civilopedia(c);
	if (row && x >= 0x2df && x < 0x327) {
		direct_at<civilopedia_open>(c, depth, pedia, ::civ3::source_literals::str_gcon_agreements.ptr().addr, static_cast<uint8_t>(1));
	} else if (row && x >= 0x32b && x < 0x373) {
		direct_at<civilopedia_open>(c, depth, pedia, ::civ3::source_literals::str_gcon_trade.ptr().addr, static_cast<uint8_t>(1));
	} else if (row && x >= 0x377 && x < 0x3bf) {
		direct_at<civilopedia_open>(c, depth, pedia, ::civ3::source_literals::str_gcon_agreements.ptr().addr, static_cast<uint8_t>(1));
	} else {
		for (int32_t k = 0; k < 8; ++k) {
			if (!in_box(ForeignAdvisor(c, self).leader_boxes()[u32(k)], x, y)) continue;
			if ((static_cast<uint16_t>(civ3::platform_at<platform::input::asynchronous_key_state>(c, depth, 0x10)) & 0xff00) && k != 0) {
				civ3::direct_at<civ3::ui::context_menu_create>(c, depth, menu, 0);
				int32_t items = 0;
				each_unlisted(c, self, [&](int32_t p) {
					const uint32_t name = civ3::direct_at<civ3::players::civ_formal_name>(c, depth,
						civ3::Player(c, player(c, u32(p)).addr)).addr;
					civ3::direct_at<civ3::ui::context_menu_add_item>(c, depth, menu, items,
						name, false, 0);
					++items;
					return false;
				});
				if (items > 0) {
					civ3::direct_at<civ3::ui::context_menu_open>(c, depth, menu, x, y, 0);
					const auto chosen = civ3::direct_at<civ3::ui::context_menu_chosen>(c,
						depth, menu);
					const int32_t item = chosen < 0x100 && chosen >= 0 ? menu.items()[u32(chosen)].id().get() : -1;
					int32_t n = 0;
					each_unlisted(c, self, [&](int32_t p) {
						if (n != item) {
							++n;
							return false;
						}
						ForeignAdvisor(c, self).record().compared()[u32(k)] = p;
						::civ3::Window(c, self).refresh_at(c, depth);
						return true;
					});
				}
			} else {
				const int32_t p = ForeignAdvisor(c, self).record().compared()[u32(k)].get();
				if (p == me(c) || met(c, me(c), p)) {
					const int32_t link = direct_at<civilopedia_link>(c, depth, pedia, player(c, u32(p)).race().get(), 0xc);
					direct_at<civilopedia_show_entry>(c, depth, pedia, link, static_cast<uint8_t>(1));
				}
			}
			break;
		}
	}
	civ3::direct_at<civ3::ui::context_menu_destruct>(c, depth, menu);
}

int32_t foreign_advisor_next_word_kind(rc::Cpu& c, uint32_t self) {
	Field<int32_t> said = ForeignAdvisor(c, self).said();
	said = said.get() + 1;
	if (said.get() == 3) said = 0;
	return said;
}

int32_t foreign_advisor_first_spoken(rc::Cpu& c, uint32_t self) {
	for (int32_t k = 0; k < 8; ++k)
		if (ForeignAdvisor(c, self).spoken()[u32(k)].get()) return k;
	return 0;
}

bool foreign_advice_text(rc::Cpu& c, uint32_t self, int32_t which, int32_t kind) {
	// Its frame's 0x14 bytes and four registers saved.
	constexpr uint32_t depth = 0x24;
	const auto compared = [&](int32_t k) { return ForeignAdvisor(c, self).record().compared()[u32(k)].get(); };
	if (which == -1) {
		const auto known = [&](int32_t k) { return compared(k) != -1 && met(c, me(c), compared(k)); };
		int32_t count = 0;
		for (int32_t k = 1; k < 8; ++k)
			if (known(k)) ++count;
		if (!count) return false;
		int32_t left = static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)) % count;
		for (int32_t k = 1; k < 8; ++k) {
			if (!known(k)) continue;
			if (left == 0) {
				kind = static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)) % 3;
				which = k;
			}
			--left;
		}
		if (which == -1) return false;
	}
	const int32_t other = compared(which);
	const Player them = player(c, u32(other));
	civ3::direct_at<civ3::engine::surface_reset_links>(c, depth, ForeignAdvisor(c, self).form().surface());
	// The text parameters' last two arguments go on the stack before the
	// text is asked for.
	const auto param = [&](uint32_t n, uint32_t text) { civ3::direct_at<civ3::engine::text_param_string>(c, depth,
		n, text, -1, -1); };
	const auto adjective = [&] { return direct_at<players::civ_adjective>(c, depth + 8, them).addr; };
	const auto noun = [&] { return direct_at<players::civ_noun>(c, depth + 8, them).addr; };
	const auto advisor_key = [&](uint32_t key) {
		const auto advisor = static_cast<int32_t>(ForeignAdvisor(c, self).kind_at(c, depth + 4));
		direct_at<advisor_say_key>(c, depth, civ3::the_advisor_words(c), advisor, key);
	};
	const auto opened = [&] {
		Advisor(c, self).said_at() = platform::timer::milliseconds(c);
		Advisor(c, self).fading() = 0;
	};
	const auto say = [&](uint32_t key) {
		opened();
		advisor_key(key);
		civ3::direct_at<civ3::ui::window_refresh>(c, depth, civ3::Form(c, self));
		return true;
	};
	const bool relations = u32(ForeignAdvisor(c, self).record().mode().get()) == 0;
	if (kind == 0) {
		// Its mood toward the player, in the words of the labels' lines
		// 0x1c to 0x20.
		param(0, noun());
		const int32_t mood = direct_at<players::mood_toward>(c, depth, them, me(c), 0);
		const auto line = [&](uint32_t k) { return ForeignAdvisor(c, self).labels()[k].addr; };
		const auto mood_word = [&](uint32_t k, int32_t value, uint32_t key) {
			param(1, line(k));
			civ3::the_advisors(c).mood() = value;
			civ3::direct_at<civ3::ui::window_refresh>(c, depth, civ3::the_advisors(c).form());
			advisor_key(key);
		};
		if (mood == 0 || mood == 1) mood_word(0x1c + (mood != 0), 0, ::source_literals::str_fa_happiness_1.ptr().addr);
		if (mood == 2) mood_word(0x1e, 0, ::source_literals::str_fa_happiness_1.ptr().addr);
		else if (mood == 3 || mood == 4) mood_word(0x1f + (mood != 3), 2, ::source_literals::str_fa_happiness_2.ptr().addr);
		opened();
		civ3::direct_at<civ3::ui::window_refresh>(c, depth, civ3::Form(c, self));
		return true;
	}
	const Player mine = player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()));
	if (relations && kind == 1) {
		// The strongest attack of the units of theirs that the player sees
		// or knows of through an embassy or spy, kept by player.
		Field<int32_t> best = ForeignAdvisor(c, self).best_unit()[u32(other)];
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
			return say(::source_literals::str_fa_no_knowledge.ptr().addr);
		}
		param(0, noun());
		param(1, types[u32(best.get())].name().addr);
		return say(::source_literals::str_fa_best_unit.ptr().addr);
	}
	if (relations && kind == 2) {
		param(0, adjective());
		param(1, direct_at<culture_compare_text>(c, depth + 8, culture_comparison_receiver(c).addr, mine.culture().total(),
		                                         them.culture().total()));
		return say(::source_literals::str_fa_cultural.ptr().addr);
	}
	if (relations || (kind != 1 && kind != 2)) return true;
	// Trade: a good that they could sell the player (1) or the player them
	// (2), with a trade route between them.
	if (!direct_at<players::trade_route_to>(c, depth, mine, other, true)) {
		param(0, adjective());
		return say(::source_literals::str_fa_no_can_trade.ptr().addr);
	}
	const Player seller = kind == 1 ? them : mine;
	const int32_t buyer = kind == 1 ? me(c) : other;
	for (int32_t g = 0; g < the_scenario(c).resource_count(); ++g) {
		if (!direct_at<players::can_export>(c, depth, seller, buyer, g, true, 1, true)) continue;
		param(0, noun());
		param(1, the_scenario(c).resources()[u32(g)].name().addr);
		return say(kind == 1 ? ::source_literals::str_fa_import_good.ptr().addr : ::source_literals::str_fa_export_good.ptr().addr);
	}
	param(0, noun());
	return say(kind == 1 ? ::source_literals::str_fa_no_surplus.ptr().addr : ::source_literals::str_fa_we_no_surplus.ptr().addr);
}

void foreign_advisor_arrange(rc::Cpu& c, uint32_t self) {
	ForeignAdvisor(c, self).close_button().control().form().window().open(c, 0);
	const int32_t sp = me(c);
	const uint32_t bits = the_game(c).player_bits();
	int32_t met = 0;
	for (int32_t p = 0; p < 32; ++p) {
		const int32_t id = player(c, u32(p)).id();
		if ((bits & (1u << (id & 31))) && id != 0 && p != sp && (player(c, u32(sp)).contact()[u32(p)] & 1)) ++met;
	}
	if (met > 7) ForeignAdvisor(c, self).more_civs_button().control().form().window().open(c, 0);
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
uint32_t civ3::ui::window_scroll_tracked(rc::Cpu& c, Window self, uint32_t bar, uint32_t position) {
	return self.scroll(c, static_cast<int32_t>(bar), static_cast<int32_t>(position));
}
CIV3_ADAPTER(window_scroll_tracked, civ3::ui::window_scroll_tracked);

// The screen's members: the advisors' base, a DataIO (0x5b8, "FAXX",
// ForeignRecord below), two buttons (0x38f0 and 0x3fc4), two arrays of check
// boxes (six at 0x4698, three at 0x6e10) and a scroll bar (0x81cc).
namespace {
using civ3::ForeignRecord;

constexpr civ3::SavedRange<ForeignRecord> foreign_block = CIV3_SAVED(ForeignRecord, mode, people);
// The constructor and destructor each call the vector helper for the
// six relation boxes and the three trade boxes separately.
constexpr uint32_t relation_box_count = 6, trade_box_count = 3;
// The leaders' places, by the slot of the screen: the corners of each
// leader's box (0x3830, 16 bytes each, their right and bottom 0x72 past
// their left and top) and the two dwords at 0x3614 and 0x3634.
constexpr int32_t leader_left[8] = {0x16b, 0xb9, 0x210, 0x6b, 0x263, 0xb9, 0x210, 0x16b};
constexpr int32_t leader_top[8] = {0x63, 0xad, 0xad, 0x15e, 0x15e, 0x20e, 0x20e, 0x255};
constexpr int32_t leader_3614[8] = {0x1a4, 0xf2, 0x249, 0xa4, 0x29c, 0xf2, 0x249, 0x1a4};
constexpr int32_t leader_3634[8] = {0x9c, 0xe6, 0xe6, 0x197, 0x197, 0x247, 0x247, 0x28e};
} // namespace

uint32_t civ3::ui::foreign_advisor_construct(rc::Cpu& c, const uint32_t a) {
	const ForeignAdvisor screen(c, a);
	civ3::ui::construct_advisor_base(c, a);
	civ3::direct<civ3::engine::dataio_construct>(c, screen.record().io());
	civ3::ui::construct_button(c, screen.more_civs_button().addr);
	civ3::ui::construct_button(c, screen.close_button().addr);
	const auto construct_boxes = [&](uint32_t first, int32_t count) {
		civ3::direct<civ3::crt::eh_vector_vb_constructor_iterator>(c, civ3::gaddr<void>(screen.check_boxes()[first].addr),
			sizeof(CheckBox::Layout), count, ::civ3::code_of<&civ3::ui::check_box_construct>().addr,
			::civ3::code_of<&civ3::ui::check_box_complete_destruct>().addr);
	};
	construct_boxes(0, relation_box_count);
	construct_boxes(relation_box_count, trade_box_count);
	civ3::ui::construct_scroll_bar(c, screen.deals_bar().addr);
	civ3::ui::set_form_vtables(screen.form(), CIV3_VTABLE(foreign_advisor_vtable), CIV3_VTABLE(foreign_advisor_part_vtable));
	screen.record().io().vtable() = CIV3_VTABLE(foreign_advisor_dataio_vtable).addr;
	for (uint32_t k = 0; k < 0x2c; ++k) screen.labels()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 6; ++k) screen.relation_colors()[k] = 0xffffffffu;
	// The screen player, then for each of the players 1 to 7 the last
	// player from it on who is in the game, played by a person and not the
	// screen player (the original's loop, which starts each search at the
	// slot's own player).
	const int32_t me = civ3::the_main_screen(c).screen_player().get();
	const ForeignRecord record = screen.record();
	record.people()[0] = me;
	const civ3::Game game = civ3::the_game(c);
	for (int32_t k = 1; k < 8; ++k)
		for (int32_t j = k; j < 32; ++j) {
			const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::the_players(c)[static_cast<uint32_t>(j)].id().get()) & 31);
			if ((game.player_bits() & bit) && j != me && (game.human_players() & bit))
				record.people()[static_cast<uint32_t>(k)] = j;
		}
	for (uint32_t k = 0; k < 8; ++k) {
		screen.spoken()[k] = 0;
		record.compared_flags()[k] = 0;
		const UiRect box = screen.leader_boxes()[k];
		box.left() = leader_left[k];
		box.top() = leader_top[k];
		box.right() = leader_left[k] + 0x72;
		box.bottom() = leader_top[k] + 0x72;
		screen.leader_xs()[k] = leader_3614[k];
		screen.leader_ys()[k] = leader_3634[k];
	}
	record.compared_flags()[0] = 1;
	for (uint32_t k = 0; k < 6; ++k) record.mode_0_boxes()[k] = k < 2 ? 1 : 0;
	for (uint32_t k = 0; k < 3; ++k) record.mode_1_boxes()[k] = k < 2 ? 1 : 0;
	record.mode() = 0;
	record.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_faxx.get()), true);
	record.io().set_block(c, record, foreign_block);
	return a;
}
CIV3_ADAPTER(foreign_advisor_construct, civ3::ui::foreign_advisor_construct);

// The members' destructors, the last first; it leaves the vtables as they
// are.
void civ3::ui::foreign_advisor_destruct(rc::Cpu& c, const uint32_t a) {
	const ForeignAdvisor screen(c, a);
	civ3::ui::destruct_scroll_bar<true>(c, screen.deals_bar().addr);
	const auto destruct_boxes = [&](uint32_t first, uint32_t count) {
		civ3::direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(screen.check_boxes()[first].addr),
			sizeof(CheckBox::Layout), count, ::civ3::code_of<&civ3::ui::check_box_complete_destruct>().addr);
	};
	destruct_boxes(relation_box_count, trade_box_count);
	destruct_boxes(0, relation_box_count);
	civ3::ui::destruct_button_inline(c, screen.close_button().addr);
	civ3::ui::destruct_button_inline(c, screen.more_civs_button().addr);
	civ3::direct<civ3::engine::dataio_destruct>(c, screen.record().io());
	civ3::ui::destruct_advisor_base(c, a);
}
CIV3_ADAPTER(foreign_advisor_destruct, civ3::ui::foreign_advisor_destruct);

// The deleting destructor (the vtable's slot 0).
uint32_t civ3::ui::foreign_advisor_delete(rc::Cpu& c, uint32_t self, uint32_t flags) {
	civ3::direct<civ3::ui::foreign_advisor_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}
CIV3_ADAPTER(foreign_advisor_delete, civ3::ui::foreign_advisor_delete);

// The same from the second base's vtable (0x66c91c, slot 0xc).
uint32_t civ3::ui::foreign_advisor_base_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	const uint32_t self = Form::from_surface(surface).addr;
	civ3::direct<civ3::ui::foreign_advisor_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}
CIV3_ADAPTER(foreign_advisor_base_delete, civ3::ui::foreign_advisor_base_delete);

// The same from its DataIO base's vtable (0x66c908, slot 0), the base at
// 0x5b8: a jump to the deleting destructor.
uint32_t civ3::ui::foreign_advisor_dataio_delete(rc::Cpu& c, DataIO record, uint32_t flags) {
	return civ3::direct<foreign_advisor_delete>(c, ForeignAdvisor::from_record_io(record).addr, flags);
}
CIV3_ADAPTER(foreign_advisor_dataio_delete, civ3::ui::foreign_advisor_dataio_delete);

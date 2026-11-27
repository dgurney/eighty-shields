// The foreign advisor's screen (civ3/include/civ3/ui/advisor_foreign.h).

#include "civ3/ui/art_assets.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/city_form.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/startup.h"
#include "civ3/engine/window.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/guest/code.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/audio.h"
#include "civ3/engine/files.h"
#include "civ3/engine/dataio.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/labels.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/ui/advisor_foreign.h"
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

#include <algorithm>
#include <charconv>
#include <cstring>
#include <utility>

#include "civ3/crt/runtime.h"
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
	CIV3_VIRTUAL(palette, jgl_sprite::palette, JglPalette())
};

uint32_t treaties(int32_t a, int32_t b) { return player(a).treaties()[b]; }
bool met(int32_t a, int32_t b) { return (player(a).contact()[b] & 1) != 0; }
TripleNode deals(int32_t a, int32_t b) { return *player(a).lists()[b].head(); }

// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
// for each, even for those of both formats, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).


void set(gaddr<char> at, gaddr<const char> text) {
	Bytes(at).at<uint8_t>(0) = 0;
	civ3::Bytes(at).strcat(civ3::Bytes(text));
}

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
int32_t place_of(ForeignAdvisor self, int32_t p) {
	if (p == civ3::ui::screen_player().get()) return 0;
	for (int32_t k = 0; k < 8; ++k)
		if (self.record().compared()[k].get() == p) return k;
	return -1;
}

bool in_box(UiRect rect, int32_t x, int32_t y) {
	return x >= rect.left() && x <= rect.right() && y <= rect.bottom() && y >= rect.top();
}

void set_city_cursor(ForeignAdvisor self) {
	if (self.cursor_set().get()) return;
	civ3::engine::window_set_cursor_image(self.as<civ3::Window>(), foreign_cursor().ptr().as<Sprite>(), foreign_cursor_x().get(), foreign_cursor_y().get());
	self.cursor_set() = 1;
}

// Whether the screen may tell of the two: the debug bits' 4 outside a network
// game, one of them the player, or both met with an embassy or spy with one.
bool debug_shows() {
	if (civ3::net::is_multiplayer()) return false;
	Game game = the_game();
	if (civ3::net::is_multiplayer()) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & 4) == 4;
}

} // namespace

bool foreign_advisor_knows_pair(ForeignAdvisor, int32_t a, int32_t b) {
	if (debug_shows()) return true;
	const int32_t m = civ3::ui::screen_player().get();
	if (a == m || b == m) return true;
	if (!met(m, a) || !met(m, b)) return false;
	const Player mine = player(m);
	return players::embassy_or_spy(mine, a) || players::embassy_or_spy(mine, b);
}

bool foreign_advisor_knows_triple(ForeignAdvisor, int32_t a, int32_t b, int32_t d) {
	if (debug_shows()) return true;
	const int32_t m = civ3::ui::screen_player().get();
	if (a == m || b == m || d == m) return true;
	if (!met(m, a) || !met(m, b) || !met(m, d)) return false;
	const Player mine = player(m);
	return players::embassy_or_spy(mine, a) || players::embassy_or_spy(mine, b) ||
	       players::embassy_or_spy(mine, d);
}

void foreign_advisor_count_crossing(ForeignAdvisor self, int32_t a, int32_t b, int32_t d) {
	const int32_t lo = std::min(std::min(a, b), d), hi = std::max(std::max(a, b), d);
	int32_t mid = a;
	if (b != lo && b != hi) mid = b;
	if (d != lo && d != hi) mid = d;
	const auto pair = [&](uint32_t x, uint32_t y) {
		Field<int32_t> one = self.line_counts()[(x * 8 + y)], other = self.line_counts()[(y * 8 + x)];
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

void foreign_advisor_draw_line(ForeignAdvisor self, int32_t a, int32_t b, uint32_t color) {
	const LineRenderer gl = foreign_lines();
	const auto xs = [&](int32_t k) { return self.leader_xs()[k].get(); };
	const auto ys = [&](int32_t k) { return self.leader_ys()[k].get(); };
	int32_t x1 = xs(a), y1 = ys(a), x2 = xs(b), y2 = ys(b);
	if (x1 >= x2) {
		std::swap(x1, x2);
		std::swap(y1, y2);
	}
	// Lines already between the two move this one aside, across the slope.
	const int32_t shift = self.line_counts()[b + a * 8].get() * 0xc;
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
	civ3::engine::opengl_set_line_width(gl, 3);
	civ3::engine::opengl_set_color(gl, color);
	civ3::engine::opengl_draw_line(gl, x1, y1, x2, y2);
	for (const int32_t at : {b + a * 8, a + b * 8}) {
		Field<int32_t> count = self.line_counts()[at];
		count = count.get() + 1;
	}
}

void foreign_advisor_draw_triangle(ForeignAdvisor self, int32_t a, int32_t b, int32_t d, uint32_t color) {
	const LineRenderer gl = foreign_lines();
	const auto xs = [&](int32_t k) { return self.leader_xs()[k].get(); };
	const auto ys = [&](int32_t k) { return self.leader_ys()[k].get(); };
	int32_t x1 = xs(a), y1 = ys(a), x2 = xs(b), y2 = ys(b);
	if (x1 >= x2) {
		std::swap(x1, x2);
		std::swap(y1, y2);
	}
	const int32_t x3 = xs(d), y3 = ys(d);
	const int32_t cx = (x3 + x2 + x1) / 3, cy = (y2 + y3 + y1) / 3;
	const auto covered = [&] {
		for (const int32_t k : {a, b, d})
			if (in_box(self.leader_boxes()[k], cx, cy)) return true;
		return false;
	};
	// A meeting point under a leader moves halfway to the screen's middle.
	const int32_t to_x = covered() ? cx + (0x16b - cx) / 2 : cx;
	const int32_t to_y = covered() ? cy + (0x15e - cy) / 2 : cy;
	foreign_advisor_count_crossing(self, a, b, d);
	civ3::engine::opengl_set_line_width(gl, 3);
	civ3::engine::opengl_set_color(gl, color);
	civ3::engine::opengl_stipple_on(gl);
	civ3::engine::opengl_draw_line(gl, x1, y1, to_x, to_y);
	civ3::engine::opengl_draw_line(gl, x2, y2, to_x, to_y);
	civ3::engine::opengl_stipple_off(gl);
	civ3::engine::opengl_draw_line(gl, x3, y3, to_x, to_y);
}

namespace {

// Calls `f(a, b, ia, ib)` for each pair of the players after the barbarians
// that are both in the list, a below b.
template <class F>
void each_listed_pair(ForeignAdvisor self, F f) {
	for (int32_t a = 1; a < 32; ++a) {
		if (!civ3::game::player_in_game(civ3::player(a).id())) continue;
		for (int32_t b = 1; b < 32; ++b) {
			if (!civ3::game::player_in_game(civ3::player(b).id()) || a >= b) continue;
			const int32_t ia = place_of(self, a), ib = place_of(self, b);
			if (ia != -1 && ib != -1) f(a, b, ia, ib);
		}
	}
}

// The same of three, with `d` any player in the game, for what a holds of b
// against d in the player's `field`, shown by the flag at `shown`.
void draw_triples(ForeignAdvisor self, bool embargo, Field<uint8_t> shown) {
	const auto flag = [&](int32_t k) { return self.record().compared_flags()[k].get() != 0; };
	for (int32_t a = 1; a < 32; ++a) {
		if (!civ3::game::player_in_game(civ3::player(a).id())) continue;
		for (int32_t b = 1; b < 32; ++b) {
			if (!civ3::game::player_in_game(civ3::player(b).id()) || a >= b) continue;
			for (int32_t d = 1; d < 32; ++d) {
				if (!civ3::game::player_in_game(civ3::player(d).id())) continue;
				const int32_t ia = place_of(self, a), ib = place_of(self, b), id = place_of(self, d);
				if (ia == -1 || ib == -1 || id == -1) continue;
				const Player owner = player(a);
				const uint32_t targets = (embargo ? owner.embargoes()[d] : owner.alliances()[d]).get();
				if (!(targets & (1u << (b & 31)))) continue;
				if (!flag(ia) && !flag(ib) && !flag(id)) continue;
				if (!shown.get()) continue;
				if (!foreign_advisor_knows_triple(self, a, b, d)) continue;
				const uint32_t color = 0x80007984;
				foreign_advisor_draw_triangle(self, ia, ib, id, color);
			}
		}
	}
}

void clear_lines(ForeignAdvisor self) { civ3::bytes_of(self.line_counts()).fill(0, 0x100); }

} // namespace

void foreign_advisor_draw_relations(ForeignAdvisor self) {
	clear_lines(self);
	draw_triples(self, false, self.record().mode_0_boxes()[4]);
	const auto flag = [&](int32_t k) { return self.record().compared_flags()[k].get() != 0; };
	const ForeignRecord record = self.record();
	each_listed_pair(self, [&](int32_t a, int32_t b, int32_t ia, int32_t ib) {
		const bool either = flag(ia) || flag(ib);
		const auto line = [&](uint32_t color) { foreign_advisor_draw_line(self, ia, ib, color); };
		const auto knows = [&] { return foreign_advisor_knows_pair(self, a, b); };
		const bool war = player(a).at_war()[b] != 0;
		if (war && either && record.mode_0_boxes()[0].get() && knows()) line(0x80007c00);
		if (!war && met(a, b) && either && record.mode_0_boxes()[1].get() && knows()) line(0x8000001f);
		if ((treaties(a, b) & 5) && met(a, b) && either && record.mode_0_boxes()[2].get() && knows()) line(0x80000210);
		if ((treaties(a, b) & 2) && met(a, b) && either && record.mode_0_boxes()[3].get() && knows()) line(0x80000200);
		if (record.mode_0_boxes()[5].get() && (treaties(a, b) & 4) && met(a, b) && either) line(0x80004210);
	});
}

void foreign_advisor_draw_trade(ForeignAdvisor self) {
	clear_lines(self);
	draw_triples(self, true, self.record().mode_1_boxes()[2]);
	const auto flag = [&](int32_t k) { return self.record().compared_flags()[k].get() != 0; };
	const ForeignRecord record = self.record();
	each_listed_pair(self, [&](int32_t a, int32_t b, int32_t ia, int32_t ib) {
		const Player pa = player(a);
		const auto trades = [&] { return players::trades_resource_with(pa, b); };
		const auto knows = [&] { return foreign_advisor_knows_pair(self, a, b); };
		if (trades() && (flag(ia) || flag(ib)) && record.mode_1_boxes()[0].get() && knows())
			foreign_advisor_draw_line(self, ia, ib, 0x8000001f);
		if (met(a, b) && static_cast<uint8_t>(civ3::players::trade_route_to(pa, b, true)) && !trades() &&
		    (flag(ia) || flag(ib)) && record.mode_1_boxes()[1].get() && knows())
			foreign_advisor_draw_line(self, ia, ib, 0x80004200);
	});
}

void foreign_advisor_draw_leaders(ForeignAdvisor self) {
	// The palette's buffer, where the original's frame has it; the calls go
	// below it.
	// Its entries leave bytes unset, which the art's palette folds into a
	// checksum; with the buffer poisoned, the golden master's hashes and
	// saves stay the same, so nothing reads that as a decision.
	civ3::storage_t<uint8_t[0x300]> buffer_storage{};
	const gaddr<uint8_t> buffer = civ3::local_view<uint8_t[0x300]>(buffer_storage).ptr();
	const Surface surface = self.form().surface();
	const auto draw = [&](Sprite sprite, int32_t x, int32_t y) {
		civ3::engine::sprite_draw(sprite, surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y), civ3::Palette::none());
	};
	const auto slot = [&](int32_t k) { return self.record().compared()[k].get(); };
	const int32_t hot = self.hover_leader().get();
	if (hot != -1 && !self.record().compared_flags()[hot].get())
		draw(*self.highlight_hover(), leader_x(hot) - 5, leader_y(hot) - 5);
	// The highlight of the leaders shown, in each player's colours.
	static constexpr struct { int32_t x, y; } marks[8] = {{0x166, 0x5e},  {0xb4, 0xa8},   {0x20b, 0xa8}, {0x66, 0x159},
	                                                      {0x25e, 0x159}, {0xb4, 0x209}, {0x20b, 0x209}, {0x166, 0x250}};
	for (int32_t k = 0; k < 8; ++k) {
		if (!self.record().compared_flags()[k].get() || slot(k) == -1) continue;
		const int32_t color = player(slot(k)).colour();
		if (const JglPalette palette = *player_palette(color).jgl_palette())
			palette.get_entries(buffer, 0, 0x40);
		const Sprite highlight = *self.highlight();
		const JglPalette target = HighlightSprite(highlight.jgl_sprite().get().as<HighlightSprite>()).palette();
		target.set_entries(buffer, 0, 0x40);
		draw(*self.highlight(), marks[k].x, marks[k].y);
	}
	// The leaders' pictures, by era and mood; an embassy's mark on those known.
	const auto picture = [&](int32_t p, uint32_t face) {
		const Player who = player(p);
		const uint32_t index = static_cast<uint32_t>(who.era().get()) + static_cast<uint32_t>(who.race().get()) * 4;
		return art_assets::leader_pictures()[index * 3 + face];
	};
	uint32_t face = 0;
	for (int32_t k = 0; k < 8; ++k) {
		const int32_t p = slot(k);
		if (p == -1 || !civ3::game::player_in_game(civ3::player(p).id())) continue;
		const int32_t m = civ3::ui::screen_player().get();
		if (p == m) {
			draw(picture(m, 0), 0x16b, 0x63);
			continue;
		}
		if (!met(m, p)) {
			draw(art_assets::leader_pictures()[0], leader_x(k), leader_y(k));
			continue;
		}
		switch (players::mood_toward(player(p), m, 0)) {
		case 0:
		case 1: face = 0; break;
		case 2: face = 1; break;
		case 3:
		case 4: face = 2; break;
		default: break;
		}
		draw(picture(p, face), leader_x(k), leader_y(k));
		if (players::embassy_or_spy(player(civ3::ui::screen_player().get()), slot(k)))
			draw(embassy_art(), leader_x(k) - 10, leader_y(k) - 10);
	}
}

namespace {

struct Legend {
		ForeignAdvisor self;
	gaddr<char> buffer;
	DrawingFont font;
	uint32_t depth;

	// The legend's text, centred over its line, whose ends reach the text from
	// each side, with a tick at each end. `dashed` dashes the line's left part.
	void show(gaddr<char> text, int32_t y, uint32_t colour, bool dashed = false) {
		const Surface surface = self.form().surface();
		const LineRenderer gl = foreign_lines();
		civ3::engine::surface_set_style0(surface, colour, ~0u, 2, 2);
		set(buffer, text);
		civ3::engine::surface_draw_text_centered_in(surface, font, buffer, 0x302, static_cast<uint32_t>(y), 0xb4, static_cast<int32_t>(civ3::Bytes(buffer).length()));
		const auto width = static_cast<int32_t>(civ3::engine::surface_text_width(surface, buffer));
		const int32_t inset = (0x9b - width) / 2;
		civ3::engine::opengl_set_color(gl, colour);
		const int32_t left = inset + 0x302, right = 0x3b6 - inset;
		if (dashed) civ3::engine::opengl_stipple_on(gl);
		civ3::engine::opengl_draw_line(gl, 0x302, y + 5, left, y + 5);
		if (dashed) civ3::engine::opengl_stipple_off(gl);
		civ3::engine::opengl_set_line_width(gl, 1);
		civ3::engine::opengl_draw_line(gl, left, y, left, y + 10);
		civ3::engine::opengl_draw_line(gl, right, y, right, y + 10);
		civ3::engine::opengl_set_line_width(gl, 3);
		civ3::engine::opengl_draw_line(gl, right, y + 5, 0x3b6, y + 5);
	}

	// The dashed legend's second line: the words under it.
	void words(int32_t y) {
		const Surface surface = self.form().surface();
		font = civ3::ui::font_get(10, 0);
		set(buffer, self.labels()[Label::triangle].ptr());
		civ3::engine::surface_draw_text_at(surface, font, buffer, 0x302, static_cast<uint32_t>(y), static_cast<int32_t>(civ3::Bytes(buffer).length()));
		set(buffer, self.labels()[Label::triangle_right].ptr());
		civ3::engine::surface_draw_text_right_width_with_font(surface, font, buffer, 0x302, static_cast<uint32_t>(y), 0xb4, static_cast<int32_t>(civ3::Bytes(buffer).length()));
	}
};

void refresh_box(CheckBox box) { box.window().window().refresh(); }
void show_box(CheckBox box) {
	box.window().window().open(0);
	refresh_box(box);
}

void tab_sprite(ForeignAdvisor self, Sprite sprite) {
	civ3::engine::sprite_draw(sprite, self.form().surface(), 0x2df, 0x122, civ3::Palette::none());
}

// A tab's title: the hovered or plain colour's text at x.
void tab_title(ForeignAdvisor self, DrawingFont font, uint32_t text, int32_t x, int32_t hover) {
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	set(temp, self.labels()[text].ptr());
	const uint32_t color = self.hover_tab().get() == hover ? 0x80005960 : 0x80000000;
	civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2);
	civ3::engine::surface_draw_text_at(surface, font, temp, static_cast<uint32_t>(x), 0x128, static_cast<int32_t>(civ3::Bytes(temp).length()));
}

// The title of the tab shown.
void this_tab(ForeignAdvisor self, DrawingFont font, uint32_t text, int32_t x) {
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	civ3::temp_str().bytes()[0] = 0;
	civ3::engine::surface_set_style0(surface, 0x800001d7, ~0u, 2, 2);
	civ3::Bytes(temp).strcat(civ3::Bytes(self.labels()[text].ptr()));
	civ3::engine::surface_draw_text_at(surface, font, temp, static_cast<uint32_t>(x), 0x128, static_cast<int32_t>(civ3::Bytes(temp).length()));
}

} // namespace

void foreign_advisor_draw_relations_panel(ForeignAdvisor self) {
	// The legend's buffer, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x130;
	civ3::storage_t<char[0x100]> buffer_storage{};
	const auto buffer = civ3::local_view<char[0x100]>(buffer_storage);
	const Surface surface = self.as<Form>().surface();
	tab_sprite(self, relations_tab_art());
	DrawingFont font = civ3::ui::font_get(0xc, 0);
	this_tab(self, font, Label::tab_relations, 0x2e7);
	tab_title(self, font, Label::tab_trade, 0x32f, 0);
	tab_title(self, font, Label::tab_deals, 0x37b, 2);
	civ3::engine::surface_set_font(surface, font, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	civ3::engine::opengl_set_line_width(foreign_lines(), 3);
	font = civ3::ui::font_get(0xe, 0);
	Legend legend{self, buffer.ptr(), font, depth};

	legend.show(self.labels()[Label::war].ptr(), 0x14e, 0x80007c00);
	refresh_box(self.check_boxes()[static_cast<uint32_t>(RelationBox::war)]);
	legend.show(self.labels()[Label::peace].ptr(), 0x16f, 0x8000001f);
	refresh_box(self.check_boxes()[static_cast<uint32_t>(RelationBox::peace)]);

	bool any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!civ3::game::player_in_game(civ3::player(a).id())) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !civ3::game::player_in_game(civ3::player(b).id())) continue;
			if (players::can_sign_pact(player(a), b, 0) || (treaties(a, b) & 5)) any = true;
		}
	}
	if (any) {
		legend.show(self.labels()[Label::pact].ptr(), 400, 0x80000210);
		show_box(self.check_boxes()[static_cast<uint32_t>(RelationBox::pact)]);
	} else {
		self.check_boxes()[static_cast<uint32_t>(RelationBox::pact)].window().window().close();
	}
	any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!civ3::game::player_in_game(civ3::player(a).id())) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !civ3::game::player_in_game(civ3::player(b).id())) continue;
			if (players::can_sign_passage(player(a), b, 0) || (treaties(a, b) & 2)) any = true;
		}
	}
	if (any) {
		legend.show(self.labels()[Label::passage].ptr(), 0x1b1, 0x80000200);
		show_box(self.check_boxes()[static_cast<uint32_t>(RelationBox::passage)]);
	} else {
		self.check_boxes()[static_cast<uint32_t>(RelationBox::passage)].window().window().close();
	}
	any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!civ3::game::player_in_game(civ3::player(a).id())) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !civ3::game::player_in_game(civ3::player(b).id())) continue;
			for (int32_t d = 0; d < 32; ++d) {
				if (d == a || d == b || !civ3::game::player_in_game(civ3::player(d).id())) continue;
				if (players::can_sign_alliance(player(a), b, d, 0) ||
				    (player(a).alliances()[d] & (1u << (b & 31))))
					any = true;
			}
		}
	}
	if (any) {
		legend.show(self.labels()[Label::alliance].ptr(), 0x1d2, 0x80007984, true);
		legend.words(0x1dc);
		show_box(self.check_boxes()[static_cast<uint32_t>(RelationBox::alliance)]);
	} else {
		self.check_boxes()[static_cast<uint32_t>(RelationBox::alliance)].window().window().close();
	}
	legend.show(self.labels()[Label::mpp].ptr(), 499, 0x80004210);
	show_box(self.check_boxes()[static_cast<uint32_t>(RelationBox::mpp)]);
}

void foreign_advisor_draw_trade_panel(ForeignAdvisor self) {
	// The legend's buffer, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x130;
	civ3::storage_t<char[0x100]> buffer_storage{};
	const auto buffer = civ3::local_view<char[0x100]>(buffer_storage);
	const Surface surface = self.as<Form>().surface();
	tab_sprite(self, trade_tab_art());
	DrawingFont font = civ3::ui::font_get(0xc, 0);
	this_tab(self, font, Label::tab_trade, 0x32f);
	font = civ3::ui::font_get(0xc, 0);
	tab_title(self, font, Label::tab_relations, 0x2e7, 1);
	tab_title(self, font, Label::tab_deals, 0x37b, 2);
	font = civ3::ui::font_get(0xe, 0);
	civ3::engine::surface_set_font(surface, font, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	civ3::engine::opengl_set_line_width(foreign_lines(), 3);
	font = civ3::ui::font_get(0xe, 0);
	Legend legend{self, buffer.ptr(), font, depth};
	legend.show(self.labels()[Label::trading].ptr(), 0x14e, 0x8000001f);
	refresh_box(self.check_boxes()[static_cast<uint32_t>(RelationBox::trading)]);
	legend.show(self.labels()[Label::route].ptr(), 0x16f, 0x80004200);
	refresh_box(self.check_boxes()[static_cast<uint32_t>(RelationBox::route)]);
	bool any = false;
	for (int32_t a = 0; a < 32; ++a) {
		if (!civ3::game::player_in_game(civ3::player(a).id())) continue;
		for (int32_t b = 0; b < 32; ++b) {
			if (a == b || !civ3::game::player_in_game(civ3::player(b).id())) continue;
			for (int32_t d = 0; d < 32; ++d) {
				if (d == a || d == b || !civ3::game::player_in_game(civ3::player(d).id())) continue;
				if (players::can_sign_embargo(player(a), b, d, 0) ||
				    (player(a).embargoes()[d] & (1u << (b & 31))))
					any = true;
			}
		}
	}
	if (!any) {
		self.check_boxes()[static_cast<uint32_t>(RelationBox::embargo)].window().window().close();
		return;
	}
	legend.show(self.labels()[Label::embargo].ptr(), 400, 0x80007984, true);
	legend.words(0x19a);
	show_box(self.check_boxes()[static_cast<uint32_t>(RelationBox::embargo)]);
}

void foreign_advisor_draw_deals_panel(ForeignAdvisor self) {
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	tab_sprite(self, deals_tab_art());
	DrawingFont font = civ3::ui::font_get(0xc, 0);
	this_tab(self, font, Label::tab_deals, 0x37a);
	font = civ3::ui::font_get(0xc, 0);
	tab_title(self, font, Label::tab_trade, 0x32f, 0);
	tab_title(self, font, Label::tab_relations, 0x2e7, 1);
	civ3::engine::surface_set_font(surface, font, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());

	const auto wrapped = [&](uint32_t text, int32_t y) {
		const int32_t width = deals_tab_art().width().get() - 0x14;
		set(temp, self.labels()[text].ptr());
		civ3::engine::surface_draw_wrapped_at(surface, temp, 0x2e9, y, width);
	};
	const int16_t chosen = self.deals_of().get();
	if (chosen == -1) {
		wrapped(Label::deals_choose, 0x145);
		return;
	}
	const int32_t other = self.record().compared()[static_cast<uint32_t>(static_cast<int32_t>(chosen))].get();
	const int32_t m = civ3::ui::screen_player().get();
	if (!(((other != m && deals(m, other)) || deals(other, m)) && civ3::game::player_in_game(civ3::player(other).id()) && civ3::game::player_in_game(civ3::player(m).id()))) {
		wrapped(Label::deals_none, 0x149);
		return;
	}
	const int32_t top = 0x155 - self.deals_scroll().get();
	TripleNode theirs = deals(other, m), ours = deals(m, other);
	civ3::engine::surface_set_clip_size(surface, 0x2e9, 0x155, 0xcc, 0xb2);
	int32_t y = top;
	// A deal's item: its colour fades as its turns run out; its turns left, in
	// brackets, before its text.
	const auto item = [&](TripleNode node, int32_t until, bool right) {
		const int32_t now = the_game().turn();
		uint32_t color = 0x80000000;
		if (now < until) {
			// A grey's green (0x8000294a's), darker by a twentieth of it for
			// each turn since the 20th before `until`.
			constexpr uint32_t green = (0x8000294au >> 2) & 0xf8;
			const int32_t step = static_cast<int32_t>(static_cast<uint32_t>(the_game().turn().get() - until + 0x14) * green) / 0x14;
			const uint32_t w = ((green - static_cast<uint32_t>(step)) & 0xff) >> 3;
			color = (((w | 0xffe00000u) << 5 | w) << 5) | w;
		}
		civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2);
		const int32_t left = the_game().turn();
		temp_str().bytes()[0] = 0;
		if (left < until) {
			civ3::Bytes(temp).strcat(civ3::Bytes(::civ3::source_literals::str_open_paren.ptr()));
			char digits[12];
			*std::to_chars(digits, digits + 11, until - left).ptr = 0;
			Bytes(temp).strcat(digits);
			civ3::Bytes(temp).strcat(civ3::Bytes(::civ3::source_literals::str_close_paren.ptr()));
			civ3::Bytes(temp).strcat(civ3::Bytes(::civ3::source_literals::str_space.ptr()));
		}
		civ3::ui::deal_item_text(the_diplomacy_form(), temp, node.item()[0].get(), node.item()[1].get(), node.item()[2].get());
		const uint32_t n = civ3::Bytes(temp).length();
		if (right)
			civ3::engine::surface_draw_text_right(surface, temp, 0x3b5, static_cast<uint32_t>(y), static_cast<int32_t>(n));
		else
			civ3::engine::surface_draw_text(surface, temp, 0x2e9, static_cast<uint32_t>(y), static_cast<int32_t>(n));
		y += static_cast<int32_t>(civ3::engine::surface_line_height(surface));
	};
	if (theirs) {
		while (ours) {
			const int32_t their_count = theirs.item()[1].get(), our_count = ours.item()[1].get(), until = ours.item()[2].get();
			theirs = *theirs.next();
			ours = *ours.next();
			for (int32_t k = their_count; k > 0; --k) {
				item(theirs, until, false);
				theirs = *theirs.next();
			}
			for (int32_t k = our_count; k > 0; --k) {
				item(ours, until, true);
				ours = *ours.next();
			}
			if (!theirs) break;
			if (ours) {
				civ3::engine::window_fill_rect(self.as<civ3::Form>(), 0x2e9, static_cast<uint32_t>(y), 0xcc, 4, 0x80007e94);
				y += static_cast<int32_t>(civ3::engine::surface_baseline_height(surface));
			}
		}
	}
	if (const JglSurface jgl = *surface.jgl_surface()) jgl.reset_clip();
	if (y - top > 0xb2) {
		civ3::ui::scroll_bar_defaults_large();
		const ScrollBar bar = self.deals_bar();
		scroll_bar_set_range(bar, 0, y - top - 0xb2);
		scroll_bar_set_position(bar, self.deals_scroll().get());
		bar.as<::civ3::Window>().open(0);
	}
	if (deals(other, m)) {
		civ3::engine::surface_set_style0(surface, 0x8000001f, ~0u, 2, 2);
		temp_str().bytes()[0] = 0;
		civ3::Bytes(temp).strcat(civ3::Bytes(civ3::players::leader_name(player(other))));
		civ3::Bytes(temp).strcat(civ3::Bytes(::civ3::source_literals::str_space.ptr()));
		civ3::Bytes(temp).strcat(civ3::Bytes(civ3::labels::get(0x344)));
		civ3::engine::surface_draw_text(surface, temp, 0x2e9, 0x145, static_cast<int32_t>(civ3::Bytes(temp).length()));
	}
	if (!deals(m, other)) return;
	civ3::engine::surface_set_style0(surface, 0x8000001f, ~0u, 2, 2);
	temp_str().bytes()[0] = 0;
	civ3::Bytes(temp).strcat(civ3::Bytes(civ3::labels::get(0x32c)));
	civ3::Bytes(temp).strcat(civ3::Bytes(::civ3::source_literals::str_space.ptr()));
	civ3::Bytes(temp).strcat(civ3::Bytes(civ3::labels::get(0x340)));
	civ3::engine::surface_draw_text_right(surface, temp, 0x3b5, 0x145, static_cast<int32_t>(civ3::Bytes(temp).length()));
}

void foreign_advisor_draw_title(ForeignAdvisor self) {
	// The title's box, where the original's frame has it; the calls go below.
	civ3::storage_t<UiRect> box_storage{};
	const UiRect box = civ3::local_view<UiRect>(box_storage);
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	civ3::engine::surface_set_font(surface, civ3::ui::font_get(0x18, 0), civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	civ3::engine::surface_set_style0(surface, 0x80000000, ~0u, 2, 2);
	set(temp, self.labels()[Label::title].ptr());
	box.left() = 0xf7;
	box.top() = 0x15;
	box.right() = 0x309;
	box.bottom() = 0x2f;
	civ3::engine::text_spread(temp, 0x104, 0x20, 2);
	const engine::WindowSurface art = civ3::cast<civ3::engine::WindowSurface>(foreign_background().jgl_surface().get());
	const uint32_t width = art ? art.width() : 0;
	civ3::engine::surface_copy_same_area(foreign_background(), surface, 0, 0x15, width, 0x2f - 0x15);
	civ3::engine::surface_draw_text_in_rect(surface, temp, box.as<civ3::Clip>(), static_cast<int32_t>(civ3::Bytes(temp).length()));
}

void foreign_advisor_draw_names(ForeignAdvisor self) {
	// The name's box, where the original's frame has it; the calls go below.
	civ3::storage_t<UiRect> box_storage{};
	const UiRect box = civ3::local_view<UiRect>(box_storage);
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	const DrawingFont font = civ3::ui::font_get(0xc, 1);
	const auto name_of = [&](int32_t p) {
		const Player who = player(p);
		temp_str().bytes()[0] = 0;
		civ3::Bytes(temp).strcat(civ3::Bytes(civ3::players::leader_title(who)));
		civ3::Bytes(temp).strcat(civ3::Bytes(::civ3::source_literals::str_space.ptr()));
		civ3::Bytes(temp).strcat(civ3::Bytes(civ3::players::leader_name(who)));
		civ3::Bytes(temp).strcat(civ3::Bytes(::civ3::source_literals::str_space.ptr()));
		civ3::Bytes(temp).strcat(civ3::Bytes(self.labels()[Label::of].ptr()));
		civ3::Bytes(temp).strcat(civ3::Bytes(::civ3::source_literals::str_space.ptr()));
		civ3::Bytes(temp).strcat(civ3::Bytes(civ3::players::civ_formal_name(who)));
	};
	const auto color_of = [&](int32_t p) {
		const uint32_t color = players::text_color(player(p));
		engine::surface_set_style0(surface, color, ~0u, 2, 2);
	};
	const auto show = [&](int32_t l, int32_t t, int32_t r, int32_t b) {
		box.left() = l;
		box.top() = t;
		box.right() = r;
		box.bottom() = b;
		civ3::engine::surface_draw_wrapped_text_with_font(surface, font, temp, box.as<civ3::Clip>());
	};
	const int32_t m = civ3::ui::screen_player().get();
	temp_str().bytes()[0] = 0;
	color_of(m);
	name_of(m);
	self.record().compared()[0] = civ3::ui::screen_player().get();
	show(0x16b, 0xe4, 0x1dd, 0x134);
	for (int32_t p = 0; p < 32; ++p) {
		if (!civ3::game::player_in_game(civ3::player(p).id()) || player(p).id() == 0 || p == civ3::ui::screen_player().get()) continue;
		int32_t k = 0;
		for (; k < 8; ++k)
			if (self.record().compared()[k].get() == p) break;
		if (k == 8) continue;
		if (!met(civ3::ui::screen_player().get(), p) && !debug_shows()) continue;
		name_of(p);
		const int32_t x = leader_x(k), top = leader_y(k) + (k != 7 ? 0xae : 0) - 0x2d;
		color_of(p);
		show(x, top, x + 0x72, top + 0x50);
	}
}

void foreign_advisor_draw_buttons(ForeignAdvisor self) {
	if (self.record().mode().get() == 2) return;
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	const DrawingFont font = civ3::ui::font_get(0xc, 0);
	const auto style = [&](bool hovered) {
		const uint32_t color = hovered ? 0x80005960 : 0x80000000;
		civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2);
	};
	style(self.hover_all().get() != 0);
	set(temp, self.labels()[Label::all].ptr());
	civ3::engine::surface_draw_text_left_rect_with_font(surface, font, temp, self.box_all().as<civ3::Clip>(), static_cast<int32_t>(civ3::Bytes(temp).length()));
	temp_str().bytes()[0] = 0;
	style(self.hover_none().get() != 0);
	set(temp, self.labels()[Label::none].ptr());
	civ3::engine::surface_draw_text_right_rect_with_font(surface, font, temp, self.box_none().as<civ3::Clip>(), static_cast<int32_t>(civ3::Bytes(temp).length()));
	temp_str().bytes()[0] = 0;
}

void foreign_advisor_draw(ForeignAdvisor self) {
	const Surface surface = self.form().surface();
	for (uint32_t k = 0; k < 6; ++k)
		self.record().mode_0_boxes()[k] =
		    check_box_marked_id(self.check_boxes()[k], 0) != 0;
	for (uint32_t k = 0; k < 3; ++k)
		self.record().mode_1_boxes()[k] =
		    check_box_marked_id(self.check_boxes()[k + 6], 0) != 0;
	const engine::WindowSurface jgl = civ3::cast<civ3::engine::WindowSurface>(self.form().surface().jgl_surface().get());
	civ3::engine::form_clear(self.as<civ3::Form>(), jgl ? jgl.clear_colour() : 0xff);
	const engine::WindowSurface art = civ3::cast<civ3::engine::WindowSurface>(foreign_background().jgl_surface().get());
	const uint32_t height = art ? art.height() : 0;
	const engine::WindowSurface art_2 = civ3::cast<civ3::engine::WindowSurface>(foreign_background().jgl_surface().get());
	const int32_t width = art_2 ? static_cast<int32_t>(art_2.width()) : 0;
	civ3::engine::surface_copy_same_area(foreign_background(), surface, 0x42, 0, static_cast<uint32_t>(width - 0x42), height);
	foreign_advisor_draw_title(self);
	civ3::engine::opengl_init(foreign_lines(), surface);
	civ3::engine::opengl_set_opacity(foreign_lines(), 0x80);
	foreign_advisor_draw_names(self);
	const int32_t mode = self.record().mode().get();
	if (mode == 0)
		foreign_advisor_draw_relations(self);
	else
		foreign_advisor_draw_trade(self);
	foreign_advisor_draw_leaders(self);
	if (mode == 0)
		foreign_advisor_draw_relations_panel(self);
	else if (mode == 1)
		foreign_advisor_draw_trade_panel(self);
	else
		foreign_advisor_draw_deals_panel(self);
	foreign_advisor_draw_buttons(self);
	civ3::ui::advisor_draw(self.as<civ3::Advisor>());
}

int32_t foreign_advisor_poll(ForeignAdvisor self) {
	civ3::net::poll();
	const auto changed = [&](CheckBox one, Field<uint8_t> flag) {
		const bool was = flag.get() != 0;
		const bool differs = check_box_marked_id(one, 0) != 0 ? !was : (check_box_marked_id(one, 0) == 0 && was);
		if (differs) {
			civ3::game::play_sound_effect(0xd);
			self.as<::civ3::Window>().refresh();
			self.as<Window>().present();
		}
	};
	for (uint32_t k = 0; k < 6; ++k) changed(self.check_boxes()[k], self.record().mode_0_boxes()[k]);
	for (uint32_t k = 0; k < 3; ++k) changed(self.check_boxes()[k + 6], self.record().mode_1_boxes()[k]);
	civ3::ui::advisor_poll(self.as<civ3::Advisor>());
	return 1;
}

bool foreign_advisor_can_close(ForeignAdvisor self) {
	if (!self.in_diplomacy().get()) {
		const ForeignAdvisor screen = self;
		for (const Ptr<Sprite>& highlight : {screen.highlight(), screen.highlight_hover()}) {
			if (const Sprite sprite = *highlight) {
				sprite.delete_vector(1);
				highlight.set(0);
			}
		}
		self.deals_bar().form().window().close();
	}
	return true;
}

int32_t foreign_advisor_kind(uint32_t) { return 3; }

bool foreign_advisor_in_diplomacy(ForeignAdvisor self) { return self.in_diplomacy().get() != 0; }

void foreign_advisor_scrolled(ForeignAdvisor self, int32_t, int32_t position) {
	self.deals_scroll() = position;
	foreign_advisor_draw_deals_panel(self);
}

void foreign_advisor_on_move(ForeignAdvisor self, int32_t x, int32_t y) {
	civ3::ui::advisor_mouse_move(self.as<civ3::Advisor>(), x, y);
	bool over_tab = false, over_leader = false;
	const bool cursors = (the_game().preferences() & 0x80000) != 0;
	const auto refresh = [&] { self.as<::civ3::Window>().refresh(); };
	const bool tab_row = y >= 0x122 && y < 0x136;
	if (x >= 0x2df && x < 0x327 && tab_row) {
		if (cursors) {
			set_city_cursor(self);
			over_tab = true;
			if (!self.sounded().get()) {
				if (civ3::engine::feedback_on()) civ3::engine::feedback_play(::civ3::source_literals::str_mouseoverleftright.ptr());
				self.sounded() = 1;
			}
		}
	} else if (tab_row && ((x >= 0x32b && x < 0x373) || (x >= 0x377 && x < 0x3bf))) {
		if (cursors) {
			set_city_cursor(self);
			over_tab = true;
		}
	}
	for (int32_t k = 0; k < 8; ++k) {
		const int32_t p = self.record().compared()[k].get();
		if (p == -1 || !in_box(self.leader_boxes()[k], x, y)) continue;
		if (!civ3::game::player_in_game(civ3::player(p).id())) continue;
		if (!met(civ3::ui::screen_player().get(), p) && p != civ3::ui::screen_player().get()) continue;
		if (!self.spoken()[k].get()) {
			if (k != 0) {
				self.spoken()[k] = 1;
				Field<int32_t> said = self.said();
				said = said.get() + 1;
				if (said.get() == 3) said = 0;
				civ3::ui::foreign_advice_text(self.as<civ3::Advisor>(), k, said.get());
			}
			self.hover_leader() = k;
			if (self.shown_leader().get() != k) self.shown_leader() = k;
			refresh();
		}
		over_leader = true;
	}
	if (!over_leader) {
		self.hover_leader() = -1;
		if (self.shown_leader().get() != -1) {
			self.shown_leader() = -1;
			refresh();
		}
	}
	if (!over_tab) {
		if (self.hover_leader().get() != -1) {
			if (cursors) set_city_cursor(self);
		} else if (self.cursor_set().get()) {
			civ3::engine::window_set_cursor(self.as<civ3::Window>(), 0x7f00);
			self.cursor_set() = 0;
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
	hover_button(self.box_all(), self.hover_all(), self.was_all());
	hover_button(self.box_none(), self.hover_none(), self.was_none());
	int32_t tab = -1;
	if (in_box(self.tab_boxes()[1], x, y))
		tab = 0;
	else if (in_box(self.tab_boxes()[0], x, y))
		tab = 1;
	else if (in_box(self.tab_boxes()[2], x, y))
		tab = 2;
	self.hover_tab() = tab;
	if (self.shown_tab().get() != tab) {
		self.shown_tab() = tab;
		refresh();
	}
	if (!over_leader) civ3::bytes_of(self.spoken()).fill(0, 8);
	if (!civ3::ui::advisors_hover_tabs(civ3::the_advisors(), x, y) && !over_leader) civ3::engine::tooltip_hide();
}

void foreign_advisor_reset(Advisor self) {
	self.as<ForeignAdvisor>().said() = 0;
	self.as<ForeignAdvisor>().first_input() = 0;
	self.as<ForeignAdvisor>().shown_leader() = -1;
	self.as<ForeignAdvisor>().in_diplomacy() = 0;
	self.said_at() = 0;
	self.faded_at() = 0;
	self.fade() = 0;
	self.fading() = 0;
	self.as<ForeignAdvisor>().cursor_set() = 0;
	for (uint32_t k = 0; k < 8; ++k) self.as<ForeignAdvisor>().record().compared()[k] = -1;
	self.as<ForeignAdvisor>().highlight().set(0);
	self.as<ForeignAdvisor>().highlight_hover().set(0);
	self.as<ForeignAdvisor>().hover_tab() = -1;
	self.as<ForeignAdvisor>().shown_tab() = -1;
	self.as<ForeignAdvisor>().hover_leader() = -1;
	self.as<ForeignAdvisor>().deals_of() = 0xffff;
	static constexpr int32_t tabs[3][2] = {{0x2df, 0x327}, {0x32b, 0x373}, {0x377, 0x3bf}};
	for (uint32_t k = 0; k < 3; ++k) {
		self.as<ForeignAdvisor>().tab_boxes()[k].left() = tabs[k][0];
		self.as<ForeignAdvisor>().tab_boxes()[k].right() = tabs[k][1];
		self.as<ForeignAdvisor>().tab_boxes()[k].top() = 0x122;
		self.as<ForeignAdvisor>().tab_boxes()[k].bottom() = 0x136;
	}
	self.as<ForeignAdvisor>().fonts()[0].set(civ3::ui::font_get(8, 0));
	self.as<ForeignAdvisor>().fonts()[2].set(civ3::ui::font_get(0xc, 1));
	self.as<ForeignAdvisor>().fonts()[1].set(civ3::ui::font_get(8, 4));
	self.as<ForeignAdvisor>().relation_colors()[0] = 0x800024a5;
	self.as<ForeignAdvisor>().relation_colors()[1] = static_cast<int32_t>(0x80000010);
	self.as<ForeignAdvisor>().relation_colors()[2] = static_cast<int32_t>(0x8000001f);
	self.as<ForeignAdvisor>().relation_colors()[3] = 0x80007c00;
	self.as<ForeignAdvisor>().relation_colors()[4] = 0x800024a5;
	self.as<ForeignAdvisor>().box_all().top() = 0x219;
	self.as<ForeignAdvisor>().box_all().bottom() = 0x229;
	self.as<ForeignAdvisor>().box_none().top() = 0x219;
	self.as<ForeignAdvisor>().box_none().bottom() = 0x229;
	self.as<ForeignAdvisor>().relation_colors()[5] = static_cast<int32_t>(0x80000000);
	self.as<ForeignAdvisor>().box_all().left() = 0x2e9;
	self.as<ForeignAdvisor>().box_all().right() = 0x333;
	self.as<ForeignAdvisor>().box_none().left() = 0x36c;
	self.as<ForeignAdvisor>().box_none().right() = 0x3b6;
	self.as<ForeignAdvisor>().hover_all() = 0;
	self.as<ForeignAdvisor>().hover_none() = 0;
	self.as<ForeignAdvisor>().was_all() = 0;
	self.as<ForeignAdvisor>().was_none() = 0;
	for (uint32_t k = 0; k < 0x20; ++k) self.as<ForeignAdvisor>().best_unit()[k] = -1;
	const Button button = self.as<ForeignAdvisor>().close_button();
	button_create(button, gaddr<const char>(nullptr), 0x17, 0x3b8, 0x2ce, 0x48, 0x30, self.ptr(), 0u);
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = advisor_close_sprites()[k];
	set(civ3::temp_str().ptr(), civ3::labels::get(0x6f0));
	button_set_tooltip(button, civ3::temp_str().ptr().as<const char>());
	button.as<::civ3::Window>().close();
}

void foreign_advisor_on_left(ForeignAdvisor self, int32_t x, int32_t y) {
	civ3::engine::tooltip_hide();
	const auto hide = [&](RelationBox first, uint32_t n) {
		for (uint32_t k = 0; k < n; ++k) {
			const Window window = self.check_boxes()[static_cast<uint32_t>(first) + k].window().window();
			if (civ3::engine::window_shown(window)) window.close();
		}
	};
	const auto show = [&](RelationBox first, uint32_t n, bool refresh) {
		for (uint32_t k = 0; k < n; ++k) {
			const Window window = self.check_boxes()[static_cast<uint32_t>(first) + k].window().window();
			if (civ3::engine::window_shown(window)) continue;
			window.open(0);
			if (refresh) self.check_boxes()[static_cast<uint32_t>(first) + k].window().window().refresh();
		}
	};
	if (in_box(self.tab_boxes()[1], x, y)) {
		self.deals_bar().form().window().close();
		civ3::game::play_sound_effect(0x15);
		hide(RelationBox::war, 6);
		show(RelationBox::trading, 3, true);
		self.record().mode() = 1;
	}
	if (in_box(self.tab_boxes()[0], x, y)) {
		self.deals_bar().form().window().close();
		civ3::game::play_sound_effect(0x15);
		hide(RelationBox::trading, 3);
		show(RelationBox::war, 6, false);
		self.record().mode() = 0;
	}
	if (in_box(self.tab_boxes()[2], x, y)) {
		hide(RelationBox::trading, 3);
		hide(RelationBox::war, 6);
		civ3::bytes_of(self.record().compared_flags()).fill(0, 8);
		const uint16_t chosen = static_cast<uint16_t>(self.deals_of().get());
		if (chosen != 0xffff) self.record().compared_flags()[static_cast<int16_t>(chosen)] = 1;
		self.record().mode() = 2;
	}
	for (int32_t k = 0; k < 8; ++k) {
		if (!in_box(self.leader_boxes()[k], x, y)) continue;
		const int32_t p = self.record().compared()[k].get();
		if (p == -1 || (p != civ3::ui::screen_player().get() && !met(civ3::ui::screen_player().get(), p))) continue;
		self.deals_bar().form().window().close();
		civ3::game::play_sound_effect(0x19);
		self.deals_scroll() = 0;
		Field<uint8_t> flag = self.record().compared_flags()[k];
		const uint8_t was = flag.get();
		const uint32_t shift = platform::input::asynchronous_key_state(0x10);
		if ((shift & 0xff00) && self.record().mode().get() != 2) {
			bool other = !was;
			for (int32_t j = 0; !other && j < 8; ++j)
				if (j != k && self.record().compared_flags()[j].get()) other = true;
			if (other) flag = !was;
		} else {
			civ3::bytes_of(self.record().compared_flags()).fill(0, 8);
			flag = 1;
			if (self.record().mode().get() == 2)
				self.deals_of() = static_cast<uint16_t>(self.record().compared()[k].get() == civ3::ui::screen_player().get() ? -1 : k);
		}
	}
	const auto mark = [&](UiRect box, uint32_t on) {
		if (!in_box(box, x, y)) return;
		const int32_t mode = self.record().mode().get();
		if (mode != 0 && mode != 1) return;
		civ3::game::play_sound_effect(0xd);
		const RelationBox first = mode == 0 ? RelationBox::war : RelationBox::trading;
		for (uint32_t k = 0, n = mode == 0 ? 6 : 3; k < n; ++k) {
			const CheckBox one = self.check_boxes()[static_cast<uint32_t>(first) + k];
			if (civ3::engine::window_shown(one.window().window())) civ3::ui::check_box_set_checked(one, on);
		}
	};
	mark(self.box_all(), 1);
	mark(self.box_none(), 0);
	civ3::ui::advisor_click(self.as<civ3::Advisor>(), x, y);
	self.as<::civ3::Window>().refresh();
	self.as<Window>().present();
}

namespace {

// Each other civilization in the game that the player met and that the list
// lacks, by a call of f.
template <class F>
void each_unlisted(ForeignAdvisor self, F f) {
	for (int32_t p = 0; p < 32; ++p) {
		if (!civ3::game::player_in_game(civ3::player(p).id()) || player(p).id() == 0 || p == civ3::ui::screen_player().get()) continue;
		bool listed = false;
		for (uint32_t k = 0; k < 8; ++k)
			if (self.record().compared()[k].get() == p) listed = true;
		if (listed || !met(civ3::ui::screen_player().get(), p)) continue;
		if (f(p)) return;
	}
}

} // namespace

void foreign_advisor_on_button(ForeignAdvisor self, int32_t id) {
	// The menu and the popup, where the original's frame has them; the calls
	// go below them.
	civ3::storage_t<ContextMenu> menu_storage{};
	const ContextMenu menu = civ3::local_view<ContextMenu>(menu_storage);
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	civ3::ui::context_menu_construct(menu);
	if (id == 0x17) {
		self.as<Window>().parent()->window().invoke_button(0);
		civ3::ui::context_menu_destruct(menu);
		return;
	}
	const int32_t mode = self.record().mode().get();
	if (mode == 0 && id > -1 && id < 6) {
		Field<uint8_t> flag = self.record().mode_0_boxes()[id];
		flag = !flag.get();
	} else if (mode == 1 && id > -1 && id < 3) {
		Field<uint8_t> flag = self.record().mode_1_boxes()[id];
		flag = !flag.get();
	}
	if (id == 0x16) {
		civ3::ui::context_menu_create(menu, nullptr);
		int32_t items = 0;
		each_unlisted(self, [&](int32_t p) {
			const gaddr<char> name = civ3::players::civ_formal_name(player(p));
			civ3::ui::context_menu_add_item(menu, items, name.as<int8_t>(), false, civ3::Sprite::none());
			++items;
			return false;
		});
		if (items > 0) {
			// The one shown alone is the place the choice takes.
			int32_t alone = -1;
			for (int32_t k = 0; k < 8; ++k) {
				if (!self.record().compared_flags()[k].get()) continue;
				bool other = false;
				for (int32_t j = 0; j < 8; ++j)
					if (j != k && self.record().compared_flags()[j].get()) other = true;
				if (!other) alone = k;
			}
			civ3::ui::context_menu_open(menu, 0x50, 0x7e, 0);
			const auto chosen = civ3::ui::context_menu_chosen(menu);
			const int32_t item = chosen < 0x100 && chosen >= 0 ? menu.items()[chosen].id().get() : -1;
			if (alone > 0) {
				if (item > -1) {
					int32_t n = 0;
					each_unlisted(self, [&](int32_t p) {
						if (n != item) {
							++n;
							return false;
						}
						self.record().compared()[alone] = p;
						self.as<::civ3::Window>().refresh();
						return true;
					});
				}
			} else {
				construct_game_popup(popup);
				popup.as<Popup>().set_script_text(civ3::script_path().ptr(), ::source_literals::str_more_civs.ptr(), -1, 0, 0, 0);
				civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0);
				destroy_game_popup(popup);
			}
		}
	}
	self.as<::civ3::Window>().refresh();
	self.as<Window>().present();
	civ3::ui::context_menu_destruct(menu);
}

void foreign_advisor_on_double(Window self, int32_t x, int32_t y) {
	for (int32_t k = 0; k < 8; ++k) {
		if (!in_box(self.as<ForeignAdvisor>().leader_boxes()[k], x, y)) continue;
		const auto p = [&] { return self.as<ForeignAdvisor>().record().compared()[k].get(); };
		if (p() == -1 || !met(civ3::ui::screen_player().get(), p())) continue;
		if (net::net_globals::diplomacy_form_is_open().get()) {
			if (p() == the_diplomacy_form().other().get()) self.parent()->window().close();
			continue;
		}
		if (!players::would_meet_with(player(p()), civ3::ui::screen_player().get())) {
			const Popup form(get_popup_form());
			const gaddr<const char> noun = players::civ_noun(player(p())).as<const char>();
			engine::text_param_string(0, noun, -1, -1);
			const uint32_t flag = static_cast<uint8_t>(civ3::net::is_multiplayer()) ? 0x4000 : 0;
			form.set_script_text(civ3::script_path().ptr(), ::civ3::source_literals::str_no_diplomacy.ptr(), -1, 0, flag, 0);
			civ3::ui::popup_show(form, 0, 0);
			continue;
		}
		self.as<ForeignAdvisor>().in_diplomacy() = 1;
		self.parent()->window().close();
		self.close();
		diplomacy_form_do_diplomacy(the_diplomacy_form(), -1, 0, p(), uint8_t{1}, uint8_t{0}, uint8_t{0}, TripleList::none(), TripleList::none());
		civ3::the_advisors().as<Window>().run(2, 0, 0);
		window_open(civ3::the_advisors().form().window(), 0u);
		window_open(self, 0u);
		self.as<ForeignAdvisor>().in_diplomacy() = 0;
	}
}

void foreign_advisor_on_right(ForeignAdvisor self, int32_t x, int32_t y) {
	// The menu, where the original's frame has it; the calls go below it.
	civ3::storage_t<ContextMenu> menu_storage{};
	const ContextMenu menu = civ3::local_view<ContextMenu>(menu_storage);
	civ3::ui::context_menu_construct(menu);
	const bool row = y >= 0x122 && y < 0x136;
	const Civilopedia pedia = civ3::the_civilopedia();
	if (row && x >= 0x2df && x < 0x327) {
		civilopedia_open(pedia, ::civ3::source_literals::str_gcon_agreements.ptr(), static_cast<uint8_t>(1));
	} else if (row && x >= 0x32b && x < 0x373) {
		civilopedia_open(pedia, ::civ3::source_literals::str_gcon_trade.ptr(), static_cast<uint8_t>(1));
	} else if (row && x >= 0x377 && x < 0x3bf) {
		civilopedia_open(pedia, ::civ3::source_literals::str_gcon_agreements.ptr(), static_cast<uint8_t>(1));
	} else {
		for (int32_t k = 0; k < 8; ++k) {
			if (!in_box(self.leader_boxes()[k], x, y)) continue;
			if ((static_cast<uint16_t>(platform::input::asynchronous_key_state(0x10)) & 0xff00) && k != 0) {
				civ3::ui::context_menu_create(menu, nullptr);
				int32_t items = 0;
				each_unlisted(self, [&](int32_t p) {
					const gaddr<char> name = civ3::players::civ_formal_name(player(p));
					civ3::ui::context_menu_add_item(menu, items, name.as<int8_t>(), false, civ3::Sprite::none());
					++items;
					return false;
				});
				if (items > 0) {
					civ3::ui::context_menu_open(menu, x, y, 0);
					const auto chosen = civ3::ui::context_menu_chosen(menu);
					const int32_t item = chosen < 0x100 && chosen >= 0 ? menu.items()[chosen].id().get() : -1;
					int32_t n = 0;
					each_unlisted(self, [&](int32_t p) {
						if (n != item) {
							++n;
							return false;
						}
						self.record().compared()[k] = p;
						self.as<::civ3::Window>().refresh();
						return true;
					});
				}
			} else {
				const int32_t p = self.record().compared()[k].get();
				if (p == civ3::ui::screen_player().get() || met(civ3::ui::screen_player().get(), p)) {
					const int32_t link = civilopedia_link(pedia, player(p).race().get(), 0xc);
					civilopedia_show_entry(pedia, link, static_cast<uint8_t>(1));
				}
			}
			break;
		}
	}
	civ3::ui::context_menu_destruct(menu);
}

int32_t foreign_advisor_next_word_kind(ForeignAdvisor self) {
	Field<int32_t> said = self.said();
	said = said.get() + 1;
	if (said.get() == 3) said = 0;
	return said;
}

int32_t foreign_advisor_first_spoken(ForeignAdvisor self) {
	for (int32_t k = 0; k < 8; ++k)
		if (self.spoken()[k].get()) return k;
	return 0;
}

bool foreign_advice_text(Advisor self, int32_t which, int32_t kind) {
	// Its frame's 0x14 bytes and four registers saved.
	const auto compared = [&](int32_t k) { return self.as<ForeignAdvisor>().record().compared()[k].get(); };
	if (which == -1) {
		const auto known = [&](int32_t k) { return compared(k) != -1 && met(civ3::ui::screen_player().get(), compared(k)); };
		int32_t count = 0;
		for (int32_t k = 1; k < 8; ++k)
			if (known(k)) ++count;
		if (!count) return false;
		int32_t left = static_cast<int32_t>(civ3::crt::rand()) % count;
		for (int32_t k = 1; k < 8; ++k) {
			if (!known(k)) continue;
			if (left == 0) {
				kind = static_cast<int32_t>(civ3::crt::rand()) % 3;
				which = k;
			}
			--left;
		}
		if (which == -1) return false;
	}
	const int32_t other = compared(which);
	const Player them = player(other);
	civ3::engine::surface_reset_links(self.as<ForeignAdvisor>().form().surface());
	// The text parameters' last two arguments go on the stack before the
	// text is asked for.
	const auto param = [&](uint32_t n, gaddr<char> text) { civ3::engine::text_param_string(n, text, -1, -1); };
	const auto adjective = [&] { return players::civ_adjective(them); };
	const auto noun = [&] { return players::civ_noun(them); };
	const auto advisor_key = [&](gaddr<const char> key) {
		const auto advisor = static_cast<int32_t>(self.as<ForeignAdvisor>().kind());
		advisor_say_key(civ3::the_advisor_words(), advisor, key);
	};
	const auto opened = [&] {
		self.said_at() = platform::timer::milliseconds();
		self.fading() = 0;
	};
	const auto say = [&](gaddr<const char> key) {
		opened();
		advisor_key(key);
		civ3::ui::window_refresh(self.as<civ3::Form>());
		return true;
	};
	const bool relations = static_cast<uint32_t>(self.as<ForeignAdvisor>().record().mode().get()) == 0;
	if (kind == 0) {
		// Its mood toward the player, in the words of the labels' lines
		// 0x1c to 0x20.
		param(0, noun());
		const int32_t mood = players::mood_toward(them, civ3::ui::screen_player().get(), 0);
		const auto line = [&](uint32_t k) { return self.as<ForeignAdvisor>().labels()[k].ptr(); };
		const auto mood_word = [&](uint32_t k, int32_t value, gaddr<const char> key) {
			param(1, line(k));
			civ3::the_advisors().mood() = value;
			civ3::ui::window_refresh(civ3::the_advisors().form());
			advisor_key(key);
		};
		if (mood == 0 || mood == 1) mood_word(0x1c + (mood != 0), 0, ::source_literals::str_fa_happiness_1.ptr());
		if (mood == 2) mood_word(0x1e, 0, ::source_literals::str_fa_happiness_1.ptr());
		else if (mood == 3 || mood == 4) mood_word(0x1f + (mood != 3), 2, ::source_literals::str_fa_happiness_2.ptr());
		opened();
		civ3::ui::window_refresh(self.as<civ3::Form>());
		return true;
	}
	const Player mine = player(static_cast<uint32_t>(civ3::the_main_screen().screen_player().get()));
	if (relations && kind == 1) {
		// The strongest attack of the units of theirs that the player sees
		// or knows of through an embassy or spy, kept by player.
		Field<int32_t> best = self.as<ForeignAdvisor>().best_unit()[other];
		const civ3::Ptr<civ3::biq::UnitType> types = the_scenario().unit_types();
		const Map map = the_map();
		const IdList units = the_unit_list();
		for (int32_t k = 0; k <= units.last(); ++k) {
			const Unit u = find_unit(units, k);
			if (!u || u.owner() != other) continue;
			const auto index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(u.y()) + ((static_cast<uint32_t>(u.x()) & 0xffff) >> 1)) & 0xffff);
			const Tile at = map::tile(map, index), on = map::tile_at(u.x(), u.y());
			const uint32_t seen = at.visible()[0] | at.visible()[1] | on.visible()[2] | on.visible_by_recon();
			if (!(seen & (1u << (static_cast<uint32_t>(mine.id()) & 31))) && !players::embassy_or_spy(mine, other))
				continue;
			if (best == -1 || types[u.type()].attack() > types[best.get()].attack()) best = u.type();
		}
		if (best == -1) {
			param(0, adjective());
			return say(::source_literals::str_fa_no_knowledge.ptr());
		}
		param(0, noun());
		param(1, types[best.get()].name().ptr());
		return say(::source_literals::str_fa_best_unit.ptr());
	}
	if (relations && kind == 2) {
		param(0, adjective());
		param(1, culture_compare_text(culture_comparison_receiver().ptr(), mine.culture().total(), them.culture().total()));
		return say(::source_literals::str_fa_cultural.ptr());
	}
	if (relations || (kind != 1 && kind != 2)) return true;
	// Trade: a good that they could sell the player (1) or the player them
	// (2), with a trade route between them.
	if (!players::trade_route_to(mine, other, true)) {
		param(0, adjective());
		return say(::source_literals::str_fa_no_can_trade.ptr());
	}
	const Player seller = kind == 1 ? them : mine;
	const int32_t buyer = kind == 1 ? civ3::ui::screen_player().get() : other;
	for (int32_t g = 0; g < the_scenario().resource_count(); ++g) {
		if (!players::can_export(seller, buyer, g, true, 1, true)) continue;
		param(0, noun());
		param(1, the_scenario().resources()[g].name().ptr());
		return say(kind == 1 ? ::source_literals::str_fa_import_good.ptr() : ::source_literals::str_fa_export_good.ptr());
	}
	param(0, noun());
	return say(kind == 1 ? ::source_literals::str_fa_no_surplus.ptr() : ::source_literals::str_fa_we_no_surplus.ptr());
}

void foreign_advisor_arrange(ForeignAdvisor self) {
	self.close_button().control().form().window().open(0);
	const int32_t sp = civ3::ui::screen_player().get();
	const uint32_t bits = the_game().player_bits();
	int32_t met = 0;
	for (int32_t p = 0; p < 32; ++p) {
		const int32_t id = player(p).id();
		if ((bits & (1u << (id & 31))) && id != 0 && p != sp && (player(sp).contact()[p] & 1)) ++met;
	}
	if (met > 7) self.more_civs_button().control().form().window().open(0);
}

} // namespace civ3::ui

// A scroll bar's tracking (slot 0xe4, of this form and of others): taken
// as its setting, slot 0xe8 of the same window.
uint32_t civ3::ui::window_scroll_tracked(Window self, uint32_t bar, uint32_t position) {
	return self.scroll(static_cast<int32_t>(bar), static_cast<int32_t>(position));
}
// The screen's members: the advisors' base, a DataIO (0x5b8, "FAXX",
// ForeignRecord below), two buttons (0x38f0 and 0x3fc4), two arrays of check
// boxes (six at 0x4698, three at 0x6e10) and a scroll bar (0x81cc).
namespace {
using civ3::ForeignRecord;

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

civ3::ui::ForeignAdvisor civ3::ui::foreign_advisor_construct(const ForeignAdvisor a) {
	const ForeignAdvisor screen = a;
	civ3::ui::construct_advisor_base(a.as<Advisor>());
	civ3::engine::dataio_construct(screen.record().io());
	civ3::ui::construct_button(screen.more_civs_button());
	civ3::ui::construct_button(screen.close_button());
	const auto construct_boxes = [&](uint32_t first, int32_t count) {
		civ3::crt::eh_vector_vb_constructor_iterator(screen.check_boxes()[first].ptr(), sizeof(CheckBox::Layout), count, ::civ3::code_of<&civ3::ui::check_box_construct>(), ::civ3::code_of<&civ3::ui::check_box_complete_destruct>());
	};
	construct_boxes(0, relation_box_count);
	construct_boxes(relation_box_count, trade_box_count);
	civ3::ui::construct_scroll_bar(screen.deals_bar());
	civ3::ui::set_form_vtables(screen.form(), CIV3_VTABLE(foreign_advisor_vtable), CIV3_VTABLE(foreign_advisor_part_vtable));
	screen.record().io().vtable() = CIV3_VTABLE(foreign_advisor_dataio_vtable);
	for (uint32_t k = 0; k < 0x2c; ++k) screen.labels()[k].bytes()[0] = 0;
	for (uint32_t k = 0; k < 6; ++k) screen.relation_colors()[k] = 0xffffffffu;
	// The screen player, then for each of the players 1 to 7 the last
	// player from it on who is in the game, played by a person and not the
	// screen player (the original's loop, which starts each search at the
	// slot's own player).
	const int32_t me = civ3::the_main_screen().screen_player().get();
	const ForeignRecord record = screen.record();
	record.people()[0] = me;
	const civ3::Game game = civ3::the_game();
	for (int32_t k = 1; k < 8; ++k)
		for (int32_t j = k; j < 32; ++j) {
			const uint32_t bit = 1u << (static_cast<uint32_t>(civ3::the_players()[static_cast<uint32_t>(j)].id().get()) & 31);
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
	record.io().set_block(record, foreign_block);
	return a;
}
// The members' destructors, the last first; it leaves the vtables as they
// are.
void civ3::ui::foreign_advisor_destruct(const ForeignAdvisor a) {
	const ForeignAdvisor screen = a;
	civ3::ui::destruct_scroll_bar(screen.deals_bar().form());
	const auto destruct_boxes = [&](uint32_t first, uint32_t count) {
		civ3::crt::eh_vector_destructor_iterator(screen.check_boxes()[first].ptr(), sizeof(CheckBox::Layout), count, ::civ3::code_of<&civ3::ui::check_box_complete_destruct>());
	};
	destruct_boxes(relation_box_count, trade_box_count);
	destruct_boxes(0, relation_box_count);
	civ3::ui::button_destruct(screen.close_button());
	civ3::ui::button_destruct(screen.more_civs_button());
	civ3::engine::dataio_destruct(screen.record().io());
	civ3::ui::destruct_advisor_base(a.as<Advisor>());
}
// The deleting destructor (the vtable's slot 0).
civ3::ui::ForeignAdvisor civ3::ui::foreign_advisor_delete(ForeignAdvisor self, uint32_t flags) {
	civ3::ui::foreign_advisor_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
// The same from the second base's vtable (0x66c91c, slot 0xc).
civ3::ui::ForeignAdvisor civ3::ui::foreign_advisor_base_delete(Surface surface, uint32_t flags) {
	const ForeignAdvisor self = Form::from_surface(surface).as<ForeignAdvisor>();
	civ3::ui::foreign_advisor_destruct(self);
	if (flags & 1) civ3::crt::operator_delete(self.ptr());
	return self;
}
// The same from its DataIO base's vtable (0x66c908, slot 0), the base at
// 0x5b8: a jump to the deleting destructor.
civ3::ui::ForeignAdvisor civ3::ui::foreign_advisor_dataio_delete(DataIO record, uint32_t flags) {
	return foreign_advisor_delete(ForeignAdvisor::from_record_io(record), flags);
}

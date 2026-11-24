// The lobby's drawing and its pointer's moves (civ3/include/civ3/ui/mp_lobby.h).

#include "civ3/ui/front_end.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/text_helpers.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_players_of, "%d / %d");

} // namespace source_literals
} // namespace

#include "civ3/ui/mp_lobby.h"

#include <array>
#include <cstring>

#include "civ3/crt/format.h"
#include "civ3/game/labels.h"
#include "civ3/engine/pcx.h"


namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), civ3::text_labels(c)[(offset) / 4].get()).addr;
}

uint32_t length(const rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(::civ3::Bytes(c, text).str().size()); }

void append(rc::Cpu& c, uint32_t to, uint32_t text) { ::civ3::Bytes(c, to + length(c, to)).strcpy(::civ3::Bytes(c, text)); }

bool empty(const rc::Cpu& c, uint32_t text) { return Bytes(c, text).at<uint8_t>(0).get() == 0; }

// The game's temporary string emptied and a label appended to it.
uint32_t set_temp(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	civ3::temp_str(c).bytes()[0] = 0;
	append(c, civ3::temp_str(c).addr, label(c, depth, offset));
	return civ3::temp_str(c).addr;
}

// The colours by the display's format, which jgl's IsRGB565 says is never
// 565 (civ3/engine/pcx.h, jgl_object): RGB555's of the originals' pairs.
constexpr uint32_t black = 0x80000000, hover = 0x80005960, plain = 0x80007ff9, chat_colour = 0x80007fd9,
                   games_colour = 0x80007fff;

void style(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t colour) {
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, civ3::Surface(c, surface), colour, u32(-1), 2, 2);
}

void font(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t size) {
	const Surface font_surface(c, surface);
	const DrawingFont main_font = civ3::ui::font_get_at(c, depth, size, 0, 0);
	direct_at<engine::surface_set_font>(c, depth, font_surface, main_font, DrawingFont(c, 0), DrawingFont(c, 0), DrawingFont(c, 0));
}

int32_t width(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t text) {
	return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
		civ3::Surface(c, surface), text));
}

int32_t line_height(rc::Cpu& c, uint32_t depth, uint32_t surface) {
	return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_line_height>(c, depth,
		civ3::Surface(c, surface)));
}

// The text cut a character at a time to `most` pixels, with "..." after it
// (its width asked once before and again after each cut).
void fit_with_dots(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t text, int32_t most) {
	if (width(c, depth, surface, text) <= most) return;
	int32_t room = most - width(c, depth, surface, ::civ3::source_literals::str_ellipsis.ptr().addr);
	while (width(c, depth, surface, text) > room) {
		const uint32_t last = text + length(c, text) - 1;
		Bytes(c, last).at<uint8_t>(0).set(0);
		room = most - width(c, depth, surface, ::civ3::source_literals::str_ellipsis.ptr().addr);
	}
	append(c, text, ::civ3::source_literals::str_ellipsis.ptr().addr);
}

// The headings' labels by their column, and the buttons' by their spot.
constexpr std::array<uint32_t, 6> headings = {0x11c, 0x120, 0x124, 0x128, 0x12c, 0x130};

} // namespace

void mp_lobby_draw(rc::Cpu& c, MpLobby self) {
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.background().addr),
		self.form().surface(), 0, 0, civ3::Palette(c, 0));
	direct<mp_lobby_draw_texts>(c, self);
	direct<mp_lobby_draw_games>(c, self);
	direct<mp_lobby_draw_chat>(c, self);
}

void mp_lobby_draw_texts(rc::Cpu& c, MpLobby self) {
	// A heading's place, two pixels up, is made in the frame, where the
	// original has it, as its address is passed on; the calls go below it.
	constexpr uint32_t depth = 0x24;
	const UiRect heading = Frame(c).local<UiRect>(0x10);
	const uint32_t surface = self.form().surface().addr;
	const uint32_t temp = civ3::temp_str(c).addr;
	style(c, depth, surface, black);
	font(c, depth, surface, 0x18);
	// "MULTIPLAYER", spread out and centred across the top.
	set_temp(c, depth, 0x118);
	civ3::direct_at<civ3::engine::text_spread>(c, depth, temp, 0x104, 0x20, 2);
	civ3::direct_at<civ3::engine::surface_draw_text_centered>(c, depth, civ3::Surface(c, surface), temp, 0, 0x19,
		0x400, static_cast<int32_t>(length(c, temp)));
	// GameSpy's password's box, of its Location's, and its spot.
	if (self.location() == 1) {
		font(c, depth, surface, 0xe);
		const uint32_t box = self.hovered() == MpLobby::password_spot ? check_box_sprites(c)[1].addr
		                     : self.password()                       ? check_box_sprites(c)[2].addr
		                                                             : check_box_sprites(c)[0].addr;
		civ3::direct_at<civ3::engine::sprite_draw>(c, depth, civ3::Sprite(c, box), civ3::Surface(c, surface), 0x1a,
			0x48, civ3::Palette(c, 0));
		set_temp(c, depth, 0x9c);
		civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, surface), temp, 0x2c, 0x4a,
			static_cast<int32_t>(length(c, temp)));
		const UiRect spot = self.spots()[MpLobby::password_spot];
		const int32_t w = width(c, depth, surface, temp);
		spot.left() = 0x1a;
		spot.top() = 0x48;
		spot.right() = w + 0x46;
		spot.bottom() = 0x58;
	}
	font(c, depth, surface, 0x10);
	// The columns' headings, the sort's column's with its arrow.
	for (int32_t column = 0; column < 6; ++column) {
		const int32_t spot_k = MpLobby::sort_name + column;
		style(c, depth, surface, self.hovered() == spot_k ? hover : black);
		set_temp(c, depth, headings[u32(column)]);
		const UiRect spot = self.spots()[u32(spot_k)];
		heading.left() = spot.left();
		heading.top() = spot.top() - 2;
		heading.right() = spot.right();
		heading.bottom() = spot.bottom() - 2;
		civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, civ3::Surface(c, surface), temp,
			civ3::Clip(c, heading.addr), static_cast<int32_t>(length(c, temp)));
		if (self.sort_column() == column)
			civ3::direct_at<civ3::engine::sprite_draw>(c, depth,
				civ3::Sprite(c, (self.ascending() ? self.arrow_ascending() : self.arrow_descending()).addr),
				civ3::Surface(c, surface), u32((spot.right() + spot.left()) / 2 - 0xf), 0x6a, civ3::Palette(c, 0));
	}
	font(c, depth, surface, 0x10);
	// The nick, cut to its spot.
	style(c, depth, surface, self.hovered() == MpLobby::nick_spot ? hover : black);
	::civ3::Bytes(c, temp).strcpy(::civ3::Bytes(c, self.nick().addr));
	fit_with_dots(c, depth, surface, temp, 0xb4);
	civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, civ3::Surface(c, surface), temp,
		civ3::Clip(c, self.spots()[MpLobby::nick_spot].addr), static_cast<int32_t>(length(c, temp)));
	// The buttons' labels: Host, Join, Refresh (Cancel Refresh while
	// GameSpy's rooms are listed), Location and its value, and Filters.
	const std::array<uint32_t, 6> buttons = {0x134, 0x138, self.refreshing() ? 0xd4u : 0x13cu, 0x140,
	                                          self.location() == 0 ? 0x114u : 0x144u, 0x148};
	for (uint32_t k = 0; k < buttons.size(); ++k) {
		style(c, depth, surface, self.hovered() == static_cast<int32_t>(k) ? hover : plain);
		set_temp(c, depth, buttons[k]);
		civ3::direct_at<civ3::engine::surface_draw_text_in_rect>(c, depth, civ3::Surface(c, surface), temp,
			civ3::Clip(c, self.spots()[k].addr), static_cast<int32_t>(length(c, temp)));
	}
	style(c, depth, surface, black);
	// "PING: " and the ping's filter.
	set_temp(c, depth, 0x130);
	append(c, temp, ::civ3::source_literals::str_colon_space.ptr().addr);
	const int32_t ping = self.ping_filter();
	append(c, temp, label(c, depth, ping == 0 ? 0xe8 : ping == 1 ? 0xec : 0xf0));
	civ3::direct_at<civ3::engine::surface_draw_text>(c, depth, civ3::Surface(c, surface), temp, 0x19, 0x156,
		static_cast<int32_t>(length(c, temp)));
	font(c, depth, surface, 0xe);
	// The filters on, the players', the state's (joined by "," alone, as the
	// original's), the turns' and the rules', in that order.
	Bytes(c, temp).at<uint8_t>(0).set(0);
	bool first = true;
	const auto add = [&](bool on, uint32_t separator, uint32_t text) {
		if (!on) return;
		if (!first) append(c, temp, separator);
		append(c, temp, label(c, depth, text));
		first = false;
	};
	const uint32_t players = self.player_filters(), states = self.state_filters(), types = self.type_filters(),
	               rules = self.rules_filters();
	add(players & 1, ::civ3::source_literals::str_comma_space.ptr().addr, 0xf4);
	add(players & 2, ::civ3::source_literals::str_comma_space.ptr().addr, 0xf8);
	add(states & 1, ::civ3::source_literals::str_comma.ptr().addr, 0x18c);
	add(states & 2, ::civ3::source_literals::str_comma.ptr().addr, 0xe0);
	add(states & 4, ::civ3::source_literals::str_comma.ptr().addr, 0xe4);
	add(types & 1, ::civ3::source_literals::str_comma_space.ptr().addr, 0xfc);
	add(types & 2, ::civ3::source_literals::str_comma_space.ptr().addr, 0x100);
	add(types & 4, ::civ3::source_literals::str_comma_space.ptr().addr, 0x1ec);
	add(rules & 0x10, ::civ3::source_literals::str_comma_space.ptr().addr, 0x1b4);
	add(rules & 2, ::civ3::source_literals::str_comma_space.ptr().addr, 0x1a8);
	add(rules & 4, ::civ3::source_literals::str_comma_space.ptr().addr, 0x1ac);
	add(rules & 8, ::civ3::source_literals::str_comma_space.ptr().addr, 0x1b0);
	add(rules & 0x20, ::civ3::source_literals::str_comma_space.ptr().addr, 0x1b8);
	add(rules & 1, ::civ3::source_literals::str_comma_space.ptr().addr, 0x194);
	add(rules & 0x40, ::civ3::source_literals::str_comma_space.ptr().addr, 0x19c);
	civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth, civ3::Surface(c, surface), temp, 0x19, 0x177,
		0xb4);
}

void mp_lobby_draw_chat(rc::Cpu& c, MpLobby self) {
	// The clip kept and the chat's box set as the clip, in the frame where
	// the original has them, as their addresses are passed on; the calls
	// go below them.
	constexpr uint32_t depth = 0x34;
	const uint32_t kept = Frame(c).local<UiRect>(0x10).addr;
	const UiRect box = Frame(c).local<UiRect>(0x20);
	const uint32_t surface = self.form().surface().addr;
	if (const uint32_t jgl = Surface(c, surface).jgl_surface()) engine::WindowSurface(c, jgl).get_clip_at(c, depth, UiRect(c, kept));
	::civ3::Window(c, self.chat_text().addr).refresh_at(c, depth);
	const uint32_t f2 = civ3::ui::font_get_at(c, depth, 0x10, 2, 0).addr;
	const uint32_t f1 = civ3::ui::font_get_at(c, depth, 0x10, 1, 0).addr;
	const uint32_t f0 = civ3::ui::font_get_at(c, depth, 0x10, 0, 0).addr;
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, civ3::Surface(c, surface), civ3::DrawingFont(c, f0),
		civ3::DrawingFont(c, f1), civ3::DrawingFont(c, f2), civ3::DrawingFont(c, 0));
	style(c, depth, surface, chat_colour);
	// The ring's line at the scroll bar's place from its end.
	const auto ring = [](int32_t v) { return v % 0x100; };
	const int32_t count = ring(self.chat_last() - self.chat_first() + 0x100);
	int32_t line = ring(self.chat_scrolled() - count + 0xff + self.chat_last());
	if (empty(c, self.chat()[u32(line)].addr)) return;
	const int32_t lh1 = line_height(c, depth, surface), lh2 = line_height(c, depth, surface);
	box.left() = 0x2a;
	box.top() = lh2 * -5 + 0x2c0;
	box.right() = 0x3d4;
	box.bottom() = box.top() + lh1 * 5;
	civ3::direct_at<civ3::engine::surface_set_clip>(c, depth, civ3::Surface(c, surface), civ3::Clip(c, box.addr));
	const auto restore = [&] { civ3::direct_at<civ3::engine::surface_set_clip>(c, depth, civ3::Surface(c, surface),
		civ3::Clip(c, kept)); };
	Field<int32_t> lines = self.chat_lines()[u32(line)];
	if (lines == -1) {
		const int32_t bottom = static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth,
			civ3::Surface(c, surface), self.chat()[u32(line)].addr, 0x2a, 0x2c0 - line_height(c, depth, surface),
			0x3aa));
		if (bottom > 0x2c0) {
			const int32_t lh = line_height(c, depth, surface);
			lines = (lh - 0x2c0 + bottom) / line_height(c, depth, surface);
			self.chat_overflowed() = 1;
			restore();
			return;
		}
		lines = 1;
	} else {
		civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth, civ3::Surface(c, surface),
			self.chat()[u32(line)].addr, 0x2a, 0x2c0 - line_height(c, depth, surface) * lines, 0x3aa);
	}
	int32_t y = 0x2c0 - line_height(c, depth, surface) * self.chat_lines()[u32(line)];
	if (y > 0x266) {
		for (;;) {
			line = line - 1 == -1 ? 0xff : line - 1;
			const int32_t n = self.chat_lines()[u32(line)];
			if (n == -1) break;
			civ3::direct_at<civ3::engine::surface_draw_wrapped_at>(c, depth, civ3::Surface(c, surface),
				self.chat()[u32(line)].addr, 0x2a, y - line_height(c, depth, surface) * n, 0x3aa);
			y -= line_height(c, depth, surface) * self.chat_lines()[u32(line)];
			if (y < 0x267) break;
		}
	}
	restore();
}

void mp_lobby_draw_games(rc::Cpu& c, MpLobby self) {
	const uint32_t surface = self.form().surface().addr;
	font(c, 0, surface, 0xe);
	style(c, 0, surface, games_colour);
	int32_t shown = 0, row = 0;
	for (uint32_t k = 0; k < MpLobby::games_max; ++k) {
		if (empty(c, self.games()[k].addr)) continue;
		if (self.games_scrolled() <= shown && shown < self.games_scrolled() + MpLobby::rows) {
			direct<mp_lobby_draw_game>(c, self, static_cast<int32_t>(k), row, shown);
			++row;
		}
		++shown;
	}
	self.games_count() = shown;
	const ScrollBar bar = self.games_bar();
	if (shown > MpLobby::rows) {
		direct<scroll_bar_set_range>(c, bar, 0, shown - MpLobby::rows);
		direct<scroll_bar_set_position>(c, bar, self.games_scrolled());
		::civ3::Window(c, bar.addr).open(c, 0);
		return;
	}
	::civ3::Window(c, bar.addr).close(c);
}

void mp_lobby_draw_game(rc::Cpu& c, MpLobby self, int32_t game, int32_t row, int32_t shown) {
	const uint32_t surface = self.form().surface().addr;
	const uint32_t temp = civ3::temp_str(c).addr;
	const MpGame g = self.games()[u32(game)];
	const int32_t y = row * MpLobby::row_height;
	// The selected game's row tinted, by its place among the games shown
	// (0x00480ff8), which the selection is not where empty slots come
	// before it: the original's.
	if (self.selected() == shown)
		civ3::direct<civ3::engine::sprite_draw_tinted>(c, civ3::Sprite(c, self.bar().addr),
			civ3::Surface(c, surface), 0xe4, u32(y + 0x81), 0x3e99999a, civ3::Palette(c, 0), 0);
	Bytes(c, temp).at<uint8_t>(0).set(0);
	append(c, temp, g.addr);
	// The name cut to 0xaa pixels, with "..." after it.
	if (width(c, 0, surface, temp) > 0xaa) {
		while (width(c, 0, surface, temp) > 0xaa) {
			const uint32_t last = temp + length(c, temp) - 1;
			Bytes(c, last).at<uint8_t>(0).set(0);
		}
		append(c, temp, ::civ3::source_literals::str_ellipsis.ptr().addr);
	}
	const auto draw = [&](int32_t x) {
		civ3::direct<civ3::engine::surface_draw_text>(c, civ3::Surface(c, surface), temp, u32(x), u32(y + 0x84),
			static_cast<int32_t>(length(c, temp)));
	};
	draw(0xec);
	const auto clamp = [](int32_t v, int32_t most) { return v < 0 ? 0 : v > most ? most : v; };
	set_temp(c, 0, 0x1e8 + 4 * u32(clamp(g.turns(), 5)));
	draw(0x1ab);
	set_temp(c, 0, g.rules() == 0 ? 0x194 : 0x198 + 4 * u32(clamp(g.rules(), 10)));
	draw(0x241);
	set_temp(c, 0, 0x14c + 4 * u32(clamp(g.state(), 4)));
	draw(0x2d0);
	Bytes(c, temp).at<uint8_t>(0).set(0);
	crt::format(c, temp, ::source_literals::str_players_of.ptr().addr, g.players().get(), g.most_players().get());
	draw(0x32f);
	// The ping's box by its ping: below 200, below 400, or more
	// (0x0048136b to 0x004813c1).
	const int32_t ping = g.ping();
	const uint32_t box = ping < 200 ? 0 : ping < 400 ? 1 : 2;
	civ3::direct<civ3::engine::sprite_draw>(c, civ3::Sprite(c, self.small_boxes()[box].addr),
		civ3::Surface(c, surface), 0x391, u32(y + 0x82), civ3::Palette(c, 0));
	Bytes(c, temp).at<uint8_t>(0).set(0);
	crt::format(c, temp, ::civ3::source_literals::str_number.ptr().addr, g.ping().get());
	style(c, 0, surface, black);
	civ3::direct<civ3::engine::surface_draw_text_in>(c, civ3::Surface(c, surface), temp, 0x38f, u32(y + 0x82), 0x2b,
		0x10, static_cast<int32_t>(length(c, temp)));
	style(c, 0, surface, games_colour);
}

void mp_lobby_on_mouse_move(rc::Cpu& c, MpLobby self, int32_t x, int32_t y) {
	const int32_t was = self.hovered();
	uint32_t sound = ::civ3::source_literals::str_mouseoverleft.ptr().addr;
	const auto in = [&](uint32_t k) {
		const UiRect r = self.spots()[k];
		return x >= r.left() && x <= r.right() && y <= r.bottom() && y >= r.top();
	};
	// The spots in the original's order; the Location's value takes the
	// pointer as none.
	static constexpr std::array<int32_t, 14> order = {0, 1, 2, 3, 4, 5, 12, 6, 7, 8, 9, 10, 11, 13};
	int32_t found = -2;
	for (const int32_t k : order)
		if (in(u32(k))) {
			found = k == MpLobby::location_label ? -1 : k;
			break;
		}
	// A game's tooltip, its name, beside the pointer.
	const auto tip = [&](MpGame g) {
		if (self.tip_shown() == self.hovered()) return;
		self.tip().bytes()[0].set(0);
		append(c, self.tip().addr, g.addr);
		const UiRect r = self.tip_rect();
		r.top() = y;
		r.left() = x;
		r.bottom() = y + 0xa;
		r.right() = x + 0x14;
		civ3::direct<civ3::engine::window_invalidate>(c, civ3::Window(c, self.addr), civ3::UiRect(c, r.addr));
		civ3::direct<civ3::engine::window_show_tip>(c, civ3::Window(c, self.addr), self.tip().addr,
			civ3::UiRect(c, r.addr));
	};
	if (found != -2) {
		self.hovered() = found;
	} else if (x > 0xec && x < 0x3c2 && y > 0x84 && y < 0x232) {
		int32_t rows = (y - MpLobby::rows_top) / MpLobby::row_height + self.games_scrolled();
		uint32_t k = 0;
		for (; k < MpLobby::games_max - 1; ++k) {
			if (rows <= 0) break;
			if (!empty(c, self.games()[k].addr)) --rows;
		}
		const int32_t spot = static_cast<int32_t>(k) + MpLobby::game_spot;
		if (static_cast<int32_t>(k) == self.selected()) {
			if (self.hovered() != spot) {
				self.hovered() = spot;
				sound = ::civ3::source_literals::str_mouseoverdoubleclick.ptr().addr;
				tip(self.games()[k]);
				self.tip_shown() = self.hovered();
			}
		} else if (!empty(c, self.games()[k].addr)) {
			self.hovered() = spot;
			tip(self.games()[k]);
			self.tip_shown() = self.hovered();
		} else {
			self.hovered() = -1;
		}
	} else {
		self.hovered() = -1;
	}
	if (self.hovered() == was) return;
	if (self.hovered() < MpLobby::game_spot) {
		self.tip_shown() = -1;
		civ3::direct<civ3::engine::tooltip_hide>(c);
	}
	if (self.hovered() != -1 && civ3::direct<civ3::engine::feedback_on>(c))
		civ3::direct<civ3::engine::feedback_play>(c, gaddr<const char>(sound));
	::civ3::Window(c, self.addr).refresh(c);
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_lobby_draw, civ3::ui::mp_lobby_draw);
CIV3_ADAPTER(mp_lobby_draw_texts, civ3::ui::mp_lobby_draw_texts);
CIV3_ADAPTER(mp_lobby_draw_chat, civ3::ui::mp_lobby_draw_chat);
CIV3_ADAPTER(mp_lobby_draw_games, civ3::ui::mp_lobby_draw_games);
CIV3_ADAPTER(mp_lobby_draw_game, civ3::ui::mp_lobby_draw_game);
CIV3_ADAPTER(mp_lobby_on_mouse_move, civ3::ui::mp_lobby_on_mouse_move);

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

gaddr<char> label(uint32_t offset) {
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[(offset) / 4].get());
}

uint32_t length(gaddr<const char> text) { return static_cast<uint32_t>(::civ3::Bytes(text).str().size()); }

void append(gaddr<char> to, gaddr<const char> text) {
	::civ3::Bytes(to + static_cast<int32_t>(length(to))).strcpy(::civ3::Bytes(text));
}

bool empty(gaddr<const char> text) { return Bytes(text).at<uint8_t>(0).get() == 0; }

// The game's temporary string emptied and a label appended to it.
gaddr<char> set_temp(uint32_t offset) {
	civ3::temp_str().bytes()[0] = 0;
	append(civ3::temp_str().ptr(), label(offset));
	return civ3::temp_str().ptr();
}

// The colours by the display's format, which jgl's IsRGB565 says is never
// 565 (civ3/engine/pcx.h, jgl_object): RGB555's of the originals' pairs.
constexpr uint32_t black = 0x80000000, hover = 0x80005960, plain = 0x80007ff9, chat_colour = 0x80007fd9,
                   games_colour = 0x80007fff;

void style(Surface surface, uint32_t colour) {
	civ3::engine::surface_set_style0(surface, colour, u32(-1), 2, 2);
}

void font(Surface surface, uint32_t size) {
	const Surface font_surface = surface;
	const DrawingFont main_font = civ3::ui::font_get(size, 0);
	engine::surface_set_font(font_surface, main_font, DrawingFont::none(), DrawingFont::none(), DrawingFont::none());
}

int32_t width(Surface surface, gaddr<const char> text) {
	return static_cast<int32_t>(civ3::engine::surface_text_width(surface, text));
}

int32_t line_height(Surface surface) {
	return static_cast<int32_t>(civ3::engine::surface_line_height(surface));
}

// The text cut a character at a time to `most` pixels, with "..." after it
// (its width asked once before and again after each cut).
void fit_with_dots(Surface surface, gaddr<char> text, int32_t most) {
	if (width(surface, text) <= most) return;
	int32_t room = most - width(surface, ::civ3::source_literals::str_ellipsis.ptr());
	while (width(surface, text) > room) {
		const gaddr<char> last = text + static_cast<int32_t>(length(text)) - 1;
		Bytes(last).at<uint8_t>(0).set(0);
		room = most - width(surface, ::civ3::source_literals::str_ellipsis.ptr());
	}
	append(text, ::civ3::source_literals::str_ellipsis.ptr());
}

// The headings' labels by their column, and the buttons' by their spot.
constexpr std::array<uint32_t, 6> headings = {0x11c, 0x120, 0x124, 0x128, 0x12c, 0x130};

} // namespace

void mp_lobby_draw(MpLobby self) {
	civ3::engine::sprite_draw(self.background(), self.form().surface(), 0, 0, civ3::Palette::none());
	mp_lobby_draw_texts(self);
	mp_lobby_draw_games(self);
	mp_lobby_draw_chat(self);
}

void mp_lobby_draw_texts(MpLobby self) {
	// A heading's place, two pixels up, is made in the frame, where the
	// original has it, as its address is passed on; the calls go below it.
	civ3::storage_t<UiRect> heading_storage{};
	const UiRect heading = civ3::local_view<UiRect>(heading_storage);
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	style(surface, black);
	font(surface, 0x18);
	// "MULTIPLAYER", spread out and centred across the top.
	set_temp(0x118);
	civ3::engine::text_spread(temp, 0x104, 0x20, 2);
	civ3::engine::surface_draw_text_centered(surface, temp, 0, 0x19, 0x400, static_cast<int32_t>(length(temp)));
	// GameSpy's password's box, of its Location's, and its spot.
	if (self.location() == 1) {
		font(surface, 0xe);
		const Sprite box = self.hovered() == MpLobby::password_spot ? check_box_sprites()[1]
		                     : self.password()                       ? check_box_sprites()[2]
		                                                             : check_box_sprites()[0];
		civ3::engine::sprite_draw(box, surface, 0x1a, 0x48, civ3::Palette::none());
		set_temp(0x9c);
		civ3::engine::surface_draw_text(surface, temp, 0x2c, 0x4a, static_cast<int32_t>(length(temp)));
		const UiRect spot = self.spots()[MpLobby::password_spot];
		const int32_t w = width(surface, temp);
		spot.left() = 0x1a;
		spot.top() = 0x48;
		spot.right() = w + 0x46;
		spot.bottom() = 0x58;
	}
	font(surface, 0x10);
	// The columns' headings, the sort's column's with its arrow.
	for (int32_t column = 0; column < 6; ++column) {
		const int32_t spot_k = MpLobby::sort_name + column;
		style(surface, self.hovered() == spot_k ? hover : black);
		set_temp(headings[u32(column)]);
		const UiRect spot = self.spots()[u32(spot_k)];
		heading.left() = spot.left();
		heading.top() = spot.top() - 2;
		heading.right() = spot.right();
		heading.bottom() = spot.bottom() - 2;
		civ3::engine::surface_draw_text_in_rect(surface, temp, heading.as<civ3::Clip>(), static_cast<int32_t>(length(temp)));
		if (self.sort_column() == column)
			civ3::engine::sprite_draw((self.ascending() ? self.arrow_ascending() : self.arrow_descending()), surface, u32((spot.right() + spot.left()) / 2 - 0xf), 0x6a, civ3::Palette::none());
	}
	font(surface, 0x10);
	// The nick, cut to its spot.
	style(surface, self.hovered() == MpLobby::nick_spot ? hover : black);
	::civ3::Bytes(temp).strcpy(civ3::bytes_of(self.nick()));
	fit_with_dots(surface, temp, 0xb4);
	civ3::engine::surface_draw_text_in_rect(surface, temp, self.spots()[MpLobby::nick_spot].as<civ3::Clip>(), static_cast<int32_t>(length(temp)));
	// The buttons' labels: Host, Join, Refresh (Cancel Refresh while
	// GameSpy's rooms are listed), Location and its value, and Filters.
	const std::array<uint32_t, 6> buttons = {0x134, 0x138, self.refreshing() ? 0xd4u : 0x13cu, 0x140,
	                                          self.location() == 0 ? 0x114u : 0x144u, 0x148};
	for (uint32_t k = 0; k < buttons.size(); ++k) {
		style(surface, self.hovered() == static_cast<int32_t>(k) ? hover : plain);
		set_temp(buttons[k]);
		civ3::engine::surface_draw_text_in_rect(surface, temp, self.spots()[k].as<civ3::Clip>(), static_cast<int32_t>(length(temp)));
	}
	style(surface, black);
	// "PING: " and the ping's filter.
	set_temp(0x130);
	append(temp, ::civ3::source_literals::str_colon_space.ptr());
	const int32_t ping = self.ping_filter();
	append(temp, label(ping == 0 ? 0xe8 : ping == 1 ? 0xec : 0xf0));
	civ3::engine::surface_draw_text(surface, temp, 0x19, 0x156, static_cast<int32_t>(length(temp)));
	font(surface, 0xe);
	// The filters on, the players', the state's (joined by "," alone, as the
	// original's), the turns' and the rules', in that order.
	Bytes(temp).at<uint8_t>(0).set(0);
	bool first = true;
	const auto add = [&](bool on, gaddr<const char> separator, uint32_t text) {
		if (!on) return;
		if (!first) append(temp, separator);
		append(temp, label(text));
		first = false;
	};
	const uint32_t players = self.player_filters(), states = self.state_filters(), types = self.type_filters(),
	               rules = self.rules_filters();
	add(players & 1, ::civ3::source_literals::str_comma_space.ptr(), 0xf4);
	add(players & 2, ::civ3::source_literals::str_comma_space.ptr(), 0xf8);
	add(states & 1, ::civ3::source_literals::str_comma.ptr(), 0x18c);
	add(states & 2, ::civ3::source_literals::str_comma.ptr(), 0xe0);
	add(states & 4, ::civ3::source_literals::str_comma.ptr(), 0xe4);
	add(types & 1, ::civ3::source_literals::str_comma_space.ptr(), 0xfc);
	add(types & 2, ::civ3::source_literals::str_comma_space.ptr(), 0x100);
	add(types & 4, ::civ3::source_literals::str_comma_space.ptr(), 0x1ec);
	add(rules & 0x10, ::civ3::source_literals::str_comma_space.ptr(), 0x1b4);
	add(rules & 2, ::civ3::source_literals::str_comma_space.ptr(), 0x1a8);
	add(rules & 4, ::civ3::source_literals::str_comma_space.ptr(), 0x1ac);
	add(rules & 8, ::civ3::source_literals::str_comma_space.ptr(), 0x1b0);
	add(rules & 0x20, ::civ3::source_literals::str_comma_space.ptr(), 0x1b8);
	add(rules & 1, ::civ3::source_literals::str_comma_space.ptr(), 0x194);
	add(rules & 0x40, ::civ3::source_literals::str_comma_space.ptr(), 0x19c);
	civ3::engine::surface_draw_wrapped_at(surface, temp, 0x19, 0x177, 0xb4);
}

void mp_lobby_draw_chat(MpLobby self) {
	// The clip kept and the chat's box set as the clip, in the frame where
	// the original has them, as their addresses are passed on; the calls
	// go below them.
	civ3::storage_t<UiRect> kept_storage{};
	const UiRect kept = civ3::local_view<UiRect>(kept_storage);
	civ3::storage_t<UiRect> box_storage{};
	const UiRect box = civ3::local_view<UiRect>(box_storage);
	const Surface surface = self.form().surface();
	if (const engine::WindowSurface jgl = surface.jgl_surface()->as<engine::WindowSurface>()) jgl.get_clip(kept);
	self.chat_text().as<::civ3::Window>().refresh();
	const DrawingFont f2 = civ3::ui::font_get(0x10, 2);
	const DrawingFont f1 = civ3::ui::font_get(0x10, 1);
	const DrawingFont f0 = civ3::ui::font_get(0x10, 0);
	civ3::engine::surface_set_font(surface, f0, f1, f2, civ3::DrawingFont::none());
	style(surface, chat_colour);
	// The ring's line at the scroll bar's place from its end.
	const auto ring = [](int32_t v) { return v % 0x100; };
	const int32_t count = ring(self.chat_last() - self.chat_first() + 0x100);
	int32_t line = ring(self.chat_scrolled() - count + 0xff + self.chat_last());
	if (empty(self.chat()[u32(line)].ptr())) return;
	const int32_t lh1 = line_height(surface), lh2 = line_height(surface);
	box.left() = 0x2a;
	box.top() = lh2 * -5 + 0x2c0;
	box.right() = 0x3d4;
	box.bottom() = box.top() + lh1 * 5;
	civ3::engine::surface_set_clip(surface, box.as<civ3::Clip>());
	const auto restore = [&] { civ3::engine::surface_set_clip(surface, kept.as<civ3::Clip>()); };
	Field<int32_t> lines = self.chat_lines()[u32(line)];
	if (lines == -1) {
		const int32_t bottom = static_cast<int32_t>(civ3::engine::surface_draw_wrapped_at(surface, self.chat()[u32(line)].ptr(), 0x2a, 0x2c0 - line_height(surface), 0x3aa));
		if (bottom > 0x2c0) {
			const int32_t lh = line_height(surface);
			lines = (lh - 0x2c0 + bottom) / line_height(surface);
			self.chat_overflowed() = 1;
			restore();
			return;
		}
		lines = 1;
	} else {
		civ3::engine::surface_draw_wrapped_at(surface, self.chat()[u32(line)].ptr(), 0x2a, 0x2c0 - line_height(surface) * lines, 0x3aa);
	}
	int32_t y = 0x2c0 - line_height(surface) * self.chat_lines()[u32(line)];
	if (y > 0x266) {
		for (;;) {
			line = line - 1 == -1 ? 0xff : line - 1;
			const int32_t n = self.chat_lines()[u32(line)];
			if (n == -1) break;
			civ3::engine::surface_draw_wrapped_at(surface, self.chat()[u32(line)].ptr(), 0x2a, y - line_height(surface) * n, 0x3aa);
			y -= line_height(surface) * self.chat_lines()[u32(line)];
			if (y < 0x267) break;
		}
	}
	restore();
}

void mp_lobby_draw_games(MpLobby self) {
	const Surface surface = self.form().surface();
	font(surface, 0xe);
	style(surface, games_colour);
	int32_t shown = 0, row = 0;
	for (uint32_t k = 0; k < MpLobby::games_max; ++k) {
		if (empty(self.games()[k].name().ptr())) continue;
		if (self.games_scrolled() <= shown && shown < self.games_scrolled() + MpLobby::rows) {
			mp_lobby_draw_game(self, static_cast<int32_t>(k), row, shown);
			++row;
		}
		++shown;
	}
	self.games_count() = shown;
	const ScrollBar bar = self.games_bar();
	if (shown > MpLobby::rows) {
		scroll_bar_set_range(bar, 0, shown - MpLobby::rows);
		scroll_bar_set_position(bar, self.games_scrolled());
		bar.as<::civ3::Window>().open(0);
		return;
	}
	bar.as<::civ3::Window>().close();
}

void mp_lobby_draw_game(MpLobby self, int32_t game, int32_t row, int32_t shown) {
	const Surface surface = self.form().surface();
	const gaddr<char> temp = civ3::temp_str().ptr();
	const MpGame g = self.games()[u32(game)];
	const int32_t y = row * MpLobby::row_height;
	// The selected game's row tinted, by its place among the games shown
	// (0x00480ff8), which the selection is not where empty slots come
	// before it: the original's.
	if (self.selected() == shown)
		civ3::engine::sprite_draw_tinted(self.bar(), surface, 0xe4, u32(y + 0x81), 0x3e99999a, civ3::Palette::none(), 0);
	Bytes(temp).at<uint8_t>(0).set(0);
	append(temp, g.name().ptr());
	// The name cut to 0xaa pixels, with "..." after it.
	if (width(surface, temp) > 0xaa) {
		while (width(surface, temp) > 0xaa) {
			const gaddr<char> last = temp + static_cast<int32_t>(length(temp)) - 1;
			Bytes(last).at<uint8_t>(0).set(0);
		}
		append(temp, ::civ3::source_literals::str_ellipsis.ptr());
	}
	const auto draw = [&](int32_t x) {
		civ3::engine::surface_draw_text(surface, temp, u32(x), u32(y + 0x84), static_cast<int32_t>(length(temp)));
	};
	draw(0xec);
	const auto clamp = [](int32_t v, int32_t most) { return v < 0 ? 0 : v > most ? most : v; };
	set_temp(0x1e8 + 4 * u32(clamp(g.turns(), 5)));
	draw(0x1ab);
	set_temp(g.rules() == 0 ? 0x194 : 0x198 + 4 * u32(clamp(g.rules(), 10)));
	draw(0x241);
	set_temp(0x14c + 4 * u32(clamp(g.state(), 4)));
	draw(0x2d0);
	Bytes(temp).at<uint8_t>(0).set(0);
	crt::format(temp, ::source_literals::str_players_of.ptr(), g.players().get(), g.most_players().get());
	draw(0x32f);
	// The ping's box by its ping: below 200, below 400, or more
	// (0x0048136b to 0x004813c1).
	const int32_t ping = g.ping();
	const uint32_t box = ping < 200 ? 0 : ping < 400 ? 1 : 2;
	civ3::engine::sprite_draw(self.small_boxes()[box], surface, 0x391, u32(y + 0x82), civ3::Palette::none());
	Bytes(temp).at<uint8_t>(0).set(0);
	crt::format(temp, ::civ3::source_literals::str_number.ptr(), g.ping().get());
	style(surface, black);
	civ3::engine::surface_draw_text_in(surface, temp, 0x38f, u32(y + 0x82), 0x2b, 0x10, static_cast<int32_t>(length(temp)));
	style(surface, games_colour);
}

void mp_lobby_on_mouse_move(MpLobby self, int32_t x, int32_t y) {
	const int32_t was = self.hovered();
	gaddr<const char> sound = ::civ3::source_literals::str_mouseoverleft.ptr();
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
		append(self.tip().ptr(), g.name().ptr());
		const UiRect r = self.tip_rect();
		r.top() = y;
		r.left() = x;
		r.bottom() = y + 0xa;
		r.right() = x + 0x14;
		civ3::engine::window_invalidate(self.as<civ3::Window>(), r);
		civ3::engine::window_show_tip(self.as<civ3::Window>(), self.tip().ptr(), r);
	};
	if (found != -2) {
		self.hovered() = found;
	} else if (x > 0xec && x < 0x3c2 && y > 0x84 && y < 0x232) {
		int32_t rows = (y - MpLobby::rows_top) / MpLobby::row_height + self.games_scrolled();
		uint32_t k = 0;
		for (; k < MpLobby::games_max - 1; ++k) {
			if (rows <= 0) break;
			if (!empty(self.games()[k].name().ptr())) --rows;
		}
		const int32_t spot = static_cast<int32_t>(k) + MpLobby::game_spot;
		if (static_cast<int32_t>(k) == self.selected()) {
			if (self.hovered() != spot) {
				self.hovered() = spot;
				sound = ::civ3::source_literals::str_mouseoverdoubleclick.ptr();
				tip(self.games()[k]);
				self.tip_shown() = self.hovered();
			}
		} else if (!empty(self.games()[k].name().ptr())) {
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
		civ3::engine::tooltip_hide();
	}
	if (self.hovered() != -1 && civ3::engine::feedback_on())
		civ3::engine::feedback_play(gaddr<const char>(sound));
	self.as<::civ3::Window>().refresh();
}

} // namespace civ3::ui


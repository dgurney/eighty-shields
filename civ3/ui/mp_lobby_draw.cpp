// The lobby's drawing and its pointer's moves (civ3/include/civ3/ui/mp_lobby.h).

#include "civ3/ui/mp_lobby.h"

#include <array>
#include <cstring>

#include "civ3/crt/format.h"
#include "civ3/game/labels.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_tinted);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_in);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_draw_wrapped_at);
CIV3_HAND_WRITTEN(text_spread);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(tooltip_hide);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(window_show_tip);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer,
	                 {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

uint32_t length(const rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(std::strlen(ptr(c, text))); }

void append(rc::Cpu& c, uint32_t to, uint32_t text) { copy_str(c, to + length(c, to), text); }

bool empty(const rc::Cpu& c, uint32_t text) { return rc::rd8(c.mem, text) == 0; }

// The game's temporary string emptied and a label appended to it.
uint32_t set_temp(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	rc::wr8(c.mem, globals::temp_str, 0);
	append(c, globals::temp_str, label(c, depth, offset));
	return globals::temp_str;
}

// The colours by the display's format, which jgl's IsRGB565 says is never
// 565 (civ3/engine/pcx.h, jgl_object): RGB555's of the originals' pairs.
constexpr uint32_t black = 0x80000000, hover = 0x80005960, plain = 0x80007ff9, chat_colour = 0x80007fd9,
                   games_colour = 0x80007fff;

void style(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t colour) {
	method_at(c, depth, civ3_surface_set_style0, surface, {colour, u32(-1), 2, 2});
}

void font(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t size) {
	method_at(c, depth, civ3_surface_set_font, surface, {call_at(c, depth, civ3_font_get, {size, 0, 0}), 0, 0, 0});
}

int32_t width(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t text) {
	return static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {text}));
}

int32_t line_height(rc::Cpu& c, uint32_t depth, uint32_t surface) {
	return static_cast<int32_t>(method_at(c, depth, civ3_surface_line_height, surface));
}

// The text cut a character at a time to `most` pixels, with "..." after it
// (its width asked once before and again after each cut).
void fit_with_dots(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t text, int32_t most) {
	if (width(c, depth, surface, text) <= most) return;
	int32_t room = most - width(c, depth, surface, globals::str_ellipsis);
	while (width(c, depth, surface, text) > room) {
		const uint32_t last = text + length(c, text) - 1;
		rc::wr8(c.mem, last, 0);
		room = most - width(c, depth, surface, globals::str_ellipsis);
	}
	append(c, text, globals::str_ellipsis);
}

// The headings' labels by their column, and the buttons' by their spot.
constexpr std::array<uint32_t, 6> headings = {0x11c, 0x120, 0x124, 0x128, 0x12c, 0x130};

} // namespace

void mp_lobby_draw(rc::Cpu& c, MpLobby self) {
	call_method(c, civ3_sprite_draw, self.background().addr, {self.addr + Form::surface_at, 0, 0, 0});
	direct<mp_lobby_draw_texts>(c, self);
	direct<mp_lobby_draw_games>(c, self);
	direct<mp_lobby_draw_chat>(c, self);
}

void mp_lobby_draw_texts(rc::Cpu& c, MpLobby self) {
	// A heading's place, two pixels up, is made in the frame, where the
	// original has it, as its address is passed on; the calls go below it.
	constexpr uint32_t depth = 0x24;
	const UiRect heading(c, c.esp - 0x10);
	const uint32_t surface = self.addr + Form::surface_at;
	const uint32_t temp = globals::temp_str;
	style(c, depth, surface, black);
	font(c, depth, surface, 0x18);
	// "MULTIPLAYER", spread out and centred across the top.
	set_temp(c, depth, 0x118);
	call_at(c, depth, civ3_text_spread, {temp, 0x104, 0x20, 2});
	method_at(c, depth, civ3_surface_draw_text_centered, surface, {temp, 0, 0x19, 0x400, length(c, temp)});
	// GameSpy's password's box, of its Location's, and its spot.
	if (self.location() == 1) {
		font(c, depth, surface, 0xe);
		const uint32_t box = self.hovered() == MpLobby::password_spot ? globals::check_box_sprites + Sprite::size
		                     : self.password()                       ? globals::check_box_sprites + 2 * Sprite::size
		                                                             : globals::check_box_sprites;
		method_at(c, depth, civ3_sprite_draw, box, {surface, 0x1a, 0x48, 0});
		set_temp(c, depth, 0x9c);
		method_at(c, depth, civ3_surface_draw_text, surface, {temp, 0x2c, 0x4a, length(c, temp)});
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
		method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {temp, heading.addr, length(c, temp)});
		if (self.sort_column() == column)
			method_at(c, depth, civ3_sprite_draw, (self.ascending() ? self.arrow_ascending() : self.arrow_descending()).addr,
			          {surface, u32((spot.right() + spot.left()) / 2 - 0xf), 0x6a, 0});
	}
	font(c, depth, surface, 0x10);
	// The nick, cut to its spot.
	style(c, depth, surface, self.hovered() == MpLobby::nick_spot ? hover : black);
	copy_str(c, temp, self.nick().addr);
	fit_with_dots(c, depth, surface, temp, 0xb4);
	method_at(c, depth, civ3_surface_draw_text_in_rect, surface,
	          {temp, self.spots()[MpLobby::nick_spot].addr, length(c, temp)});
	// The buttons' labels: Host, Join, Refresh (Cancel Refresh while
	// GameSpy's rooms are listed), Location and its value, and Filters.
	const std::array<uint32_t, 6> buttons = {0x134, 0x138, self.refreshing() ? 0xd4u : 0x13cu, 0x140,
	                                          self.location() == 0 ? 0x114u : 0x144u, 0x148};
	for (uint32_t k = 0; k < buttons.size(); ++k) {
		style(c, depth, surface, self.hovered() == static_cast<int32_t>(k) ? hover : plain);
		set_temp(c, depth, buttons[k]);
		method_at(c, depth, civ3_surface_draw_text_in_rect, surface, {temp, self.spots()[k].addr, length(c, temp)});
	}
	style(c, depth, surface, black);
	// "PING: " and the ping's filter.
	set_temp(c, depth, 0x130);
	append(c, temp, globals::str_colon_space);
	const int32_t ping = self.ping_filter();
	append(c, temp, label(c, depth, ping == 0 ? 0xe8 : ping == 1 ? 0xec : 0xf0));
	method_at(c, depth, civ3_surface_draw_text, surface, {temp, 0x19, 0x156, length(c, temp)});
	font(c, depth, surface, 0xe);
	// The filters on, the players', the state's (joined by "," alone, as the
	// original's), the turns' and the rules', in that order.
	rc::wr8(c.mem, temp, 0);
	bool first = true;
	const auto add = [&](bool on, uint32_t separator, uint32_t text) {
		if (!on) return;
		if (!first) append(c, temp, separator);
		append(c, temp, label(c, depth, text));
		first = false;
	};
	const uint32_t players = self.player_filters(), states = self.state_filters(), types = self.type_filters(),
	               rules = self.rules_filters();
	add(players & 1, globals::str_comma_space, 0xf4);
	add(players & 2, globals::str_comma_space, 0xf8);
	add(states & 1, globals::str_comma, 0x18c);
	add(states & 2, globals::str_comma, 0xe0);
	add(states & 4, globals::str_comma, 0xe4);
	add(types & 1, globals::str_comma_space, 0xfc);
	add(types & 2, globals::str_comma_space, 0x100);
	add(types & 4, globals::str_comma_space, 0x1ec);
	add(rules & 0x10, globals::str_comma_space, 0x1b4);
	add(rules & 2, globals::str_comma_space, 0x1a8);
	add(rules & 4, globals::str_comma_space, 0x1ac);
	add(rules & 8, globals::str_comma_space, 0x1b0);
	add(rules & 0x20, globals::str_comma_space, 0x1b8);
	add(rules & 1, globals::str_comma_space, 0x194);
	add(rules & 0x40, globals::str_comma_space, 0x19c);
	method_at(c, depth, civ3_surface_draw_wrapped_at, surface, {temp, 0x19, 0x177, 0xb4});
}

void mp_lobby_draw_chat(rc::Cpu& c, MpLobby self) {
	// The clip kept and the chat's box set as the clip, in the frame where
	// the original has them, as their addresses are passed on; the calls
	// go below them.
	constexpr uint32_t depth = 0x34;
	const uint32_t kept = c.esp - 0x10;
	const UiRect box(c, c.esp - 0x20);
	const uint32_t surface = self.addr + Form::surface_at;
	if (const uint32_t jgl = Surface(c, surface).jgl_surface()) virtual_at(c, depth, jgl, jgl_surface::get_clip, {kept});
	virtual_at(c, depth, self.chat_text().addr, Window::refresh_slot);
	const uint32_t f2 = call_at(c, depth, civ3_font_get, {0x10, 2, 0});
	const uint32_t f1 = call_at(c, depth, civ3_font_get, {0x10, 1, 0});
	const uint32_t f0 = call_at(c, depth, civ3_font_get, {0x10, 0, 0});
	method_at(c, depth, civ3_surface_set_font, surface, {f0, f1, f2, 0});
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
	method_at(c, depth, civ3_surface_set_clip, surface, {box.addr});
	const auto restore = [&] { method_at(c, depth, civ3_surface_set_clip, surface, {kept}); };
	Field<int32_t> lines = self.chat_lines()[u32(line)];
	if (lines == -1) {
		const int32_t bottom = static_cast<int32_t>(method_at(
		    c, depth, civ3_surface_draw_wrapped_at, surface,
		    {self.chat()[u32(line)].addr, 0x2a, u32(0x2c0 - line_height(c, depth, surface)), 0x3aa}));
		if (bottom > 0x2c0) {
			const int32_t lh = line_height(c, depth, surface);
			lines = (lh - 0x2c0 + bottom) / line_height(c, depth, surface);
			self.chat_overflowed() = 1;
			restore();
			return;
		}
		lines = 1;
	} else {
		method_at(c, depth, civ3_surface_draw_wrapped_at, surface,
		          {self.chat()[u32(line)].addr, 0x2a, u32(0x2c0 - line_height(c, depth, surface) * lines), 0x3aa});
	}
	int32_t y = 0x2c0 - line_height(c, depth, surface) * self.chat_lines()[u32(line)];
	if (y > 0x266) {
		for (;;) {
			line = line - 1 == -1 ? 0xff : line - 1;
			const int32_t n = self.chat_lines()[u32(line)];
			if (n == -1) break;
			method_at(c, depth, civ3_surface_draw_wrapped_at, surface,
			          {self.chat()[u32(line)].addr, 0x2a, u32(y - line_height(c, depth, surface) * n), 0x3aa});
			y -= line_height(c, depth, surface) * self.chat_lines()[u32(line)];
			if (y < 0x267) break;
		}
	}
	restore();
}

void mp_lobby_draw_games(rc::Cpu& c, MpLobby self) {
	const uint32_t surface = self.addr + Form::surface_at;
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
		call_virtual(c, bar.addr, Window::open_slot, {0});
		return;
	}
	call_virtual(c, bar.addr, Window::close_slot);
}

void mp_lobby_draw_game(rc::Cpu& c, MpLobby self, int32_t game, int32_t row, int32_t shown) {
	const uint32_t surface = self.addr + Form::surface_at;
	const uint32_t temp = globals::temp_str;
	const MpGame g = self.games()[u32(game)];
	const int32_t y = row * MpLobby::row_height;
	// The selected game's row tinted, by its place among the games shown
	// (0x00480ff8), which the selection is not where empty slots come
	// before it: the original's.
	if (self.selected() == shown)
		call_method(c, civ3_sprite_draw_tinted, self.bar().addr, {surface, 0xe4, u32(y + 0x81), 0x3e99999a, 0, 0});
	rc::wr8(c.mem, temp, 0);
	append(c, temp, g.addr);
	// The name cut to 0xaa pixels, with "..." after it.
	if (width(c, 0, surface, temp) > 0xaa) {
		while (width(c, 0, surface, temp) > 0xaa) {
			const uint32_t last = temp + length(c, temp) - 1;
			rc::wr8(c.mem, last, 0);
		}
		append(c, temp, globals::str_ellipsis);
	}
	const auto draw = [&](int32_t x) {
		call_method(c, civ3_surface_draw_text, surface, {temp, u32(x), u32(y + 0x84), length(c, temp)});
	};
	draw(0xec);
	const auto clamp = [](int32_t v, int32_t most) { return v < 0 ? 0 : v > most ? most : v; };
	set_temp(c, 0, 0x1e8 + 4 * u32(clamp(g.turns(), 5)));
	draw(0x1ab);
	set_temp(c, 0, g.rules() == 0 ? 0x194 : 0x198 + 4 * u32(clamp(g.rules(), 10)));
	draw(0x241);
	set_temp(c, 0, 0x14c + 4 * u32(clamp(g.state(), 4)));
	draw(0x2d0);
	rc::wr8(c.mem, temp, 0);
	crt::format(c, temp, globals::str_players_of, g.players().get(), g.most_players().get());
	draw(0x32f);
	// The ping's box by its ping: below 200, below 400, or more
	// (0x0048136b to 0x004813c1).
	const int32_t ping = g.ping();
	const uint32_t box = ping < 200 ? 0 : ping < 400 ? 1 : 2;
	call_method(c, civ3_sprite_draw, self.small_boxes()[box].addr, {surface, 0x391, u32(y + 0x82), 0});
	rc::wr8(c.mem, temp, 0);
	crt::format(c, temp, globals::str_number, g.ping().get());
	style(c, 0, surface, black);
	call_method(c, civ3_surface_draw_text_in, surface, {temp, 0x38f, u32(y + 0x82), 0x2b, 0x10, length(c, temp)});
	style(c, 0, surface, games_colour);
}

void mp_lobby_on_mouse_move(rc::Cpu& c, MpLobby self, int32_t x, int32_t y) {
	const int32_t was = self.hovered();
	uint32_t sound = globals::str_mouseoverleft;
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
		rc::wr8(c.mem, self.tip().addr, 0);
		append(c, self.tip().addr, g.addr);
		const UiRect r = self.tip_rect();
		r.top() = y;
		r.left() = x;
		r.bottom() = y + 0xa;
		r.right() = x + 0x14;
		call_method(c, civ3_window_invalidate, self.addr, {r.addr});
		call_method(c, civ3_window_show_tip, self.addr, {self.tip().addr, r.addr});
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
				sound = globals::str_mouseoverdoubleclick;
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
		call(c, civ3_tooltip_hide);
	}
	if (self.hovered() != -1 && call(c, civ3_feedback_on)) call(c, civ3_feedback_play, {sound});
	call_virtual(c, self.addr, Window::refresh_slot);
}

} // namespace civ3::ui

CIV3_ADAPTER(mp_lobby_draw, civ3::ui::mp_lobby_draw);
CIV3_ADAPTER(mp_lobby_draw_texts, civ3::ui::mp_lobby_draw_texts);
CIV3_ADAPTER(mp_lobby_draw_chat, civ3::ui::mp_lobby_draw_chat);
CIV3_ADAPTER(mp_lobby_draw_games, civ3::ui::mp_lobby_draw_games);
CIV3_ADAPTER(mp_lobby_draw_game, civ3::ui::mp_lobby_draw_game);
CIV3_ADAPTER(mp_lobby_on_mouse_move, civ3::ui::mp_lobby_on_mouse_move);

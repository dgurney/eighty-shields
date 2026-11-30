#include "civ3/ui/front_end.h"
#include "civ3/engine/state.h"
#include "civ3/engine/startup.h"
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/window.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/files.h"
#include "civ3/guest/global.h"
#include "civ3/source_literals.h"
#include "civ3/ui/source_literals.h"
#include "civ3/text.h"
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
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

void append(char* to, const char* text) {
	cstr::append(to, cstr::view(text));
}
template <size_t N> void append(FixedString<N>& to, const char* text) { to.append(cstr::view(text)); }

bool empty(const char* text) { return text[0] == 0; }

char* set_temp(uint32_t offset) {
	civ3::temp_str()[0] = 0;
	append(civ3::temp_str(), civ3::labels::get(offset));
	return civ3::temp_str().ptr();
}

// RGB555 colors (jgl IsRGB565 is always false).
constexpr uint32_t black = 0x80000000, hover = 0x80005960, plain = 0x80007ff9, chat_colour = 0x80007fd9,
                   games_colour = 0x80007fff;

void style(Surface* surface, uint32_t colour) {
	civ3::engine::surface_set_style0(surface, colour, static_cast<uint32_t>(-1), 2, 2);
}

void font(Surface* surface, uint32_t size) {
	Surface* font_surface = surface;
	DrawingFont* main_font = civ3::ui::font_get(size, 0);
	engine::surface_set_font(font_surface, main_font, nullptr, nullptr, nullptr);
}

int32_t width(Surface* surface, const char* text) {
	return static_cast<int32_t>(civ3::engine::surface_text_width(surface, text));
}

int32_t line_height(Surface* surface) {
	return static_cast<int32_t>(civ3::engine::surface_line_height(surface));
}

void fit_with_dots(Surface* surface, char* text, int32_t most) {
	if (width(surface, text) <= most) return;
	int32_t room = most - width(surface, ::civ3::source_literals::str_ellipsis.ptr());
	while (width(surface, text) > room) {
		char* const s = text;
		s[static_cast<int32_t>(std::strlen(s)) - 1] = 0;
		room = most - width(surface, ::civ3::source_literals::str_ellipsis.ptr());
	}
	append(text, ::civ3::source_literals::str_ellipsis.ptr());
}

constexpr std::array<uint32_t, 6> headings = {0x11c, 0x120, 0x124, 0x128, 0x12c, 0x130};

} // namespace

} // namespace civ3::ui

// The lobby drawn (slot 0x58): the background, its texts, the games and
// the chat.
void civ3::MpLobby::paint() {
	MpLobby* self = this;
	civ3::engine::sprite_draw(&self->background, self, 0, 0, nullptr);
	self->draw_texts();
	self->draw_games();
	self->draw_chat();
}

void civ3::MpLobby::draw_texts() {
	MpLobby* self = this;
	UiRect heading_storage{};
	UiRect* heading = &heading_storage;
	Surface* surface = self;
	char* const temp = civ3::temp_str().ptr();
	ui::style(surface, ui::black);
	ui::font(surface, 0x18);
	// "MULTIPLAYER"
	ui::set_temp(0x118);
	civ3::engine::text_spread(temp, 0x104, 0x20, 2);
	civ3::engine::surface_draw_text_centered(surface, temp, 0, 0x19, 0x400, static_cast<int32_t>(std::strlen(temp)));
	if (self->location == 1) {
		ui::font(surface, 0xe);
		Sprite* box = self->hovered == MpLobby::password_spot ? &check_box_sprites()[1]
		                     : self->password                       ? &check_box_sprites()[2]
		                                                             : &check_box_sprites()[0];
		civ3::engine::sprite_draw(box, surface, 0x1a, 0x48, nullptr);
		ui::set_temp(0x9c);
		civ3::engine::surface_draw_text(surface, temp, 0x2c, 0x4a, static_cast<int32_t>(std::strlen(temp)));
		UiRect* spot = &self->spots[MpLobby::password_spot];
		const int32_t w = ui::width(surface, temp);
		spot->left = 0x1a;
		spot->top = 0x48;
		spot->right = w + 0x46;
		spot->bottom = 0x58;
	}
	ui::font(surface, 0x10);
	for (int32_t column = 0; column < 6; ++column) {
		const int32_t spot_k = MpLobby::sort_name + column;
		ui::style(surface, self->hovered == spot_k ? ui::hover : ui::black);
		ui::set_temp(ui::headings[column]);
		UiRect* spot = &self->spots[spot_k];
		heading->left = spot->left;
		heading->top = spot->top - 2;
		heading->right = spot->right;
		heading->bottom = spot->bottom - 2;
		civ3::engine::surface_draw_text_in_rect(surface, temp, static_cast<civ3::Clip*>(heading), static_cast<int32_t>(std::strlen(temp)));
		if (self->sort_column == column)
			civ3::engine::sprite_draw(&(self->ascending ? self->arrow_ascending : self->arrow_descending), surface, static_cast<uint32_t>((spot->right + spot->left) / 2 - 0xf), 0x6a, nullptr);
	}
	ui::font(surface, 0x10);
	ui::style(surface, self->hovered == MpLobby::nick_spot ? ui::hover : ui::black);
	civ3::temp_str().assign(self->nick.view());
	ui::fit_with_dots(surface, temp, 0xb4);
	civ3::engine::surface_draw_text_in_rect(surface, temp, &self->spots[MpLobby::nick_spot], static_cast<int32_t>(std::strlen(temp)));
	// Host, Join, Refresh/Cancel Refresh, Location, LAN/Internet, Filters.
	const std::array<uint32_t, 6> buttons = {0x134, 0x138, self->refreshing ? 0xd4u : 0x13cu, 0x140,
	                                          self->location == 0 ? 0x114u : 0x144u, 0x148};
	for (uint32_t k = 0; k < buttons.size(); ++k) {
		ui::style(surface, self->hovered == static_cast<int32_t>(k) ? ui::hover : ui::plain);
		ui::set_temp(buttons[k]);
		civ3::engine::surface_draw_text_in_rect(surface, temp, &self->spots[k], static_cast<int32_t>(std::strlen(temp)));
	}
	ui::style(surface, ui::black);
	ui::set_temp(0x130);
	ui::append(civ3::temp_str(), ::civ3::source_literals::str_colon_space.ptr());
	const int32_t ping = self->ping_filter;
	ui::append(civ3::temp_str(), civ3::labels::get(ping == 0 ? 0xe8 : ping == 1 ? 0xec : 0xf0));
	civ3::engine::surface_draw_text(surface, temp, 0x19, 0x156, static_cast<int32_t>(std::strlen(temp)));
	ui::font(surface, 0xe);
	// State filters omit the trailing space after "," to match original.
	temp[0] = 0;
	bool first = true;
	const auto add = [&](bool on, const char* separator, uint32_t text) {
		if (!on) return;
		if (!first) ui::append(civ3::temp_str(), separator);
		ui::append(civ3::temp_str(), civ3::labels::get(text));
		first = false;
	};
	const uint32_t players = self->player_filters, states = self->state_filters, types = self->type_filters,
	               rules = self->rules_filters;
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

void civ3::MpLobby::draw_chat() {
	MpLobby* self = this;
	UiRect kept_storage{};
	UiRect* kept = &kept_storage;
	UiRect box_storage{};
	UiRect* box = &box_storage;
	Surface* surface = self;
	if (engine::WindowSurface* jgl = static_cast<engine::WindowSurface*>(surface->jgl_surface)) jgl->get_clip(kept);
	static_cast<::civ3::Window*>(&self->chat_field)->refresh();
	DrawingFont* f2 = civ3::ui::font_get(0x10, 2);
	DrawingFont* f1 = civ3::ui::font_get(0x10, 1);
	DrawingFont* f0 = civ3::ui::font_get(0x10, 0);
	civ3::engine::surface_set_font(surface, f0, f1, f2, nullptr);
	ui::style(surface, ui::chat_colour);
	const auto ring = [](int32_t v) { return v % 0x100; };
	const int32_t count = ring(self->chat_last - self->chat_first + 0x100);
	int32_t line = ring(self->chat_scrolled - count + 0xff + self->chat_last);
	if (ui::empty(self->chat[line].ptr())) return;
	const int32_t lh1 = ui::line_height(surface), lh2 = ui::line_height(surface);
	box->left = 0x2a;
	box->top = lh2 * -5 + 0x2c0;
	box->right = 0x3d4;
	box->bottom = box->top + lh1 * 5;
	civ3::engine::surface_set_clip(surface, static_cast<civ3::Clip*>(box));
	const auto restore = [&] { civ3::engine::surface_set_clip(surface, static_cast<civ3::Clip*>(kept)); };
	int32_t& lines = self->chat_lines[line];
	if (lines == -1) {
		const int32_t bottom = static_cast<int32_t>(civ3::engine::surface_draw_wrapped_at(surface, self->chat[line].ptr(), 0x2a, 0x2c0 - ui::line_height(surface), 0x3aa));
		if (bottom > 0x2c0) {
			const int32_t lh = ui::line_height(surface);
			lines = (lh - 0x2c0 + bottom) / ui::line_height(surface);
			self->chat_overflowed = 1;
			restore();
			return;
		}
		lines = 1;
	} else {
		civ3::engine::surface_draw_wrapped_at(surface, self->chat[line].ptr(), 0x2a, 0x2c0 - ui::line_height(surface) * lines, 0x3aa);
	}
	int32_t y = 0x2c0 - ui::line_height(surface) * self->chat_lines[line];
	if (y > 0x266) {
		for (;;) {
			line = line - 1 == -1 ? 0xff : line - 1;
			const int32_t n = self->chat_lines[line];
			if (n == -1) break;
			civ3::engine::surface_draw_wrapped_at(surface, self->chat[line].ptr(), 0x2a, y - ui::line_height(surface) * n, 0x3aa);
			y -= ui::line_height(surface) * self->chat_lines[line];
			if (y < 0x267) break;
		}
	}
	restore();
}

void civ3::MpLobby::draw_games() {
	MpLobby* self = this;
	Surface* surface = self;
	ui::font(surface, 0xe);
	ui::style(surface, ui::games_colour);
	int32_t shown = 0, row = 0;
	for (uint32_t k = 0; k < MpLobby::games_max; ++k) {
		if (ui::empty(self->games[k].name.ptr())) continue;
		if (self->games_scrolled <= shown && shown < self->games_scrolled + MpLobby::rows) {
			self->draw_game(static_cast<int32_t>(k), row, shown);
			++row;
		}
		++shown;
	}
	self->games_count = shown;
	ScrollBar* bar = &self->games_scroll;
	if (shown > MpLobby::rows) {
		bar->set_range(0, shown - MpLobby::rows);
		bar->set_position(self->games_scrolled);
		static_cast<::civ3::Window*>(bar)->open(0);
		return;
	}
	static_cast<::civ3::Window*>(bar)->close();
}

void civ3::MpLobby::draw_game(int32_t game, int32_t row, int32_t shown) {
	MpLobby* self = this;
	Surface* surface = self;
	char* const temp = civ3::temp_str().ptr();
	MpGame* g = &self->games[game];
	const int32_t y = row * MpLobby::row_height;
	// Original compares selection against visible index, not slot index (0x00480ff8).
	if (self->selected == shown)
		civ3::engine::sprite_draw_tinted(&self->bar, surface, 0xe4, static_cast<uint32_t>(y + 0x81), 0x3e99999a, nullptr, 0);
	temp[0] = 0;
	ui::append(civ3::temp_str(), g->name.ptr());
	if (ui::width(surface, temp) > 0xaa) {
		while (ui::width(surface, temp) > 0xaa) {
			char* const s = temp;
			s[static_cast<int32_t>(std::strlen(s)) - 1] = 0;
		}
		ui::append(civ3::temp_str(), ::civ3::source_literals::str_ellipsis.ptr());
	}
	const auto draw = [&](int32_t x) {
		civ3::engine::surface_draw_text(surface, temp, static_cast<uint32_t>(x), static_cast<uint32_t>(y + 0x84), static_cast<int32_t>(std::strlen(temp)));
	};
	draw(0xec);
	const auto clamp = [](int32_t v, int32_t most) { return v < 0 ? 0 : v > most ? most : v; };
	ui::set_temp(0x1e8 + 4 * static_cast<uint32_t>(clamp(g->turns, 5)));
	draw(0x1ab);
	ui::set_temp(g->rules == 0 ? 0x194 : 0x198 + 4 * static_cast<uint32_t>(clamp(g->rules, 10)));
	draw(0x241);
	ui::set_temp(0x14c + 4 * static_cast<uint32_t>(clamp(g->state, 4)));
	draw(0x2d0);
	temp[0] = 0;
	crt::format(temp, ::source_literals::str_players_of.ptr(), g->players, g->most_players);
	draw(0x32f);
	const int32_t ping = g->ping;
	const uint32_t box = ping < 200 ? 0 : ping < 400 ? 1 : 2;
	civ3::engine::sprite_draw(&self->small_boxes[static_cast<int32_t>(box)], surface, 0x391, static_cast<uint32_t>(y + 0x82), nullptr);
	temp[0] = 0;
	crt::format(temp, ::civ3::source_literals::str_number.ptr(), g->ping);
	ui::style(surface, ui::black);
	civ3::engine::surface_draw_text_in(surface, temp, 0x38f, static_cast<uint32_t>(y + 0x82), 0x2b, 0x10, static_cast<int32_t>(std::strlen(temp)));
	ui::style(surface, ui::games_colour);
}

void civ3::MpLobby::on_mouse_move(int32_t x, int32_t y) {
	MpLobby* self = this;
	const int32_t was = self->hovered;
	const char* sound = ::civ3::source_literals::str_mouseoverleft.ptr();
	const auto in = [&](uint32_t k) {
		UiRect* r = &self->spots[static_cast<int32_t>(k)];
		return x >= r->left && x <= r->right && y <= r->bottom && y >= r->top;
	};
	// Hit-test order; hovering location_label clears hover.
	static constexpr std::array<int32_t, 14> order = {0, 1, 2, 3, 4, 5, 12, 6, 7, 8, 9, 10, 11, 13};
	int32_t found = -2;
	for (const int32_t k : order)
		if (in(static_cast<uint32_t>(k))) {
			found = k == MpLobby::location_label ? -1 : k;
			break;
		}
	const auto tip = [&](MpGame* g) {
		if (self->tip_shown == self->hovered) return;
		self->tip[0] = 0;
		ui::append(self->tip.ptr(), g->name.ptr());
		UiRect* r = &self->tip_rect;
		r->top = y;
		r->left = x;
		r->bottom = y + 0xa;
		r->right = x + 0x14;
		civ3::engine::window_invalidate(static_cast<civ3::Window*>(self), r);
		civ3::engine::window_show_tip(static_cast<civ3::Window*>(self), self->tip.ptr(), r);
	};
	if (found != -2) {
		self->hovered = found;
	} else if (x > 0xec && x < 0x3c2 && y > 0x84 && y < 0x232) {
		int32_t rows = (y - MpLobby::rows_top) / MpLobby::row_height + self->games_scrolled;
		uint32_t k = 0;
		for (; k < MpLobby::games_max - 1; ++k) {
			if (rows <= 0) break;
			if (!ui::empty(self->games[static_cast<int32_t>(k)].name.ptr())) --rows;
		}
		const int32_t spot = static_cast<int32_t>(k) + MpLobby::game_spot;
		if (static_cast<int32_t>(k) == self->selected) {
			if (self->hovered != spot) {
				self->hovered = spot;
				sound = ::civ3::source_literals::str_mouseoverdoubleclick.ptr();
				tip(&self->games[static_cast<int32_t>(k)]);
				self->tip_shown = self->hovered;
			}
		} else if (!ui::empty(self->games[static_cast<int32_t>(k)].name.ptr())) {
			self->hovered = spot;
			tip(&self->games[static_cast<int32_t>(k)]);
			self->tip_shown = self->hovered;
		} else {
			self->hovered = -1;
		}
	} else {
		self->hovered = -1;
	}
	if (self->hovered == was) return;
	if (self->hovered < MpLobby::game_spot) {
		self->tip_shown = -1;
		civ3::engine::tooltip_hide();
	}
	if (self->hovered != -1 && civ3::engine::feedback_on())
		civ3::engine::feedback_play(static_cast<const char*>(sound));
	static_cast<::civ3::Window*>(self)->refresh();
}


// What the diplomacy screen's drawing shares: the game's shared text buffer
// (temp_str), the surface's styles and the two parties.
#pragma once

#include <charconv>
#include <cstring>

#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"

CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_right);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);

namespace civ3::ui::diplomacy_screen {

inline constexpr uint32_t temp = globals::temp_str;

inline uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
inline uint32_t surface_of(DiplomacyForm self) { return self.addr + Form::surface_at; }

inline int32_t me(rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); }
inline bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(call(c, civ3_is_multiplayer)) != 0; }
// Whether the other party is played by a person.
inline bool with_person(rc::Cpu& c, DiplomacyForm self) {
	return (the_game(c).human_players() & (1u << (player(c, u32(self.other())).id() & 31))) != 0;
}
// The deals in force that `p` keeps with `other`: the first node of its list.
inline TripleNode deals(rc::Cpu& c, int32_t p, int32_t other) {
	return TripleNode(c.mem, player(c, u32(p)).lists()[u32(other)].head().get());
}

// The text buffer.
inline uint32_t length(rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(std::strlen(ptr(c, text))); }
inline void append(rc::Cpu& c, uint32_t to, uint32_t text) { copy_str(c, to + length(c, to), text); }
inline void append_number(rc::Cpu& c, uint32_t to, int32_t v) {
	char digits[12];
	*std::to_chars(digits, digits + 11, v).ptr = 0;
	std::strcat(ptr(c, to), digits);
}
inline void set_text(rc::Cpu& c, uint32_t text) {
	rc::wr8(c.mem, temp, 0);
	append(c, temp, text);
}
inline uint32_t label(rc::Cpu& c, uint32_t offset) {
	return call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer,
	                   {rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset)});
}

// jgl's slot 0xb4 says whether the screen is 565 (1), which the colours
// depend on; the original asks even for those that don't.
inline bool rgb565(rc::Cpu& c) { return call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4) == 1; }
// An opaque pixel of three bytes' colour.
inline uint32_t pixel(rc::Cpu& c, uint32_t r, uint32_t g, uint32_t b) {
	return rgb565(c) ? ((r >> 3 | 0xfff00000u) << 6 | g >> 2) << 5 | b >> 3 : ((r >> 3 | 0xffe00000u) << 5 | g >> 3) << 5 | b >> 3;
}
inline void style(rc::Cpu& c, uint32_t surface, uint32_t color) {
	call_method(c, civ3_surface_set_style0, surface, {color, ~0u, 2, 2});
}
inline void style_black(rc::Cpu& c, uint32_t surface) {
	rgb565(c);
	style(c, surface, 0x80000000u);
}
inline void style_blue(rc::Cpu& c, uint32_t surface) {
	rgb565(c);
	style(c, surface, 0x8000001fu);
}
inline void style_red(rc::Cpu& c, uint32_t surface) { style(c, surface, rgb565(c) ? 0x8000f800u : 0x80007c00u); }
inline void style_grey(rc::Cpu& c, uint32_t surface) { style(c, surface, rgb565(c) ? 0x80008410u : 0x80004210u); }

// The screen's font of size 0xe, plain (0) or of the style 2.
inline void set_font(rc::Cpu& c, uint32_t surface, uint32_t font_style) {
	call_method(c, civ3_surface_set_font, surface, {call(c, civ3_font_get, {0xe, font_style, 0}), 0, 0, 0});
}
inline int32_t line_height(rc::Cpu& c, uint32_t surface) {
	return static_cast<int32_t>(call_method(c, civ3_surface_line_height, surface));
}
// The original's `idiv`, which traps on a zero divisor and on a quotient
// that does not fit.
inline int32_t divide(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (b == -1 && a == INT32_MIN)) divide_error(c, fn);
	return a / b;
}

// temp_str drawn from x, centred in a width from x, or ending at x.
inline void draw_text(rc::Cpu& c, uint32_t surface, int32_t x, int32_t y) {
	call_method(c, civ3_surface_draw_text, surface, {temp, u32(x), u32(y), length(c, temp)});
}
inline void draw_text_centered(rc::Cpu& c, uint32_t surface, int32_t x, int32_t y, int32_t width) {
	call_method(c, civ3_surface_draw_text_centered, surface, {temp, u32(x), u32(y), u32(width), length(c, temp)});
}
inline void draw_text_right(rc::Cpu& c, uint32_t surface, int32_t x, int32_t y) {
	call_method(c, civ3_surface_draw_text_right, surface, {temp, u32(x), u32(y), length(c, temp)});
}

// The room of the screen's wrapped texts, 0x8a lower while it shows the
// table.
inline int32_t table_shift(DiplomacyForm self) { return self.mode() == 2 || self.mode() == 3 ? 0x8a : 0; }
// The rows that the player's choices have: nine, by four of the surface's
// line heights, as the original computes it each time.
inline int32_t choice_rows(rc::Cpu& c, DiplomacyForm self, const char* fn) {
	const uint32_t surface = surface_of(self);
	const uint32_t shift = u32(table_shift(self));
	uint32_t room = u32(line_height(c, surface)) * 3;
	room -= u32(line_height(c, surface));
	room += u32(line_height(c, surface));
	room = room * 3 - shift + shift;
	return divide(c, static_cast<int32_t>(room), line_height(c, surface), fn);
}

} // namespace civ3::ui::diplomacy_screen

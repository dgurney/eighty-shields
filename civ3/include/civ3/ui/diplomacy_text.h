// What the diplomacy screen's drawing shares: the game's shared text buffer
// (temp_str), the surface's styles and the two parties.
#pragma once

#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/files.h"
#include "civ3/guest/bytes.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/main_screen.h"
#include <charconv>
#include <cstring>

#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/diplomacy_form.h"

namespace civ3::ui::diplomacy_screen {

inline uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
inline Surface surface_of(DiplomacyForm self) { return self.form().surface(); }

inline int32_t me() { return civ3::the_main_screen().screen_player().get(); }
inline bool multiplayer() { return static_cast<uint8_t>(net::is_multiplayer()) != 0; }
// Whether the other party is played by a person.
inline bool with_person(DiplomacyForm self) {
	return (the_game().human_players() & (1u << (player(u32(self.other())).id() & 31))) != 0;
}
// The deals in force that `p` keeps with `other`: the first node of its list.
inline TripleNode deals(int32_t p, int32_t other) {
	return TripleNode(player(u32(p)).lists()[u32(other)].head().get());
}

// The text buffer.
inline uint32_t length(gaddr<char> text) { return static_cast<uint32_t>(Bytes(text).str().size()); }
inline void append(gaddr<char> to, gaddr<const char> text) { Bytes(to).strcat(Bytes(text)); }
inline void append_number(gaddr<char> to, int32_t v) {
	char digits[12];
	*std::to_chars(digits, digits + 11, v).ptr = 0;
	Bytes(to).strcat(digits);
}
inline void set_text(gaddr<char> text) {
	civ3::temp_str().bytes()[0] = 0;
	append(civ3::temp_str().ptr(), text);
}
inline gaddr<char> label(uint32_t offset) {
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), civ3::text_labels()[offset / sizeof(uint32_t)].get());
}

// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
// for each, even for those of both formats, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).
// An opaque pixel of three bytes' colour.
inline uint32_t pixel(uint32_t r, uint32_t g, uint32_t b) { return ((r >> 3 | 0xffe00000u) << 5 | g >> 3) << 5 | b >> 3; }
inline void style(Surface surface, uint32_t color) {
	civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2);
}
inline void style_black(Surface surface) { style(surface, 0x80000000u); }
inline void style_blue(Surface surface) { style(surface, 0x8000001fu); }
inline void style_red(Surface surface) { style(surface, 0x80007c00u); }
inline void style_grey(Surface surface) { style(surface, 0x80004210u); }

// The screen's font of size 0xe, plain (0) or of the style 2.
inline void set_font(Surface surface, uint32_t font_style) {
	civ3::engine::surface_set_font(surface, font_get(0xe, font_style), civ3::DrawingFont(0), civ3::DrawingFont(0), civ3::DrawingFont(0));
}
inline int32_t line_height(Surface surface) {
	return static_cast<int32_t>(civ3::engine::surface_line_height(surface));
}
// The original's `idiv`, which traps on a zero divisor and on a quotient
// that does not fit.
inline int32_t divide(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (b == -1 && a == INT32_MIN)) divide_error(fn);
	return a / b;
}

// temp_str drawn from x, centred in a width from x, or ending at x.
inline void draw_text(Surface surface, int32_t x, int32_t y) {
	civ3::engine::surface_draw_text(surface, civ3::temp_str().ptr(), u32(x), u32(y), static_cast<int32_t>(length(civ3::temp_str().ptr())));
}
inline void draw_text_centered(Surface surface, int32_t x, int32_t y, int32_t width) {
	civ3::engine::surface_draw_text_centered(surface, civ3::temp_str().ptr(), u32(x), u32(y), u32(width), static_cast<int32_t>(length(civ3::temp_str().ptr())));
}
inline void draw_text_right(Surface surface, int32_t x, int32_t y) {
	civ3::engine::surface_draw_text_right(surface, civ3::temp_str().ptr(), u32(x), u32(y), static_cast<int32_t>(length(civ3::temp_str().ptr())));
}

// The room of the screen's wrapped texts, 0x8a lower while it shows the
// table.
inline int32_t table_shift(DiplomacyForm self) { return self.mode() == 2 || self.mode() == 3 ? 0x8a : 0; }
// The rows that the player's choices have: nine, by four of the surface's
// line heights, as the original computes it each time.
inline int32_t choice_rows(DiplomacyForm self, const char* fn) {
	const Surface surface = surface_of(self);
	const uint32_t shift = u32(table_shift(self));
	uint32_t room = u32(line_height(surface)) * 3;
	room -= u32(line_height(surface));
	room += u32(line_height(surface));
	room = room * 3 - shift + shift;
	return divide(static_cast<int32_t>(room), line_height(surface), fn);
}

} // namespace civ3::ui::diplomacy_screen

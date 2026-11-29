// What the diplomacy screen's drawing shares: the game's shared text buffer
// (temp_str), the surface's styles and the two parties.
#pragma once

#include "civ3/ui/ui_styles.h"
#include "civ3/engine/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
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
#include "civ3/game/state.h"

namespace civ3::ui::diplomacy_screen {

inline Surface surface_of(DiplomacyForm self) { return self.form().surface(); }

// Whether the other party is played by a person.
inline bool with_person(DiplomacyForm self) {
	return (the_game().human_players() & (1u << (player(self.other()).id() & 31))) != 0;
}
// The deals in force that `p` keeps with `other`: the first node of its list.
inline TripleNode deals(int32_t p, int32_t other) {
	return TripleNode(player(p).lists()[other].head().get());
}

// The text buffer.
inline void append_number(gaddr<char> to, int32_t v) {
	char digits[12];
	*std::to_chars(digits, digits + 11, v).ptr = 0;
	Bytes(to).strcat(digits);
}
inline void set_text(gaddr<char> text) {
	civ3::temp_str().bytes()[0] = 0;
	civ3::Bytes(civ3::temp_str().ptr()).strcat(civ3::Bytes(text));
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

// temp_str drawn from x, centred in a width from x, or ending at x.
inline void draw_text(Surface surface, int32_t x, int32_t y) {
	civ3::engine::surface_draw_text(surface, civ3::temp_str().ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<int32_t>(civ3::Bytes(civ3::temp_str().ptr()).length()));
}
inline void draw_text_centered(Surface surface, int32_t x, int32_t y, int32_t width) {
	civ3::engine::surface_draw_text_centered(surface, civ3::temp_str().ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width), static_cast<int32_t>(civ3::Bytes(civ3::temp_str().ptr()).length()));
}
inline void draw_text_right(Surface surface, int32_t x, int32_t y) {
	civ3::engine::surface_draw_text_right(surface, civ3::temp_str().ptr(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<int32_t>(civ3::Bytes(civ3::temp_str().ptr()).length()));
}

// The room of the screen's wrapped texts, 0x8a lower while it shows the
// table.
inline int32_t table_shift(DiplomacyForm self) { return self.mode() == 2 || self.mode() == 3 ? 0x8a : 0; }
// The rows that the player's choices have: nine, by four of the surface's
// line heights, as the original computes it each time.
inline int32_t choice_rows(DiplomacyForm self, const char* fn) {
	const Surface surface = surface_of(self);
	const uint32_t shift = static_cast<uint32_t>(table_shift(self));
	uint32_t room = static_cast<uint32_t>(line_height(surface)) * 3;
	room -= static_cast<uint32_t>(line_height(surface));
	room += static_cast<uint32_t>(line_height(surface));
	room = room * 3 - shift + shift;
	return civ3::checked_div(static_cast<int32_t>(room), line_height(surface), fn);
}

} // namespace civ3::ui::diplomacy_screen

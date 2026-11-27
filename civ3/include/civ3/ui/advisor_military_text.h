// What the military advisor's drawing shares: the game's shared text buffer
// (temp_str), the surface's styles and the units' pictures.
#pragma once

#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/game/unit.h"
#include "civ3/net/multiplayer.h"
#include "civ3/engine/files.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/guest/bytes.h"
#include "civ3/source_literals.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/interface_art.h"

#include <charconv>

namespace civ3::ui::military {

inline uint32_t text_length(gaddr<const char> text) { return static_cast<uint32_t>(Bytes(text).str().size()); }
inline void text_clear() { temp_str().bytes()[0] = 0; }
inline void text_add(gaddr<const char> s) { civ3::bytes_of(temp_str()).strcat(Bytes(s)); }
inline void text_add_number(int32_t v) {
	char digits[12];
	*std::to_chars(digits, digits + 11, v).ptr = 0;
	civ3::bytes_of(temp_str()).strcat(digits);
}

// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
// for each, even for black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
inline void set_style(Surface surface, uint32_t color) {
	civ3::engine::surface_set_style0(surface, color, ~0u, 2, 2);
}
inline void style_black(Surface surface) { set_style(surface, 0x80000000u); }
inline void style_gold(Surface surface) { set_style(surface, 0x800014d2u); }
inline void style_green(Surface surface) { set_style(surface, 0x80000de5u); }
inline void style_red(Surface surface) { set_style(surface, 0x80007464u); }
inline void style_chosen(Surface surface) { set_style(surface, 0x800001d7u); }
inline void style_lit(Surface surface) { set_style(surface, 0x80005960u); }

inline DrawingFont get_font(uint32_t size) { return civ3::ui::font_get(size, 0); }

// temp_str drawn with `font`.
inline void draw_text_at(Surface surface, DrawingFont font, uint32_t x, uint32_t y) {
	civ3::engine::surface_draw_text_at(surface, font, civ3::temp_str().ptr(), x, y, static_cast<int32_t>(text_length(civ3::temp_str().ptr())));
}
inline void draw_text_rect(Surface surface, DrawingFont font, UiRect rect) {
	civ3::engine::surface_draw_text_rect_with_font(surface, font, civ3::temp_str().ptr(), rect.as<Clip>(), static_cast<int32_t>(text_length(civ3::temp_str().ptr())));
}

// temp_str cut, with "...", until the surface's font draws it in 60 pixels.
inline void fit_text(Surface surface) {
	const auto width = [&] { return static_cast<int32_t>(civ3::engine::surface_text_width(surface, civ3::temp_str().ptr())); };
	if (width() <= 0x3c) return;
	gaddr<char> end = civ3::temp_str().ptr() + text_length(civ3::temp_str().ptr());
	do {
		Bytes(end).at<uint8_t>(0) = 0;
		end -= 1;
	} while (width() > 0x3c);
	civ3::bytes_of(temp_str()).strcat(source_literals::str_ellipsis.get());
}

inline int32_t me() { return civ3::the_main_screen().screen_player().get(); }

// A debug bit as the game's inline test reads it: a network game clears
// bits 2 and 3 first.
inline bool debug_bit(uint32_t bit) {
	Game game = the_game();
	if (civ3::net::is_multiplayer()) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & bit) == bit;
}

inline Sprite unit_icon(int32_t type, int32_t owner) {
	const int32_t index = civ3::units::icon_index(type, owner, 0);
	return the_unit_icons()[static_cast<uint32_t>(index)];
}

// A unit's picture given its owner's colours: the scheme's palette read into
// `palette` (0x100 bytes of the frame) and set on the sprite's surface.
inline void give_owner_palette(int32_t owner, Sprite sprite, gaddr<uint8_t> palette) {
	recolour_icon(player_palette(player(owner).colour()), sprite, palette);
}

} // namespace civ3::ui::military

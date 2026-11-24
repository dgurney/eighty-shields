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

inline uint32_t text_length(rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(Bytes(c, text).str().size()); }
inline void text_clear(rc::Cpu& c) { temp_str(c).bytes()[0] = 0; }
inline void text_add(rc::Cpu& c, uint32_t s) { Bytes(c, temp_str(c).addr).strcat(Bytes(c, s)); }
inline void text_add_number(rc::Cpu& c, int32_t v) {
	char digits[12];
	*std::to_chars(digits, digits + 11, v).ptr = 0;
	Bytes(c, temp_str(c).addr).strcat(digits);
}

// The colours are RGB555's: the original asks jgl's IsRGB565 (slot 0xb4)
// for each, even for black, which answers 0 (jgl/include/jgl/surface.h,
// SurfaceFormat).
inline void set_style(rc::Cpu& c, uint32_t depth, Surface surface, uint32_t color) {
	civ3::direct_at<civ3::engine::surface_set_style0>(c, depth, surface, color, ~0u, 2, 2);
}
inline void style_black(rc::Cpu& c, uint32_t depth, Surface surface) { set_style(c, depth, surface, 0x80000000u); }
inline void style_gold(rc::Cpu& c, uint32_t depth, Surface surface) { set_style(c, depth, surface, 0x800014d2u); }
inline void style_green(rc::Cpu& c, uint32_t depth, Surface surface) { set_style(c, depth, surface, 0x80000de5u); }
inline void style_red(rc::Cpu& c, uint32_t depth, Surface surface) { set_style(c, depth, surface, 0x80007464u); }
inline void style_chosen(rc::Cpu& c, uint32_t depth, Surface surface) { set_style(c, depth, surface, 0x800001d7u); }
inline void style_lit(rc::Cpu& c, uint32_t depth, Surface surface) { set_style(c, depth, surface, 0x80005960u); }

inline uint32_t get_font(rc::Cpu& c, uint32_t depth, uint32_t size) { return civ3::ui::font_get_at(c, depth, size, 0, 0).addr; }

// temp_str drawn with `font`.
inline void draw_text_at(rc::Cpu& c, uint32_t depth, Surface surface, uint32_t font, uint32_t x, uint32_t y) {
	civ3::direct_at<civ3::engine::surface_draw_text_at>(c, depth, surface,
		civ3::DrawingFont(c, font), civ3::temp_str(c).addr, x, y,
		static_cast<int32_t>(text_length(c, civ3::temp_str(c).addr)));
}
inline void draw_text_rect(rc::Cpu& c, uint32_t depth, Surface surface, uint32_t font, uint32_t rect) {
	civ3::direct_at<civ3::engine::surface_draw_text_rect_with_font>(c, depth, surface,
		civ3::DrawingFont(c, font), civ3::temp_str(c).addr, civ3::Clip(c, rect),
		static_cast<int32_t>(text_length(c, civ3::temp_str(c).addr)));
}

// temp_str cut, with "...", until the surface's font draws it in 60 pixels.
inline void fit_text(rc::Cpu& c, uint32_t depth, Surface surface) {
	const auto width = [&] { return static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
		surface, civ3::temp_str(c).addr)); };
	if (width() <= 0x3c) return;
	uint32_t end = civ3::temp_str(c).addr + text_length(c, civ3::temp_str(c).addr);
	do {
		Bytes(c, end--).at<uint8_t>(0) = 0;
	} while (width() > 0x3c);
	Bytes(c, temp_str(c).addr).strcat(source_literals::str_ellipsis.get());
}

inline int32_t me(rc::Cpu& c) { return civ3::the_main_screen(c).screen_player().get(); }

// A debug bit as the game's inline test reads it: a network game clears
// bits 2 and 3 first.
inline bool debug_bit(rc::Cpu& c, uint32_t depth, uint32_t bit) {
	Game game = the_game(c);
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & bit) == bit;
}


inline uint32_t unit_icon(rc::Cpu& c, uint32_t depth, int32_t type, int32_t owner) {
	const int32_t index = civ3::direct_at<civ3::units::icon_index>(c, depth, type, owner, 0);
	return the_unit_icons(c)[static_cast<uint32_t>(index)].addr;
}

// A unit's picture given its owner's colours: the scheme's palette read into
// `palette` (0x100 bytes of the frame) and set on the sprite's surface.
inline void give_owner_palette(rc::Cpu& c, uint32_t depth, int32_t owner, uint32_t sprite, uint32_t palette) {
	recolour_icon(c, depth, player_palette(c, player(c, owner).colour()), Sprite(c, sprite), palette);
}

} // namespace civ3::ui::military

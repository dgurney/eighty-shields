// What the military advisor's drawing shares: the game's shared text buffer
// (temp_str), the surface's styles and the units' pictures.
#pragma once

#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/override.h"

#include <charconv>
#include <cstring>

CIV3_RECOMPILED(font_get);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(unit_icon_index);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_draw_text_rect_with_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_text_width);

namespace civ3::ui::military {

inline constexpr uint32_t temp = globals::temp_str;

inline uint32_t text_length(rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(std::strlen(ptr(c, text))); }
inline void text_clear(rc::Cpu& c) { rc::wr8(c.mem, temp, 0); }
inline void text_add(rc::Cpu& c, uint32_t s) {
	std::memmove(ptr(c, temp + text_length(c, temp)), ptr(c, s), text_length(c, s) + 1);
}
inline void text_add_number(rc::Cpu& c, int32_t v) {
	char digits[12];
	*std::to_chars(digits, digits + 11, v).ptr = 0;
	std::strcat(ptr(c, temp), digits);
}

// jgl's slot 0xb4 says whether the screen is 565 (1), which the colours
// depend on; the original asks even for black.
inline constexpr uint32_t screen_format = 0xb4;
inline uint32_t shade(rc::Cpu& c, uint32_t depth, uint32_t rgb565, uint32_t rgb555) {
	return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), screen_format) == 1 ? rgb565 : rgb555;
}
inline void set_style(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t color) {
	method_at(c, depth, civ3_surface_set_style0, surface, {color, ~0u, 2, 2});
}
inline void style_black(rc::Cpu& c, uint32_t depth, uint32_t surface) {
	virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), screen_format);
	set_style(c, depth, surface, 0x80000000u);
}
inline void style_gold(rc::Cpu& c, uint32_t depth, uint32_t surface) { set_style(c, depth, surface, shade(c, depth, 0x80002992u, 0x800014d2u)); }
inline void style_green(rc::Cpu& c, uint32_t depth, uint32_t surface) { set_style(c, depth, surface, shade(c, depth, 0x80001bc5u, 0x80000de5u)); }
inline void style_red(rc::Cpu& c, uint32_t depth, uint32_t surface) { set_style(c, depth, surface, shade(c, depth, 0x8000e8e4u, 0x80007464u)); }
inline void style_chosen(rc::Cpu& c, uint32_t depth, uint32_t surface) { set_style(c, depth, surface, shade(c, depth, 0x80000397u, 0x800001d7u)); }
inline void style_lit(rc::Cpu& c, uint32_t depth, uint32_t surface) { set_style(c, depth, surface, shade(c, depth, 0x8000b2e0u, 0x80005960u)); }

inline uint32_t get_font(rc::Cpu& c, uint32_t depth, uint32_t size) { return call_at(c, depth, civ3_font_get, {size, 0, 0}); }

// temp_str drawn with `font`.
inline void draw_text_at(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t font, uint32_t x, uint32_t y) {
	method_at(c, depth, civ3_surface_draw_text_at, surface, {font, temp, x, y, text_length(c, temp)});
}
inline void draw_text_rect(rc::Cpu& c, uint32_t depth, uint32_t surface, uint32_t font, uint32_t rect) {
	method_at(c, depth, civ3_surface_draw_text_rect_with_font, surface, {font, temp, rect, text_length(c, temp)});
}

// temp_str cut, with "...", until the surface's font draws it in 60 pixels.
inline void fit_text(rc::Cpu& c, uint32_t depth, uint32_t surface) {
	const auto width = [&] { return static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {temp})); };
	if (width() <= 0x3c) return;
	uint32_t end = temp + text_length(c, temp);
	do {
		rc::wr8(c.mem, end--, 0);
	} while (width() > 0x3c);
	std::memcpy(ptr(c, temp + text_length(c, temp)), ptr(c, globals::str_ellipsis), 4);
}

inline int32_t me(rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); }

// A debug bit as the game's inline test reads it: a network game clears
// bits 2 and 3 first.
inline bool debug_bit(rc::Cpu& c, uint32_t depth, uint32_t bit) {
	Game game = the_game(c);
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) game.debug_bits() &= ~0x0cu;
	return (game.debug_bits() & bit) == bit;
}

// The contact bit that lets the player see another's units and cities.
inline constexpr uint32_t embassy = 0x40;

inline uint32_t unit_icon(rc::Cpu& c, uint32_t depth, int32_t type, int32_t owner) {
	return rc::rd32(c.mem, globals::unit_icons) +
	       0x2c * call_at(c, depth, civ3_unit_icon_index, {static_cast<uint32_t>(type), static_cast<uint32_t>(owner), 0});
}

// A unit's picture given its owner's colours: the scheme's palette read into
// `palette` (0x100 bytes of the frame) and set on the sprite's surface.
inline void give_owner_palette(rc::Cpu& c, uint32_t depth, int32_t owner, uint32_t sprite, uint32_t palette) {
	const uint32_t scheme = rc::rd32(c.mem, player(c, owner).addr + 0x10f8);
	if (const uint32_t from = rc::rd32(c.mem, rc::rd32(c.mem, globals::player_palettes + 4 * scheme) + 4))
		virtual_at(c, depth, from, 0x10, {palette, 0, 0x40});
	if (!sprite) return;
	if (const uint32_t surface = rc::rd32(c.mem, sprite + 4)) {
		const uint32_t to = virtual_at(c, depth, surface, 0x14);
		virtual_at(c, depth, to, 0x14, {palette, 0, 0x40});
	}
}

} // namespace civ3::ui::military

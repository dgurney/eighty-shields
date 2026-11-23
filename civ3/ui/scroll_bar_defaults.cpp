// The scroll bars' art of one size (0x0054caf0, 0x0054cb90): the arrows'
// twelve sprites (from 0x8), the thumb's (0x3c) and the track's (0x40) put
// in the defaults that a scroll bar's reset copies (scroll_bar_live_defaults,
// scroll_bar_input.cpp), and the bar's width the thumb's.

#include "civ3/guest/override.h"

namespace {

namespace globals = civ3::globals;

// Where each of the arrows' twelve sprites goes among the art's first
// twelve words, by its place in Art\Scroll.PCX's pieces.
constexpr uint32_t button_slots[12] = {3, 4, 5, 9, 10, 11, 0, 1, 2, 6, 7, 8};
constexpr uint32_t sprite_size = 0x2c, sprite_width = 0x18, arrows_at = 0x8, thumb_at = 0x3c, track_at = 0x40;

uint32_t set(rc::Cpu& c, uint32_t buttons, uint32_t thumb, uint32_t track) {
	const uint32_t width = rc::rd32(c.mem, thumb + sprite_width);
	for (uint32_t k = 0; k < 12; ++k)
		rc::wr32(c.mem, globals::scroll_bar_live_defaults + arrows_at + 4 * button_slots[k], buttons + sprite_size * k);
	rc::wr32(c.mem, globals::scroll_bar_live_defaults + thumb_at, thumb);
	rc::wr32(c.mem, globals::scroll_bar_live_defaults + track_at, track);
	rc::wr32(c.mem, globals::scroll_bar_width, width);
	return width;
}

} // namespace

CIV3_CDECL(scroll_bar_defaults_large) {
	return set(c, globals::scroll_arrow_sprites, globals::scroll_thumb_sprite, globals::scroll_track_sprite);
}
CIV3_CDECL(scroll_bar_defaults_small) {
	return set(c, globals::small_scroll_arrow_sprites, globals::small_scroll_thumb_sprite, globals::small_scroll_track_sprite);
}

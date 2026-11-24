// The scroll bars' art of one size (0x0054caf0, 0x0054cb90): the arrows'
// twelve sprites (from 0x8), the thumb's (0x3c) and the track's (0x40) put
// in the defaults that a scroll bar's reset copies (scroll_bar_live_defaults,
// scroll_bar_input.cpp), and the bar's width the thumb's.

#include "civ3/ui/scroll_bar.h"

namespace civ3::ui {
namespace {

// The destinations of the twelve pieces cut from Art/Scroll.PCX.
constexpr uint32_t button_slots[12] = {3, 4, 5, 9, 10, 11, 0, 1, 2, 6, 7, 8};

int32_t set_defaults(rc::Cpu& c, Array<Sprite, 12> buttons, Sprite thumb, Sprite track) {
	const ScrollBarLiveDefaults defaults = the_scroll_bar_live_defaults(c);
	const int32_t width = thumb.width();
	for (uint32_t k = 0; k < 12; ++k)
		defaults.arrows()[button_slots[k]] = buttons[k];
	defaults.thumb() = thumb;
	defaults.track() = track;
	scroll_bar_width(c) = width;
	return width;
}

} // namespace

int32_t scroll_bar_defaults_large(rc::Cpu& c) {
	return set_defaults(c, scroll_arrow_sprites(c), scroll_thumb_sprite(c), scroll_track_sprite(c));
}

int32_t scroll_bar_defaults_small(rc::Cpu& c) {
	return set_defaults(c, small_scroll_arrow_sprites(c), small_scroll_thumb_sprite(c), small_scroll_track_sprite(c));
}

} // namespace civ3::ui

CIV3_ADAPTER(scroll_bar_defaults_large, civ3::ui::scroll_bar_defaults_large);
CIV3_ADAPTER(scroll_bar_defaults_small, civ3::ui::scroll_bar_defaults_small);

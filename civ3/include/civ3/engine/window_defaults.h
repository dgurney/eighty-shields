// The drawing defaults copied when a Window is constructed or reset.
#pragma once

#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct WindowResourceDefaults {
	struct Sprite* background_sprite;
	struct DrawingFont* title_font;
	uint32_t title_color, frame_dark;
	CIV3_FIELDS(background_sprite, title_font, title_color, frame_dark)
};
// Original WindowResourceDefaults.title_font = 4.
// Original WindowResourceDefaults.frame_dark = 12.
// Original WindowResourceDefaults* size = 16.

struct WindowFrameDefaults {
	uint32_t background_color;
	int32_t title_height;
	int32_t title_colors[3];
	int32_t border;
	int32_t bottom_border;
	uint32_t frame_light;
	int32_t margin;
	CIV3_FIELDS(background_color, title_height, title_colors, border, bottom_border, frame_light, margin)
};
static_assert(offsetof(WindowFrameDefaults, title_height) == 4);
static_assert(offsetof(WindowFrameDefaults, title_colors) == 8);
static_assert(offsetof(WindowFrameDefaults, border) == 0x14);
static_assert(offsetof(WindowFrameDefaults, bottom_border) == 0x18);
static_assert(offsetof(WindowFrameDefaults, frame_light) == 0x1c);
static_assert(offsetof(WindowFrameDefaults, margin) == 0x20);
static_assert(sizeof(WindowFrameDefaults) == 0x24);

} // namespace civ3

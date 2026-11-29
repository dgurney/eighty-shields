// The drawing defaults copied when a Window is constructed or reset.
#pragma once

#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct WindowResourceDefaultsLayout {
	gaddr<struct Sprite> background_sprite;
	gaddr<struct DrawingFont> title_font;
	uint32_t title_color, frame_dark;
};
// Original WindowResourceDefaultsLayout.title_font = 4.
// Original WindowResourceDefaultsLayout.frame_dark = 12.
// Original WindowResourceDefaultsLayout size = 16.
struct WindowResourceDefaults : View<WindowResourceDefaults, WindowResourceDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(background_sprite, title_font, title_color, frame_dark)
};
struct WindowFrameDefaultsLayout {
	uint32_t background_color;
	int32_t title_height;
	int32_t title_colors[3];
	int32_t border;
	int32_t bottom_border;
	uint32_t frame_light;
	int32_t margin;
};
static_assert(offsetof(WindowFrameDefaultsLayout, title_height) == 4);
static_assert(offsetof(WindowFrameDefaultsLayout, title_colors) == 8);
static_assert(offsetof(WindowFrameDefaultsLayout, border) == 0x14);
static_assert(offsetof(WindowFrameDefaultsLayout, bottom_border) == 0x18);
static_assert(offsetof(WindowFrameDefaultsLayout, frame_light) == 0x1c);
static_assert(offsetof(WindowFrameDefaultsLayout, margin) == 0x20);
static_assert(sizeof(WindowFrameDefaultsLayout) == 0x24);
struct WindowFrameDefaults : View<WindowFrameDefaults, WindowFrameDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(background_color, title_height, title_colors, border, bottom_border, frame_light, margin)
};

} // namespace civ3

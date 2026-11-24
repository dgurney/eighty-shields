#pragma once

#include "civ3/ui/controls.h"

namespace civ3::engine {

// The optional three dimensions read by window_create_base (0x00603e20).
struct WindowFrameMetricsLayout {
	int32_t title_height;
	int32_t border;
	int32_t bottom_border;
};
static_assert(sizeof(WindowFrameMetricsLayout) == 0xc);

struct WindowFrameMetrics : View<WindowFrameMetrics, WindowFrameMetricsLayout> {
	using View::View;
	CIV3_FIELDS(title_height, border, bottom_border)
};

uint32_t window_create_base(rc::Cpu& c, civ3::Window window, int32_t x, int32_t y, int32_t width, int32_t height,
                            gaddr<const char> title, uint32_t flags, civ3::Window parent, civ3::Window refreshed,
                            WindowFrameMetrics frame);
uint32_t window_create(rc::Cpu& c, civ3::Form form, int32_t x, int32_t y, int32_t width, int32_t height,
                       gaddr<const char> title, uint32_t flags, civ3::Window parent, civ3::Window refreshed,
                       WindowFrameMetrics frame);

uint32_t window_set_rect(rc::Cpu& c, Form form, UiRect rect, gaddr<const char> title, uint32_t flags, Window parent,
                         Window refreshed, WindowFrameMetrics frame);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_create_base, window_create_base);
CIV3_NATIVE(thiscall, civ3::engine::window_create, window_create);
CIV3_NATIVE(thiscall, civ3::engine::window_set_rect, window_set_rect);

#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

void window_draw_frame_parts(Window, int32_t which);
void window_draw_background(Window, UiRect);
void window_draw_frame_to_screen(Window, UiRect, int32_t which);
void window_origin_to_screen(Window, gaddr<int32_t> x, gaddr<int32_t> y);

void window_draw_frame(civ3::Window w);

} // namespace civ3::engine


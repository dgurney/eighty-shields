#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

void window_draw_frame_parts(rc::Cpu& c, Window, int32_t which);
void window_draw_background(rc::Cpu& c, Window, UiRect);
void window_draw_frame_to_screen(rc::Cpu& c, Window, UiRect, int32_t which);
void window_origin_to_screen(rc::Cpu& c, Window, gaddr<int32_t> x, gaddr<int32_t> y);

void window_draw_frame(rc::Cpu& c, civ3::Window w);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_draw_frame, window_draw_frame);
CIV3_NATIVE(thiscall, civ3::engine::window_draw_frame_parts, window_draw_frame_parts);
CIV3_NATIVE(thiscall, civ3::engine::window_draw_background, window_draw_background);
CIV3_NATIVE(thiscall, civ3::engine::window_draw_frame_to_screen, window_draw_frame_to_screen);
CIV3_NATIVE(thiscall, civ3::engine::window_origin_to_screen, window_origin_to_screen);

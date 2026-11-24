#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t window_set_cursor(rc::Cpu& c, civ3::Window window, int32_t cursor);
uint32_t window_clear_caption_buttons(rc::Cpu& c, civ3::Window window);
Surface window_frame_surface(rc::Cpu& c, civ3::Window window, uint32_t which);
void form_draw_frame(rc::Cpu&, Form);
uint32_t window_present_pending(rc::Cpu& c);
uint32_t window_fill_rect(rc::Cpu& c, Form form, uint32_t x, uint32_t y,
                          uint32_t width, uint32_t height, uint32_t colour);

int32_t window_hit_frame(rc::Cpu& c, civ3::Window window, int32_t x, int32_t y);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_set_cursor, window_set_cursor);
CIV3_NATIVE(thiscall, civ3::engine::window_clear_caption_buttons, window_clear_caption_buttons);
CIV3_NATIVE(thiscall, civ3::engine::window_frame_surface, window_frame_surface);
CIV3_NATIVE(cdecl, civ3::engine::window_present_pending, window_present_pending);
CIV3_NATIVE(thiscall, civ3::engine::window_fill_rect, window_fill_rect);

CIV3_NATIVE(thiscall, civ3::engine::window_hit_frame, window_hit_frame);
CIV3_NATIVE(thiscall, civ3::engine::form_draw_frame, form_draw_frame);

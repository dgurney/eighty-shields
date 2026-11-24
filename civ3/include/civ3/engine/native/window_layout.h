#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

void window_place_caption_buttons(rc::Cpu& c, civ3::Window window);

uint32_t window_resize(rc::Cpu& c, civ3::Form form, int32_t width, int32_t height, uint32_t client, uint32_t palette);
uint32_t window_resize_base(rc::Cpu& c, civ3::Window window, int32_t width, int32_t height, uint32_t client, uint32_t palette);
void window_fit(rc::Cpu& c, civ3::Window window, uint32_t width, uint32_t height);

void window_set_margin(rc::Cpu& c, Window window, int32_t value);
void window_set_bottom_border(rc::Cpu& c, Window window, int32_t value);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_place_caption_buttons, window_place_caption_buttons);
CIV3_NATIVE(thiscall, civ3::engine::window_resize, window_resize);
CIV3_NATIVE(thiscall, civ3::engine::window_resize_base, window_resize_base);
CIV3_NATIVE(thiscall, civ3::engine::window_fit, window_fit);

CIV3_NATIVE(thiscall, civ3::engine::window_set_margin, window_set_margin);
CIV3_NATIVE(thiscall, civ3::engine::window_set_bottom_border, window_set_bottom_border);

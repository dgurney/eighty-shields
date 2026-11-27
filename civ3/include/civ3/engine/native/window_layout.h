#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

void window_place_caption_buttons(civ3::Window window);

uint32_t window_resize(civ3::Form form, int32_t width, int32_t height, uint32_t client, uint32_t palette);
uint32_t window_resize_base(civ3::Window window, int32_t width, int32_t height, uint32_t client, uint32_t palette);
void window_fit(civ3::Window window, uint32_t width, uint32_t height);

void window_set_margin(Window window, int32_t value);
void window_set_bottom_border(Window window, int32_t value);

} // namespace civ3::engine


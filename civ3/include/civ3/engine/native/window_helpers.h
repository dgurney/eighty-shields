#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t window_set_cursor(civ3::Window window, int32_t cursor);
uint32_t window_clear_caption_buttons(civ3::Window window);
Surface window_frame_surface(civ3::Window window, uint32_t which);
void form_draw_frame(Form);
uint32_t window_present_pending();
uint32_t window_fill_rect(Form form, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t colour);

int32_t window_hit_frame(civ3::Window window, int32_t x, int32_t y);

} // namespace civ3::engine


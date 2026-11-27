#pragma once

#include "civ3/ui/controls.h"

namespace civ3::engine {

void window_scroll_v_to(Window window, int32_t position);
void window_scroll_v_range(Window window, int32_t minimum, int32_t maximum);
void window_scroll_h_to(Window window, int32_t position);
void window_scroll_h_range(Window window, int32_t minimum, int32_t maximum);
void window_scroll_v_page(Window window, int32_t page);
void window_scroll_h_page(Window window, int32_t page);

} // namespace civ3::engine


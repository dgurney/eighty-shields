#pragma once

#include "civ3/ui/controls.h"

namespace civ3::engine {

civ3::Window window_at_pointer(gaddr<int32_t> x, gaddr<int32_t> y);
civ3::Window window_hit_test(civ3::Window window, gaddr<int32_t> x, gaddr<int32_t> y);
void window_cursor_update(civ3::Window window, uint32_t present, int32_t x, int32_t y);

} // namespace civ3::engine


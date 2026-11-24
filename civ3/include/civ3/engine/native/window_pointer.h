#pragma once

#include "civ3/ui/controls.h"

namespace civ3::engine {

civ3::Window window_at_pointer(rc::Cpu& c, gaddr<int32_t> x, gaddr<int32_t> y);
civ3::Window window_hit_test(rc::Cpu& c, civ3::Window window, gaddr<int32_t> x, gaddr<int32_t> y);
void window_cursor_update(rc::Cpu& c, civ3::Window window, uint32_t present, int32_t x, int32_t y);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::window_at_pointer, window_at_pointer);
CIV3_NATIVE(cdecl, civ3::engine::window_hit_test, window_hit_test);
CIV3_NATIVE(cdecl, civ3::engine::window_cursor_update, window_cursor_update);

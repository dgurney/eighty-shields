#pragma once

#include "civ3/ui/controls.h"

namespace civ3::engine {

CIV3_GLOBAL(host_window, window_host, gaddr<Window>);
void window_from_pointer(rc::Cpu& c, civ3::Window window, gaddr<int32_t> x, gaddr<int32_t> y);
void window_set_host(rc::Cpu& c, civ3::Window window);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::window_set_host, window_set_host);
CIV3_NATIVE(thiscall, civ3::engine::window_from_pointer, window_from_pointer);

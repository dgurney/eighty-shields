#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

CIV3_GLOBAL(capture_bounds, window_capture_state, UiRect);
CIV3_GLOBAL(captured_window, window_captured, gaddr<Window>);

uint32_t window_capture(rc::Cpu& c, civ3::Window window, civ3::UiRect requested);
void window_release_capture(rc::Cpu& c, civ3::Window window);
uint32_t engine_primary_mouse_down(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_capture, window_capture);
CIV3_NATIVE(cdecl, civ3::engine::engine_primary_mouse_down, engine_primary_mouse_down);
CIV3_NATIVE(thiscall, civ3::engine::window_release_capture, window_release_capture);

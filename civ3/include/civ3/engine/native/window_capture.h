#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

CIV3_GLOBAL(capture_bounds, window_capture_state, UiRect);
CIV3_GLOBAL(captured_window, window_captured, gaddr<Window>);

uint32_t window_capture(civ3::Window window, civ3::UiRect requested);
void window_release_capture(civ3::Window window);
uint32_t engine_primary_mouse_down();

} // namespace civ3::engine


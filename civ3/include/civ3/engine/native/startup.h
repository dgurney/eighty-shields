#pragma once

#include "civ3/engine/window_graphics.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t engine_release_jgl();
WindowGraphics engine_load_jgl(gaddr<const char> path);
uint32_t engine_ui_shutdown();

// The current root for engine input (window_show, 0x00607260).
CIV3_GLOBAL(input_root, engine_input_root, gaddr<Window>);
uint32_t engine_ui_init();
void window_show(civ3::Window window);

} // namespace civ3::engine


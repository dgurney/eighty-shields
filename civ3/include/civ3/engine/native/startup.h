#pragma once

#include "civ3/engine/window_graphics.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t engine_release_jgl(rc::Cpu& c);
WindowGraphics engine_load_jgl(rc::Cpu& c, gaddr<const char> path);
uint32_t engine_ui_shutdown(rc::Cpu& c);

// The current root for engine input (window_show, 0x00607260).
CIV3_GLOBAL(input_root, engine_input_root, gaddr<Window>);
uint32_t engine_ui_init(rc::Cpu& c);
void window_show(rc::Cpu& c, civ3::Window window);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::engine_release_jgl, engine_release_jgl);
CIV3_NATIVE(cdecl, civ3::engine::engine_load_jgl, engine_load_jgl);
CIV3_NATIVE(cdecl, civ3::engine::engine_ui_shutdown, engine_ui_shutdown);
CIV3_NATIVE(cdecl, civ3::engine::engine_ui_init, engine_ui_init);
CIV3_NATIVE(cdecl, civ3::engine::window_show, window_show);

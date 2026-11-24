#pragma once

#include "civ3/ui/controls.h"

namespace civ3::engine {

void window_focus_next(rc::Cpu& c, Window window);
uint32_t window_is_focused(rc::Cpu& c, Window window);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_is_focused, window_is_focused);
CIV3_NATIVE(thiscall, civ3::engine::window_focus_next, window_focus_next);

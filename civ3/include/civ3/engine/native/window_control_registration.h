#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t window_register_control(rc::Cpu& c, civ3::Window window, const civ3::Window parent);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_register_control, window_register_control);

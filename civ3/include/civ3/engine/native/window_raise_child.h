#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t window_raise_child(rc::Cpu& c, civ3::Window window, const civ3::Window child);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_raise_child, window_raise_child);

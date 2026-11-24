#pragma once

#include "civ3/guest/code.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

uint32_t window_run_modal(rc::Cpu& c, civ3::Window window, uint32_t flags,
                          Code<uint32_t()> poll, civ3::Window other);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_run_modal, window_run_modal);

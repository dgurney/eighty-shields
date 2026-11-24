#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t debug_trace(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::debug_trace, debug_trace);

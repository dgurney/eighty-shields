#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t debug_trace();
// The same as a list's on_select, which passes a row's id that it ignores.
inline void debug_trace_id(int32_t) { debug_trace(); }

} // namespace civ3::engine


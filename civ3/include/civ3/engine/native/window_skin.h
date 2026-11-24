#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

CIV3_GLOBAL(window_frame_defaults, window_frame_defaults, uint32_t[11]);
CIV3_GLOBAL(window_frame_initial, window_frame_initial, uint32_t[11]);

void window_frame_set_defaults(rc::Cpu& c, gaddr<const uint32_t> source);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::window_frame_set_defaults, window_frame_set_defaults);

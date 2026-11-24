#pragma once

#include "civ3/engine/frame.h"
#include "civ3/guest/native.h"

namespace civ3::engine {
uint32_t surface_draw_sprite_frame(rc::Cpu& c, Surface surface, Clip rect, SurfaceFrame frame);
} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::surface_draw_sprite_frame, surface_draw_sprite_frame);

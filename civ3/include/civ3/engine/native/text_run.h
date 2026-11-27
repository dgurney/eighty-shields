#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t surface_draw_plain_text(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t length);
uint32_t surface_render_text_run(Surface self, gaddr<const char> text, int32_t x, int32_t y, int32_t length);
} // namespace civ3::engine


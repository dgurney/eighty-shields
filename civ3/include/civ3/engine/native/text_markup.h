#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t surface_text_width(Surface self, gaddr<const char> text);
uint32_t surface_text_width_n(Surface self, gaddr<const char> text, uint32_t length);
gaddr<const char> surface_wrap_text(Surface self, gaddr<const char> text, gaddr<int32_t> available, uint32_t length);
uint32_t surface_wrap(Surface self, gaddr<const char> text, int32_t width, gaddr<gaddr<const char>> lines, gaddr<uint32_t> count_out);
} // namespace civ3::engine


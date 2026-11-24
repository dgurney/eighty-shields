#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t surface_text_width(rc::Cpu& c, Surface self, gaddr<const char> text);
uint32_t surface_text_width_n(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t length);
gaddr<const char> surface_wrap_text(rc::Cpu& c, Surface self, gaddr<const char> text, gaddr<int32_t> available, uint32_t length);
uint32_t surface_wrap(rc::Cpu& c, Surface self, gaddr<const char> text, int32_t width, gaddr<gaddr<const char>> lines, gaddr<uint32_t> count_out);
} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::surface_text_width, surface_text_width);
CIV3_NATIVE(thiscall, civ3::engine::surface_text_width_n, surface_text_width_n);
CIV3_NATIVE(thiscall, civ3::engine::surface_wrap_text, surface_wrap_text);
CIV3_NATIVE(thiscall, civ3::engine::surface_wrap, surface_wrap);

#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t text_param_int(rc::Cpu& c, uint32_t index, int32_t value);
uint32_t text_param_string(rc::Cpu& c, uint32_t index, gaddr<const char> source, int32_t gender, int32_t plural);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::text_param_int, text_param_int);
CIV3_NATIVE(cdecl, civ3::engine::text_param_string, text_param_string);

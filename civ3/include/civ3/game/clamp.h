#pragma once

#include "civ3/guest/native.h"

namespace civ3 {

int32_t clamp_int(rc::Cpu& c, int32_t value, int32_t low, int32_t high);

} // namespace civ3

CIV3_NATIVE(cdecl, civ3::clamp_int, clamp_int);

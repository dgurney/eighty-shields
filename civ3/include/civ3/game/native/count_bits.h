#pragma once

#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t count_bits(rc::Cpu& c, uint32_t bits);

} // namespace civ3::game

CIV3_NATIVE(cdecl, civ3::game::count_bits, count_bits);

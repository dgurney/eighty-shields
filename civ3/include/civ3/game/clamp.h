#pragma once

#include "civ3/guest/native.h"

namespace civ3 {

int32_t clamp_int(int32_t value, int32_t low, int32_t high);

} // namespace civ3

namespace civ3::game {

uint32_t count_bits(uint32_t bits);

} // namespace civ3::game

#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

gaddr<char> text_change_case(gaddr<char> text, int32_t how);
gaddr<char> text_spread(gaddr<char> text, uint32_t unused, uint8_t fill, uint32_t gap);
uint32_t sort_by_values(int32_t count, gaddr<uint32_t> indices, gaddr<int32_t> values, bool descending);

} // namespace civ3::engine


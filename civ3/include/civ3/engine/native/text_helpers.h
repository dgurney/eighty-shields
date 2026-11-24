#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

gaddr<char> text_change_case(rc::Cpu& c, gaddr<char> text, int32_t how);
gaddr<char> text_spread(rc::Cpu& c, gaddr<char> text, uint32_t unused, uint8_t fill, uint32_t gap);
uint32_t sort_by_values(rc::Cpu& c, int32_t count, gaddr<uint32_t> indices, gaddr<int32_t> values, bool descending);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::text_change_case, text_change_case);
CIV3_NATIVE(cdecl, civ3::engine::text_spread, text_spread);
CIV3_NATIVE(cdecl, civ3::engine::sort_by_values, sort_by_values);

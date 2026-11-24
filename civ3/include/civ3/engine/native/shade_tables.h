#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

void shade_tables_make(rc::Cpu& c, gaddr<gaddr<uint8_t>> tables, gaddr<const char> path);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::shade_tables_make, shade_tables_make);

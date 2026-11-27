#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

void shade_tables_make(gaddr<gaddr<uint8_t>> tables, gaddr<const char> path);

} // namespace civ3::engine


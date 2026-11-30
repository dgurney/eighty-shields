#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t biq_record_destruct();
// The same as an array's element destructor: the original's iterators call
// it with each element, which it ignores.
inline void biq_record_destruct_element(void*) { biq_record_destruct(); }

} // namespace civ3::engine


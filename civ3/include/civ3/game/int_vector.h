// The int vector's methods that hand-written code inlines as the original
// does (civ3/game/int_vector.cpp).
#pragma once

#include "civ3/game/biq/unit_type.h"

namespace civ3::int_vector {

// resize(n, value): elements of the int at `value` added up to `n`, or the
// vector cut to `n` (int_vector_resize). Its calls go `depth` below c.esp,
// under a caller's frame that holds `value`.
void resize(rc::Cpu& c, biq::IntVector v, uint32_t n, uint32_t value, uint32_t depth = 0);

// The same instances for a vector of pairs of ints (the lava's, the city
// screen's luxuries): its count, insert(at, n, value), whose calls go
// `depth` below c.esp, and erase(from, to).
uint32_t pairs_count(rc::Cpu& c, biq::IntVector v);
void pairs_insert(rc::Cpu& c, biq::IntVector v, uint32_t at, uint32_t n, uint32_t value, uint32_t depth = 0);
void pairs_erase(rc::Cpu& c, biq::IntVector v, uint32_t from, uint32_t to);

} // namespace civ3::int_vector

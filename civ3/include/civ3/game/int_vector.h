#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"

// The int vector's methods that hand-written code inlines as the original
// does (civ3/game/int_vector.cpp).
namespace civ3 {
struct DwordList;
}

namespace civ3::int_vector {

// The element pointers are the vector's, and `value` the bytes of the
// element to copy (an int, or a pair of them).

int32_t* copy(int32_t* first, int32_t* last, int32_t* to);

} // namespace civ3::int_vector

namespace civ3::game {

int32_t* int_vector_at(civ3::biq::IntVector* v, uint32_t i);
uint32_t vector_out_of_range(const void* unused_self);
uint32_t lava_out_of_range(const void* unused_self);
uint32_t unit_rows_out_of_range(const void* unused_self);

} // namespace civ3::game

#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"

namespace civ3::game {

gaddr<int32_t> int_vector_at(civ3::biq::IntVector v, uint32_t i);
uint32_t vector_out_of_range(gaddr<const void> unused_self);
uint32_t lava_out_of_range(gaddr<const void> unused_self);
uint32_t unit_rows_out_of_range(gaddr<const void> unused_self);

} // namespace civ3::game


#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"

namespace civ3::game {

gaddr<int32_t> int_vector_at(rc::Cpu& c, civ3::biq::IntVector v, uint32_t i);
uint32_t vector_out_of_range(rc::Cpu& c, gaddr<const void> unused_self);
uint32_t lava_out_of_range(rc::Cpu& c, gaddr<const void> unused_self);
uint32_t unit_rows_out_of_range(rc::Cpu& c, gaddr<const void> unused_self);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::int_vector_at, int_vector_at);
CIV3_NATIVE(thiscall, civ3::game::vector_out_of_range, vector_out_of_range);
CIV3_NATIVE(thiscall, civ3::game::lava_out_of_range, lava_out_of_range);
CIV3_NATIVE(thiscall, civ3::game::unit_rows_out_of_range, unit_rows_out_of_range);

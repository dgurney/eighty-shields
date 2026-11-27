#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"

namespace civ3::game {

gaddr<int32_t> int_list_reset(civ3::biq::IntList list);
civ3::biq::UnitType unit_type_construct(civ3::biq::UnitType t);
uint32_t unit_type_destruct(civ3::biq::UnitType t);
uint32_t unit_type_upgrade_actions(civ3::biq::UnitType t);

Word unit_type_reset(civ3::biq::UnitType t);

} // namespace civ3::game


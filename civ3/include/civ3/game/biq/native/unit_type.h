#pragma once

#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"

namespace civ3::game {

gaddr<int32_t> int_list_reset(rc::Cpu& c, civ3::biq::IntList list);
civ3::biq::UnitType unit_type_construct(rc::Cpu& c, civ3::biq::UnitType t);
uint32_t unit_type_destruct(rc::Cpu& c, civ3::biq::UnitType t);
uint32_t unit_type_upgrade_actions(rc::Cpu& c, civ3::biq::UnitType t);

Word unit_type_reset(rc::Cpu& c, civ3::biq::UnitType t);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::int_list_reset, int_list_reset);
CIV3_NATIVE(thiscall, civ3::game::unit_type_construct, unit_type_construct);
CIV3_NATIVE(thiscall, civ3::game::unit_type_destruct, unit_type_destruct);
CIV3_NATIVE(thiscall, civ3::game::unit_type_upgrade_actions, unit_type_upgrade_actions);
CIV3_NATIVE(thiscall, civ3::game::unit_type_reset, unit_type_reset);

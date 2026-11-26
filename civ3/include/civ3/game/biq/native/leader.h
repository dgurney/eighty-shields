#pragma once

#include "civ3/game/biq/leader.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t biq_leader_reset(rc::Cpu& c, civ3::biq::Leader r, uint32_t human);
uint32_t biq_leader_set_start_tech_count(rc::Cpu& c, civ3::biq::Leader r, uint32_t n);
uint32_t biq_leader_set_start_unit_count(rc::Cpu& c, civ3::biq::Leader r, uint32_t n);
civ3::biq::Leader biq_leader_construct(rc::Cpu& c, civ3::biq::Leader r);
uint32_t biq_leader_destruct(rc::Cpu& c, civ3::biq::Leader r);

gaddr<civ3::biq::StartUnit> biq_leader_set_start_unit(rc::Cpu& c, civ3::biq::Leader r, uint32_t index, int32_t type, int32_t count);

civ3::biq::Leader biq_leader_assign(rc::Cpu& c, civ3::biq::Leader r, civ3::biq::Leader o);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::biq_leader_reset, biq_leader_reset);
CIV3_NATIVE(thiscall, civ3::game::biq_leader_set_start_tech_count, biq_leader_set_start_tech_count);
CIV3_NATIVE(thiscall, civ3::game::biq_leader_set_start_unit_count, biq_leader_set_start_unit_count);
CIV3_NATIVE(thiscall, civ3::game::biq_leader_construct, biq_leader_construct);
CIV3_NATIVE(thiscall, civ3::game::biq_leader_destruct, biq_leader_destruct);
CIV3_NATIVE(thiscall, civ3::game::biq_leader_set_start_unit, biq_leader_set_start_unit);
CIV3_NATIVE(thiscall, civ3::game::biq_leader_assign, biq_leader_assign);

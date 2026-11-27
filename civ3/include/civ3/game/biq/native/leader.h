#pragma once

#include "civ3/game/biq/leader.h"
#include "civ3/guest/native.h"

namespace civ3::game {

uint32_t biq_leader_reset(civ3::biq::Leader r, uint32_t human);
uint32_t biq_leader_set_start_tech_count(civ3::biq::Leader r, uint32_t n);
uint32_t biq_leader_set_start_unit_count(civ3::biq::Leader r, uint32_t n);
civ3::biq::Leader biq_leader_construct(civ3::biq::Leader r);
uint32_t biq_leader_destruct(civ3::biq::Leader r);

gaddr<civ3::biq::StartUnit> biq_leader_set_start_unit(civ3::biq::Leader r, uint32_t index, int32_t type, int32_t count);

civ3::biq::Leader biq_leader_assign(civ3::biq::Leader r, civ3::biq::Leader o);

} // namespace civ3::game


#pragma once

#include "civ3/game/biq/game_rules.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::biq::GameSetup biq_game_setup_construct(rc::Cpu& c, civ3::biq::GameSetup g);
uint32_t biq_rules_reset(rc::Cpu& c, civ3::biq::Rules r);
uint32_t biq_rules_destruct(rc::Cpu& c, civ3::biq::Rules r);
civ3::biq::Rules biq_rules_scalar_deleting_destructor(rc::Cpu& c, civ3::biq::Rules r, uint32_t flags);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::biq_game_setup_construct, biq_game_setup_construct);
CIV3_NATIVE(thiscall, civ3::game::biq_rules_reset, biq_rules_reset);
CIV3_NATIVE(thiscall, civ3::game::biq_rules_destruct, biq_rules_destruct);
CIV3_NATIVE(thiscall, civ3::game::biq_rules_scalar_deleting_destructor, biq_rules_scalar_deleting_destructor);

#pragma once

#include "civ3/game/biq/game_rules.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::biq::GameSetup biq_game_setup_construct(civ3::biq::GameSetup g);
uint32_t biq_rules_reset(civ3::biq::Rules r);
uint32_t biq_rules_destruct(civ3::biq::Rules r);
civ3::biq::Rules biq_rules_scalar_deleting_destructor(civ3::biq::Rules r, uint32_t flags);

} // namespace civ3::game


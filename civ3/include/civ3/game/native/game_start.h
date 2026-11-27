#pragma once

#include "civ3/guest/native.h"
#include "civ3/game/biq/flavor.h"

namespace civ3::game {

void save_version_reset();
void game_start_single();
void append_trait_name(biq::Flavors flavors, int32_t trait);

} // namespace civ3::game


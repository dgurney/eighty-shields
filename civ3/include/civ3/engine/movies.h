#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::MoviePlayer* movie_player_construct(civ3::MoviePlayer* player);
civ3::MoviePlayer* movie_player_delete(civ3::MoviePlayer* player, uint32_t flags);
void movie_player_destruct(civ3::MoviePlayer* player);
uint32_t movie_player_play(civ3::MoviePlayer* player, gaddr<const char> path, int32_t x, int32_t y, gaddr<void> sound);
uint32_t movie_player_frame(civ3::MoviePlayer* player);

} // namespace civ3::engine

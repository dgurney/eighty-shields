#pragma once

#include "civ3/engine/drawing.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::MoviePlayer movie_player_construct(rc::Cpu& c, civ3::MoviePlayer player);
civ3::MoviePlayer movie_player_delete(rc::Cpu& c, civ3::MoviePlayer player, uint32_t flags);
void movie_player_destruct(rc::Cpu& c, civ3::MoviePlayer player);
uint32_t movie_player_play(rc::Cpu& c, civ3::MoviePlayer player, gaddr<const char> path, int32_t x, int32_t y,
                           gaddr<void> sound);
uint32_t movie_player_frame(rc::Cpu& c, civ3::MoviePlayer player);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::movie_player_construct, movie_player_construct);
CIV3_NATIVE(thiscall, civ3::engine::movie_player_destruct, movie_player_destruct);
CIV3_NATIVE(thiscall, civ3::engine::movie_player_frame, movie_player_frame);
CIV3_NATIVE(thiscall, civ3::engine::movie_player_delete, movie_player_delete);
CIV3_NATIVE(thiscall, civ3::engine::movie_player_play, movie_player_play);

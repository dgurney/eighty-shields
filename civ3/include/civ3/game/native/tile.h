#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::Tile tile_construct(civ3::Tile t);
civ3::Tile tile_base_construct(civ3::Tile t);
uint32_t tile_record_size(DataIO io);
uint32_t tile_read(DataIO io, gaddr<void> bytes);
uint32_t tile_write(DataIO io, gaddr<void> bytes);

} // namespace civ3::game


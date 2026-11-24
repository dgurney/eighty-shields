#pragma once

#include "civ3/game/map.h"
#include "civ3/guest/native.h"

namespace civ3::game {

civ3::Tile tile_construct(rc::Cpu& c, civ3::Tile t);
civ3::Tile tile_base_construct(rc::Cpu& c, civ3::Tile t);
uint32_t tile_record_size(rc::Cpu& c, DataIO io);
uint32_t tile_read(rc::Cpu& c, DataIO io, gaddr<void> bytes);
uint32_t tile_write(rc::Cpu& c, DataIO io, gaddr<void> bytes);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::tile_construct, tile_construct);
CIV3_NATIVE(thiscall, civ3::game::tile_base_construct, tile_base_construct);
CIV3_NATIVE(thiscall, civ3::game::tile_record_size, tile_record_size);
CIV3_NATIVE(thiscall, civ3::game::tile_read, tile_read);
CIV3_NATIVE(thiscall, civ3::game::tile_write, tile_write);

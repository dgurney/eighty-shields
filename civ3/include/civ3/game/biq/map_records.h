// The writes of the map's records, WCHR, WMAP, TILE and CONT (docs/re/bic.md,
// "Loading and writing"), which the map's section writers call on the game's
// map: the record's length, its fields in their reader's order and the
// length again at its place (writer.h). Their readers stay recompiled. No
// caller in the game writes the map's sections: the save's and the network
// transfer's masks leave them out.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/native.h"

namespace civ3::biq {

// Each write(file) returns fseek's result.
namespace world_characteristics {
// The world's settings and size (map+4).
int32_t write(rc::Cpu& c, WorldCharacteristics w, gaddr<CrtFile> file);
} // namespace world_characteristics

namespace world_map {
// The map's resources' count, as the map's lookup gives the game's GOOD
// count, its counts of each where it has both, and its fields from 0x150
// to the wrap flags.
int32_t write(rc::Cpu& c, Map map, gaddr<CrtFile> file);
} // namespace world_map

namespace tile {
// A tile's BIQ record, its version set to Tile::current_version first.
int32_t write(rc::Cpu& c, Tile t, gaddr<CrtFile> file);
} // namespace tile

namespace continent {
// A landmass.
int32_t write(rc::Cpu& c, Continent l, gaddr<CrtFile> file);
} // namespace continent

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::world_characteristics::write, world_characteristics_write);
CIV3_NATIVE(thiscall, civ3::biq::world_map::write, world_map_write);
CIV3_NATIVE(thiscall, civ3::biq::tile::write, tile_write_biq);
CIV3_NATIVE(thiscall, civ3::biq::continent::write, continent_write);

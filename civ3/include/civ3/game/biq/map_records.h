// The writes of the map's records, WCHR, WMAP, TILE and CONT, which the map's
// section writers call on the game's map: the record's length, its fields in
// their reader's order and the length again at its place (writer.h). No
// caller in the game writes the map's sections: the save's and the network
// transfer's masks leave them out. And the readers of the first three
// (reader.h), which the scenario's section readers call; CONT's is
// continent_read (civ3/game/continents.cpp).
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/guest/native.h"

namespace civ3::biq {

// Each write(file) returns fseek's result.
namespace world_characteristics {
// The world's settings and size (map+4).
int32_t write(rc::Cpu& c, WorldCharacteristics w, gaddr<CrtFile> file);
// Its 13 fields, as far as the record holds them.
int32_t read(rc::Cpu& c, WorldCharacteristics w, gaddr<CrtFile> file);
} // namespace world_characteristics

namespace world_map {
// The map's resources' count, as the map's lookup gives the game's GOOD
// count, its counts of each where it has both, and its fields from 0x150
// to the wrap flags.
int32_t write(rc::Cpu& c, Map map, gaddr<CrtFile> file);
// Its fields as WMAP's reset leaves them: 100 by 100, the players' distance
// 1 and count 8, wrapping both ways with flag 4 (5), no seed or
// unknown_164, and no start locations.
void reset(rc::Cpu& c, Map map);
// The resources' count, the counts made anew of it (zeros) and read, the
// fields from 0x150 to the width, the start locations and the seed and wrap
// flags, as far as the record holds them.
int32_t read(rc::Cpu& c, Map map, gaddr<CrtFile> file);
} // namespace world_map

namespace tile {
// A tile's BIQ record, its version set to Tile::current_version first.
int32_t write(rc::Cpu& c, Tile t, gaddr<CrtFile> file);
// The tile reset to ocean and its record read, as far as the record holds
// it; its version 2 where the record has none or the scenario's is below
// 12.00 (`old_version`), then the record upgraded from it (with
// `old_format`) and the version made current.
int32_t read(rc::Cpu& c, Tile t, gaddr<CrtFile> file, int32_t old_format, bool old_version);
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
CIV3_NATIVE(thiscall, civ3::biq::world_characteristics::read, world_characteristics_read);
CIV3_NATIVE(thiscall, civ3::biq::world_map::reset, world_map_reset);
CIV3_NATIVE(thiscall, civ3::biq::world_map::read, world_map_read);
CIV3_NATIVE(thiscall, civ3::biq::tile::read, tile_read_biq);

// The writers of the scenario's sections that the writer does not write
// itself (civ3/game/biq/scenario_writer.cpp): each writes its section to
// `file`, its tag, its count and each record by the record's write. The
// writer calls each where its request mask has the section's bit. The map's
// write the game's map, whatever scenario they are given, as the originals
// do.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"

namespace civ3::biq {

// The sections of an array of records: CITY, CLNY, LEAD, RACE, SLOC, TECH,
// TERR, TFRM, UNIT and WSIZ, the scenario's count of them, read again
// before each record.
void write_cities(Scenario* s, gaddr<CrtFile> file);
void write_colonies(Scenario* s, gaddr<CrtFile> file);
void write_leaders(Scenario* s, gaddr<CrtFile> file);
void write_civilizations(Scenario* s, gaddr<CrtFile> file);
void write_start_locations(Scenario* s, gaddr<CrtFile> file);
void write_techs(Scenario* s, gaddr<CrtFile> file);
void write_terrains(Scenario* s, gaddr<CrtFile> file);
void write_worker_jobs(Scenario* s, gaddr<CrtFile> file);
void write_units(Scenario* s, gaddr<CrtFile> file);
void write_world_sizes(Scenario* s, gaddr<CrtFile> file);

// GAME: a count of 1 and the scenario's GAME object.
void write_game_setup(Scenario* s, gaddr<CrtFile> file);

// The map's, from the game's map: WCHR's world settings and WMAP's map, a
// count of 1 each; TILE's tiles, as many as the map's tile_count; CONT's
// landmasses, as many as map::continent_count, each read again before each
// record.
void write_world_characteristics(Scenario* s, gaddr<CrtFile> file);
void write_world_map(Scenario* s, gaddr<CrtFile> file);
void write_tiles(Scenario* s, gaddr<CrtFile> file);
void write_continents(Scenario* s, gaddr<CrtFile> file);

} // namespace civ3::biq


// The readers of the scenario's sections that the loader does not read itself
// (civ3/game/biq/scenario_file.cpp): each reads its section from `file`, from
// its tag on, into the scenario (the map's, into the game's map, as the
// originals do), where the loader's request mask has the section's bit; the
// loader sets the bit after it. The records' readers are each record's
// (civ3/game/biq/). FLAV's reader is civ3/game/biq/flavor.cpp's.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"

namespace civ3::biq {

// The rules' sections (civ3/game/biq/building.cpp, government.cpp,
// civilization.cpp, unit_type.cpp, terrain.cpp and sections.cpp): the tag
// and count, the array resized to the count (TERR's to 14 and TFRM's to 13
// whatever it is), each record read, and what files before some version
// lack set up.
void read_buildings(Scenario* s, gaddr<CrtFile> file);
void read_difficulties(Scenario* s, gaddr<CrtFile> file);
void read_espionage(Scenario* s, gaddr<CrtFile> file);
void read_governments(Scenario* s, gaddr<CrtFile> file);
void read_unit_types(Scenario* s, gaddr<CrtFile> file);
void read_civilizations(Scenario* s, gaddr<CrtFile> file);
void read_rules(Scenario* s, gaddr<CrtFile> file);
void read_terrains(Scenario* s, gaddr<CrtFile> file);
void read_worker_jobs(Scenario* s, gaddr<CrtFile> file);
void read_world_sizes(Scenario* s, gaddr<CrtFile> file);

// The players' and the units' (civ3/game/biq/sections.cpp).
void read_leaders(Scenario* s, gaddr<CrtFile> file);
void read_units(Scenario* s, gaddr<CrtFile> file);

// The map's (civ3/game/biq/map_sections.cpp), into the game's map, which the
// records' readers read into: WCHR's world settings, WMAP's
// size and wrapping after the map's defaults, TILE's tiles after the map
// allocates them, CONT's landmasses one at a time through a local record.
// WCHR's and WMAP's read a count that nothing uses: their record is one.
void read_world_characteristics(Scenario* s, gaddr<CrtFile> file);
void read_world_map(Scenario* s, gaddr<CrtFile> file);
void read_tiles(Scenario* s, gaddr<CrtFile> file);
void read_continents(Scenario* s, gaddr<CrtFile> file);

} // namespace civ3::biq


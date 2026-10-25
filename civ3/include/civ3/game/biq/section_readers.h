// The readers of the scenario's sections that the loader does not read itself
// (civ3/game/biq/scenario_file.cpp, docs/re/bic.md, "Loading and writing"):
// each reads its section from `file`, from its tag on, into the scenario
// (the map's, into the game's map, as the originals do), where the loader's
// request mask has the section's bit; the loader sets the bit after it. The
// records' readers are each record's (civ3/game/biq/). FLAV's reader stays
// recompiled.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/native.h"

namespace civ3::biq {

// The rules' sections (civ3/game/biq/building.cpp, government.cpp,
// civilization.cpp, unit_type.cpp, terrain.cpp and sections.cpp): the tag
// and count, the array resized to the count (TERR's to 14 and TFRM's to 13
// whatever it is), each record read, and what files before some version
// lack set up.
void read_buildings(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_difficulties(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_espionage(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_governments(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_unit_types(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_civilizations(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_rules(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_terrains(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_worker_jobs(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_world_sizes(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);

// The players' and the units' (civ3/game/biq/sections.cpp).
void read_leaders(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_units(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);

// The map's (civ3/game/biq/map_sections.cpp), into the game's map, which the
// records' readers (recompiled) read into: WCHR's world settings, WMAP's
// size and wrapping after the map's defaults, TILE's tiles after the map
// allocates them, CONT's landmasses one at a time through a local record.
// WCHR's and WMAP's read a count that nothing uses: their record is one.
void read_world_characteristics(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_world_map(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_tiles(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void read_continents(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::read_buildings, scenario_read_buildings);
CIV3_NATIVE(thiscall, civ3::biq::read_difficulties, scenario_read_difficulties);
CIV3_NATIVE(thiscall, civ3::biq::read_espionage, scenario_read_espionage);
CIV3_NATIVE(thiscall, civ3::biq::read_governments, scenario_read_governments);
CIV3_NATIVE(thiscall, civ3::biq::read_unit_types, unit_types_read);
CIV3_NATIVE(thiscall, civ3::biq::read_civilizations, scenario_read_civilizations);
CIV3_NATIVE(thiscall, civ3::biq::read_rules, scenario_read_rules);
CIV3_NATIVE(thiscall, civ3::biq::read_terrains, terrains_read);
CIV3_NATIVE(thiscall, civ3::biq::read_worker_jobs, scenario_read_worker_jobs);
CIV3_NATIVE(thiscall, civ3::biq::read_world_sizes, scenario_read_world_sizes);
CIV3_NATIVE(thiscall, civ3::biq::read_leaders, scenario_read_leaders);
CIV3_NATIVE(thiscall, civ3::biq::read_units, scenario_read_units);
CIV3_NATIVE(thiscall, civ3::biq::read_world_characteristics, scenario_read_world_characteristics);
CIV3_NATIVE(thiscall, civ3::biq::read_world_map, scenario_read_world_map);
CIV3_NATIVE(thiscall, civ3::biq::read_tiles, scenario_read_tiles);
CIV3_NATIVE(thiscall, civ3::biq::read_continents, scenario_read_continents);

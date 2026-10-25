// The writers of the scenario's sections that the writer does not write
// itself (civ3/game/biq/scenario_writer.cpp, docs/re/bic.md, "Loading and
// writing"): each writes its section to `file`, its tag, its count and each
// record by the record's write, which stays recompiled (the records'
// writes are #162's). The writer calls each where its request mask has the
// section's bit. The map's write the game's map, whatever scenario they are
// given, as the originals do.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/native.h"

namespace civ3::biq {

// The sections of an array of records: CITY, CLNY, LEAD, RACE, SLOC, TECH,
// TERR, TFRM, UNIT and WSIZ, the scenario's count of them, read again
// before each record.
void write_cities(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_colonies(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_leaders(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_civilizations(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_start_locations(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_techs(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_terrains(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_worker_jobs(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_units(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_world_sizes(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);

// GAME: a count of 1 and the scenario's GAME object.
void write_game_setup(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);

// The map's, from the game's map: WCHR's world settings and WMAP's map, a
// count of 1 each; TILE's tiles, as many as the map's tile_count; CONT's
// landmasses, as many as map::continent_count, each read again before each
// record.
void write_world_characteristics(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_world_map(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_tiles(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);
void write_continents(rc::Cpu& c, Scenario s, gaddr<CrtFile> file);

} // namespace civ3::biq

CIV3_NATIVE(thiscall, civ3::biq::write_cities, scenario_write_cities);
CIV3_NATIVE(thiscall, civ3::biq::write_colonies, scenario_write_colonies);
CIV3_NATIVE(thiscall, civ3::biq::write_leaders, scenario_write_leaders);
CIV3_NATIVE(thiscall, civ3::biq::write_civilizations, scenario_write_civilizations);
CIV3_NATIVE(thiscall, civ3::biq::write_start_locations, scenario_write_start_locations);
CIV3_NATIVE(thiscall, civ3::biq::write_techs, scenario_write_techs);
CIV3_NATIVE(thiscall, civ3::biq::write_terrains, scenario_write_terrains);
CIV3_NATIVE(thiscall, civ3::biq::write_worker_jobs, scenario_write_worker_jobs);
CIV3_NATIVE(thiscall, civ3::biq::write_units, scenario_write_units);
CIV3_NATIVE(thiscall, civ3::biq::write_world_sizes, scenario_write_world_sizes);
CIV3_NATIVE(thiscall, civ3::biq::write_game_setup, scenario_write_game_setup);
CIV3_NATIVE(thiscall, civ3::biq::write_world_characteristics, scenario_write_world_characteristics);
CIV3_NATIVE(thiscall, civ3::biq::write_world_map, scenario_write_world_map);
CIV3_NATIVE(thiscall, civ3::biq::write_tiles, scenario_write_tiles);
CIV3_NATIVE(thiscall, civ3::biq::write_continents, scenario_write_continents);

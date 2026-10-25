// Where the game's files are (civ3/game/paths.cpp, docs/re/exe-os.md, 3.1
// and 3.2): the folders of Civilization III and Play the World, the
// scenario's folder, and the resolver that nearly every file the game opens
// by name goes through. The folders and the resolver's result are fields of
// the scenario (civ3/include/civ3/game/scenario.h), where recompiled code
// reads them.
#pragma once

#include "civ3/game/scenario.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3::paths {

// The folder of Civilization III, and of Play the World, into `buffer`:
// Steam's are relative to the Conquests folder, "..", and "..\Civ3PTW";
// GOG's the install root and its civ3PTW, which GOG's installer leaves in
// the registry for the exe to read. false where the folder does not fit in
// `size` bytes (GOG's; Steam's ignores the size).
bool civ3_folder(rc::Cpu& c, gaddr<char> buffer, uint32_t size);
bool ptw_folder(rc::Cpu& c, gaddr<char> buffer, uint32_t size);

// The scenario's folders of Civilization III and Play the World, set when
// first asked for (an error box without them) and given a '\' at their end.
gaddr<char> scenario_civ3_folder(rc::Cpu& c, Scenario scenario);
gaddr<char> scenario_ptw_folder(rc::Cpu& c, Scenario scenario);

// The scenario's folder from the path of its file, cut to 0x103 bytes: the
// path without its extension (from its last '.'), with a '\' added where
// there is room, unless it ends in one already. Where that differs from the
// folder (without ASCII case), the folder becomes it and the file `path`;
// path_changed says whether it did.
void scenario_set_folder(rc::Cpu& c, Scenario scenario, gaddr<const char> path);
// The Adler-32 of the file at `path`, read 0x1000 bytes at a time into a
// block of the heap, with the calls `depth` bytes below c.esp: 1 for a file
// that cannot be opened or is empty, and where the block cannot be
// allocated.
uint32_t file_adler32(rc::Cpu& c, gaddr<const char> path, uint32_t depth);
// The scenario's folder from where a copy of the scenario file `path` is:
// the first of `path` itself, Scenarios\, Play the World's Scenarios\ and
// Civilization III's with a file of its name whose Adler-32 is that of
// `path` (an empty file and one that cannot be opened both have 1), else
// none. The scenario loader asks it for a scenario that a saved game names.
void scenario_find_folder(rc::Cpu& c, Scenario scenario, gaddr<const char> path);

// The first of the places the file `name` can be in that has it, in the
// scenario's `found`: each of the scenario's search folders in its folder's
// parent, its folder, Fantasy\ for a fantasy scenario, the current folder,
// Play the World's and Civilization III's; else the name, after an error box
// with `fatal`.
gaddr<char> scenario_resolve(rc::Cpu& c, Scenario scenario, gaddr<const char> name, bool fatal);

} // namespace civ3::paths

CIV3_NATIVE(cdecl, civ3::paths::civ3_folder, civ3_folder);
CIV3_NATIVE(cdecl, civ3::paths::ptw_folder, ptw_folder);
CIV3_NATIVE(thiscall, civ3::paths::scenario_civ3_folder, scenario_civ3_folder);
CIV3_NATIVE(thiscall, civ3::paths::scenario_ptw_folder, scenario_ptw_folder);
CIV3_NATIVE(thiscall, civ3::paths::scenario_set_folder, scenario_set_folder);
CIV3_NATIVE(thiscall, civ3::paths::scenario_find_folder, scenario_find_folder);
CIV3_NATIVE(thiscall, civ3::paths::scenario_resolve, scenario_resolve);

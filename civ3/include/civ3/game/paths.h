#pragma once

#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::paths {

bool civ3_folder(gaddr<char> buffer, uint32_t size);
bool ptw_folder(gaddr<char> buffer, uint32_t size);

gaddr<char> scenario_civ3_folder(Scenario* scenario);
gaddr<char> scenario_ptw_folder(Scenario* scenario);

void scenario_set_folder(Scenario* scenario, gaddr<const char> path);
uint32_t file_adler32(gaddr<const char> path);
// Locates a scenario file matching path's Adler-32 across scenario search folders.
void scenario_find_folder(Scenario* scenario, gaddr<const char> path);

// Resolves name across scenario, current, PTW, and base Civ3 folders into scenario.found().
gaddr<char> scenario_resolve(Scenario* scenario, gaddr<const char> name, bool fatal);

} // namespace civ3::paths

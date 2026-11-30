#pragma once

#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::paths {

bool civ3_folder(char* buffer, uint32_t size);
bool ptw_folder(char* buffer, uint32_t size);

char* scenario_civ3_folder(Scenario* scenario);
char* scenario_ptw_folder(Scenario* scenario);

void scenario_set_folder(ScenarioBase* scenario, const char* path);
uint32_t file_adler32(const char* path);
// Locates a scenario file matching path's Adler-32 across scenario search folders.
void scenario_find_folder(Scenario* scenario, const char* path);

// Resolves name across scenario, current, PTW, and base Civ3 folders into scenario.found().
char* scenario_resolve(Scenario* scenario, const char* name, bool fatal);

} // namespace civ3::paths

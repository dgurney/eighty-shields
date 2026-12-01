#pragma once

#include "civ3/game/scenario.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

namespace civ3::paths {

bool civ3_folder(char* buffer, uint32_t size);
bool ptw_folder(char* buffer, uint32_t size);

// The path `name` resolves to before the scenario is constructed, as the
// scenario's resolve finds it in the scenario's zero storage (its static
// constructor runs after the campaign record's, which reads its labels).
char* resolve_before_scenario(const char* name, bool fatal);

uint32_t file_adler32(const char* path);

} // namespace civ3::paths

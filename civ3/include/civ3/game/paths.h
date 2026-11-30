#pragma once

#include "civ3/game/scenario.h"
#include "civ3/by_value.h"
#include "civ3/classes.h"

namespace civ3::paths {

bool civ3_folder(char* buffer, uint32_t size);
bool ptw_folder(char* buffer, uint32_t size);

uint32_t file_adler32(const char* path);

} // namespace civ3::paths

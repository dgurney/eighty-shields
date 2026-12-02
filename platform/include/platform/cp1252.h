// Windows-1252, the game's ANSI code page: its case mapping and bounded copy.
#pragma once

#include <cstdint>

namespace platform::cp1252 {

// lstrcpynA: at most `capacity` - 1 bytes of `src`, then a NUL.
void copy_bounded(char* dst, const char* src, uint32_t capacity);
// CharUpperA in place.
void uppercase(char* text);

} // namespace platform::cp1252

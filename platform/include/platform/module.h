// The modules available to the game: recompiled libraries and host services.
// Names are NUL-terminated strings in guest memory, as with the file API.
#pragma once

namespace platform::module {

using Handle = uint32_t;
// The game's own module, the exe (GetModuleHandleA(NULL)'s).
Handle game();
uint32_t file_name(char* buffer, uint32_t size);

} // namespace platform::module

// The modules available to the game: recompiled libraries and host services.
// Names are NUL-terminated strings in guest memory, as with the file API.
#pragma once

#include "rc/guest.h"

namespace platform::module {

using Handle = uint32_t;
// The game's own module, the exe (GetModuleHandleA(NULL)'s).
Handle game(rc::Cpu& c);
Handle open(rc::Cpu& c, uint32_t name);
void close(rc::Cpu& c, Handle handle);
uint32_t symbol(rc::Cpu& c, Handle handle, uint32_t name);
uint32_t ordinal(rc::Cpu& c, Handle handle, uint16_t number);
// Copies the guest path of `handle` (0 for the game executable) into `buffer`.
uint32_t file_name(rc::Cpu& c, Handle handle, uint32_t buffer, uint32_t size);

} // namespace platform::module

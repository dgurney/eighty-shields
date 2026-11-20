// The process's services that WinMain asks of the host: the lock that keeps
// a second copy of the game from running, the command line, and the
// debugger's output. Names and texts are NUL-terminated strings in guest
// memory, as with the file API.
#pragma once

#include "rc/guest.h"

namespace platform::process {

// The named lock of the game's one instance taken (Windows' CreateMutexA,
// owned): its handle, 0 where it could not be made; `running` where another
// copy of the game already holds it.
uint32_t lock_instance(rc::Cpu& c, uint32_t name, bool& running);
// The lock let go (ReleaseMutex), which does nothing where this copy does
// not hold it.
uint32_t unlock_instance(rc::Cpu& c, uint32_t handle);
// The command line, a guest string that stays.
void make_guid(rc::Cpu& c, uint32_t destination);
uint32_t command_line(rc::Cpu& c);
// A text for the debugger (OutputDebugStringA).
void debug_output(rc::Cpu& c, uint32_t text);

} // namespace platform::process

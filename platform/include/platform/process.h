// The process's services that WinMain asks of the host: the lock that keeps
// a second copy of the game from running, the command line, and the
// debugger's output. Names and texts are NUL-terminated strings in guest
// memory, as with the file API.
#pragma once

#include "platform/context.h"

#include <span>
#include <string_view>

namespace platform::process {

// The named lock of the game's one instance taken (Windows' CreateMutexA,
// owned): its handle, 0 where it could not be made; `running` where another
// copy of the game already holds it.
uint32_t lock_instance(rc::Cpu& c, const char* name, bool& running);
// The lock let go (ReleaseMutex), which does nothing where this copy does
// not hold it.
uint32_t unlock_instance(rc::Cpu& c, uint32_t handle);
void make_guid(std::span<uint8_t, 16> destination);
const char* command_line(rc::Cpu& c);
// A text for the debugger (OutputDebugStringA).
void debug_output(rc::Cpu& c, const char* text);
// Formats the thread's last system error into `buffer` (GetLastError +
// FormatMessageA from the system in the user's default language).
uint32_t format_last_error(rc::Cpu& c, char* buffer, uint32_t size);

// The game has no exception handlers. Each throw site supplies its type and diagnostic.
[[noreturn]] void uncaught_throw(uint32_t site, const char* type, std::string_view what);

// The end of the process at a fatal error of the C runtime's (_amsg_exit,
// 0x0064caf8): its number and its message, which the original shows before
// it exits with 255.
[[noreturn]] void runtime_error(rc::Cpu& c, uint32_t number, std::string_view message);

} // namespace platform::process

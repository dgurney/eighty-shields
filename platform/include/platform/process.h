// The process's services that WinMain asks of the host: the lock that keeps
// a second copy of the game from running, the command line, and the
// debugger's output. Names and texts are NUL-terminated strings in guest
// memory, as with the file API.
#pragma once

#include "rc/guest.h"

#include <string_view>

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
// Formats the thread's last system error into `buffer` (GetLastError +
// FormatMessageA from the system in the user's default language).
uint32_t format_last_error(rc::Cpu& c, uint32_t buffer, uint32_t size);

// The end of the process at a C++ exception that the game throws
// (docs/ARCHITECTURE.md, "Exceptions"): nothing in the game catches one, and
// the original ends where the C runtime's unhandled-exception filter calls
// terminate(). `object` and `throw_info` are what the original passes
// _CxxThrowException. The report names the thrown type, the decorated name of
// the ThrowInfo's first catchable type (".H" for an int), and `what` the
// exception says (an int's value, an exception's message); the trap names
// `at`, the guest code that threw.
[[noreturn]] void uncaught_throw(rc::Cpu& c, uint32_t at, uint32_t object, uint32_t throw_info, std::string_view what);

// The end of the process at a fatal error of the C runtime's (_amsg_exit,
// 0x0064caf8): its number and its message, which the original shows before
// it exits with 255.
[[noreturn]] void runtime_error(rc::Cpu& c, uint32_t number, std::string_view message);

} // namespace platform::process

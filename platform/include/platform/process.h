// The process's services that the game asks of the host: the lock that
// keeps a second copy of the game from running, GUIDs, the debugger's
// output, and the ends of the process at a fatal error.
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace platform::process {

// The lock of the game's one instance, by name, taken: false where another
// copy of the game holds it. Held until released or the process ends.
bool acquire_instance_lock(std::string_view name);
// Does nothing where this copy does not hold it.
void release_instance_lock();
void make_guid(std::span<uint8_t, 16> destination);
// A text for the debugger (OutputDebugStringA).
void debug_output(const char* text);

// The game has no exception handlers. Each throw site supplies its type and diagnostic.
[[noreturn]] void uncaught_throw(uint32_t site, const char* type, std::string_view what);

// The end of the process at a fatal error of the C runtime's (_amsg_exit,
// 0x0064caf8): its number and its message, which the original shows before
// it exits with 255.
[[noreturn]] void runtime_error(uint32_t number, std::string_view message);

} // namespace platform::process

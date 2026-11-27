// Windows host calls for HLE code that can't include <windows.h>, whose
// macros and names clash with the HLE's own definitions of the Win32 API.
#pragma once

#ifdef _WIN32

#include <cstddef>
#include <string>

namespace platform::sync::win32 {

// Starts a detached thread with a stack of `stack_bytes`; false if it can't.
bool start_thread(std::size_t stack_bytes, void (*fn)(void*), void* arg);

// Holds the session-wide name `name` for this process: a handle to release
// with release_name, or nullptr if another process holds it.
void* hold_name(const std::string& name);
void release_name(void* held);

} // namespace platform::sync::win32

#endif

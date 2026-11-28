// Windows host calls, kept apart so that <windows.h>'s macros reach no
// other platform file.
#pragma once

#ifdef _WIN32

#include <cstddef>
#include <string>

namespace platform::win32 {

// Starts a detached thread with a stack of `stack_bytes`; false if it can't.
bool start_thread(std::size_t stack_bytes, void (*fn)(void*), void* arg);

// Holds the session-wide name `name` for this process: a handle to release
// with release_name, or nullptr if another process holds it.
void* hold_name(const std::string& name);
void release_name(void* held);

} // namespace platform::win32

#endif

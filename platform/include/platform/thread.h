// Host threads with a stack size of their own: platform defaults differ
// (8 MiB on Linux, 512 KiB on macOS), and game code run on a thread needs
// the same depth wherever it runs.
#pragma once

#include <cstddef>
#include <functional>

namespace platform::thread {

// Runs `fn` on a new detached thread with a stack of `stack_bytes`.
void start(std::size_t stack_bytes, std::function<void()> fn);

} // namespace platform::thread

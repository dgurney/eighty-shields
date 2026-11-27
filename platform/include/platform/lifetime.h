#pragma once

#include <cstdint>
#include <functional>

namespace platform::lifetime {
// Immediately ends the process after the calling runtime has finished its own cleanup.
void terminate(uint32_t status);

// Use the host's static-object lifetime for game destructors. Start before
// constructing game objects; the final host callback flushes streams and
// hands the exit status to the runtime after their destructors have run.
void start();
using Destructor = std::function<void()>;
int on_exit(Destructor callback);
[[noreturn]] void exit(uint32_t status);

} // namespace platform::lifetime

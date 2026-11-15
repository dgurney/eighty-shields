#pragma once

#include <cstdint>

namespace platform::lifetime {

// Use the host's static-object lifetime for guest callbacks. Start before
// constructing game objects; the final host callback flushes streams and
// hands the exit status to the runtime after their destructors have run.
void start();
int on_exit(uint32_t callback);
[[noreturn]] void exit(uint32_t status);

} // namespace platform::lifetime

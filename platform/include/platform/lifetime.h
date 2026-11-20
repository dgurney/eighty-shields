#pragma once

#include <cstdint>

namespace rc { struct Cpu; }
namespace platform::lifetime {
// Immediately ends the process after the calling runtime has finished its own cleanup.
void terminate(rc::Cpu& c, uint32_t status);

// Use the host's static-object lifetime for guest callbacks. Start before
// constructing game objects; the final host callback flushes streams and
// hands the exit status to the runtime after their destructors have run.
void start();
int on_exit(uint32_t callback);
[[noreturn]] void exit(uint32_t status);

} // namespace platform::lifetime

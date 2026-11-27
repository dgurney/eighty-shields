#pragma once

#include <cstdint>
#include <functional>

namespace rc { struct Cpu; }
namespace platform::lifetime {
// Immediately ends the process after the calling runtime has finished its own cleanup.
void terminate(rc::Cpu& c, uint32_t status);

// Use the host's static-object lifetime for game destructors. Start before
// constructing game objects; the final host callback flushes streams and
// hands the exit status to the runtime after their destructors have run.
void start(rc::Cpu& c);
using Destructor = std::function<void(rc::Cpu&)>;
int on_exit(Destructor callback);
[[noreturn]] void exit(uint32_t status);

} // namespace platform::lifetime

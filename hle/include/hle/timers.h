// Multimedia timers (timeSetEvent) in deterministic mode, where they fire on
// the main thread while it pumps messages instead of on their own threads.
#pragma once

#include <cstdint>

namespace hle::timers {

void run_due();         // main thread, from the message pump
uint64_t next_due_us(); // UINT64_MAX if none

} // namespace hle::timers

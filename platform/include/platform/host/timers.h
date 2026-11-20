// Multimedia timers (timeSetEvent) in deterministic mode, where they fire on
// the main thread while it pumps messages instead of on their own threads.
#pragma once

#include <cstdint>

namespace platform::clock { struct Calendar; }

namespace platform::host {
void write_systemtime(uint32_t dest, const clock::Calendar& calendar);
uint32_t start_callback_timer(uint32_t interval, uint32_t proc, uint32_t user, uint32_t flags);
}

namespace platform::host::timers {

void run_due();         // main thread, from the message pump
uint64_t next_due_us(); // UINT64_MAX if none

} // namespace platform::host::timers

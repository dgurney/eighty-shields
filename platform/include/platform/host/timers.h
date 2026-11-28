// The host's clocks, and threaded timers (platform::timer::Firing::threaded),
// which in deterministic mode fire on the window's thread while it takes in
// the host's events instead of on their own threads.
#pragma once

#include "platform/timer.h"

#include <cstdint>

namespace platform::host {
uint64_t ticks_ms(); // monotonic milliseconds since startup
uint32_t tick_count(); // milliseconds(), without a clock query

uint32_t start_threaded_timer(uint32_t interval, bool periodic, timer::Callback callback);
bool cancel_threaded_timer(uint32_t id);
}

namespace platform::host::timers {

void run_due();         // the window's thread, from the host's events' pump
uint64_t next_due_us(); // UINT64_MAX if none

} // namespace platform::host::timers

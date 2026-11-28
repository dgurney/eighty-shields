// The host's clocks, and multimedia timers (timeSetEvent) in deterministic
// mode, where they fire on the main thread while it pumps messages instead
// of on their own threads.
#pragma once

#include <cstdint>
#include <functional>

namespace platform::host {
uint64_t ticks_ms(); // monotonic milliseconds since startup
uint32_t tick_count(); // GetTickCount's value, also used for message times

using TimerAction = std::function<void(uint32_t)>;
uint32_t start_callback_timer(uint32_t interval, bool periodic, TimerAction action);
}

namespace platform::host::timers {

void run_due();         // main thread, from the message pump
uint64_t next_due_us(); // UINT64_MAX if none

} // namespace platform::host::timers

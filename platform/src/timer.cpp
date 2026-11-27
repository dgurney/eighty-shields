// KERNEL32/WINMM: clocks and calendar time.

#include "platform/clock.h"
#include "platform/host/guest.h"
#include "platform/host/rounds.h"
#include "platform/timer.h"
#include "platform/host/timers.h"

#include "platform/log.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <thread>

namespace platform::host {

// Windows' tick counters start at boot; start ours at an arbitrary non-zero
// value so code that treats 0 as "unset" behaves.
constexpr uint32_t kTickBase = 1000000;

uint32_t tick_count() { return static_cast<uint32_t>(ticks_ms() + kTickBase); }

} // namespace platform::host

namespace platform::timer {

int64_t frequency(rc::Cpu&) { return 10000000; }

// Ticks of 100 ns, strictly increasing. jgl seeds a palette's serial number
// from the counter on every palette change and rebuilds the palette's colour
// tables only when the serial changes. The game makes a temporary palette for
// each map border edge: the default grey ramp, then the civilization's colours.
// Two reads of the same count leave the grey tables in place, and the edge is
// drawn grey. On the hardware of the time the two reads were always ticks
// apart; the remaster is fast enough to make them coincide.
int64_t counter(rc::Cpu&) {
	static std::atomic<uint64_t> last{0};
	platform::clock::on_query();
	uint64_t v = platform::clock::now_ns() / 100 + 10000000ull * 3600;
	uint64_t prev = last.load();
	do {
		v = std::max(v, prev + 1);
	} while (!last.compare_exchange_weak(prev, v));
	platform::host::rounds::untimed_reading();
	return static_cast<int64_t>(v);
}

uint32_t ticks(rc::Cpu& c) { return milliseconds(c); }

clock::Calendar local_time(rc::Cpu&) {
	const auto time = clock::calendar(true);
	platform::host::rounds::untimed_reading();
	return time;
}

uint32_t milliseconds(rc::Cpu&) {
	platform::clock::on_query();
	const uint32_t now = platform::host::tick_count();
	platform::host::rounds::reading(now);
	return now;
}

void wait_until(rc::Cpu&, Spin spin, uint32_t due) {
	// CIV3R_WAITS=spin: the original's spin, for bisecting a difference and
	// for comparing the processor time.
	static const bool spin_on = [] {
		const char* v = std::getenv("CIV3R_WAITS");
		const bool on = v && std::strcmp(v, "spin") == 0;
		if (on) PLATFORM_INFO("CIV3R_WAITS=spin: the waits in place of the original's spins return at once");
		return on;
	}();
	if (spin_on) return;
	// What milliseconds() reads now, without a query (tick_count's, of one
	// read of the clock), and how far ahead of it the due is.
	const uint64_t now_us = platform::clock::now_us(), now_ms = now_us / 1000;
	const uint32_t now = static_cast<uint32_t>(now_ms + platform::host::kTickBase);
	const int32_t ahead = static_cast<int32_t>(due - now);
	const uint64_t due_us = (now_ms + static_cast<uint64_t>(ahead)) * 1000;
	if (platform::clock::deterministic()) {
		if (ahead <= 0) {
			char what[128];
			std::snprintf(what, sizeof what, "wait_until: the due %08x is not ahead of the clock's %08x", due, now);
			platform::fatal("clock wait %#x: %s", spin.address(), what);
		}
		platform::clock::skip_queries_until_us(due_us);
		return;
	}
	if (ahead > 0) std::this_thread::sleep_for(std::chrono::microseconds(due_us - now_us));
}

} // namespace platform::timer

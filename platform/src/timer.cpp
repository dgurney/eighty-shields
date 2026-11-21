// KERNEL32/WINMM: clocks and calendar time.

#include "platform/clock.h"
#include "platform/host/guest.h"
#include "platform/host/rounds.h"
#include "platform/timer.h"
#include "platform/host/timers.h"

#include "rc/log.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <thread>

namespace platform::host {

void write_systemtime(uint32_t p, const platform::clock::Calendar& calendar) {
	const std::tm& t = calendar.fields;
	wr16(p + 0, static_cast<uint16_t>(t.tm_year + 1900));
	wr16(p + 2, static_cast<uint16_t>(t.tm_mon + 1));
	wr16(p + 4, static_cast<uint16_t>(t.tm_wday));
	wr16(p + 6, static_cast<uint16_t>(t.tm_mday));
	wr16(p + 8, static_cast<uint16_t>(t.tm_hour));
	wr16(p + 10, static_cast<uint16_t>(t.tm_min));
	wr16(p + 12, static_cast<uint16_t>(t.tm_sec));
	wr16(p + 14, calendar.milliseconds);
}

// Windows' tick counters start at boot; start ours at an arbitrary non-zero
// value so code that treats 0 as "unset" behaves.
constexpr uint32_t kTickBase = 1000000;

uint32_t tick_count() { return static_cast<uint32_t>(ticks_ms() + kTickBase); }

} // namespace platform::host

namespace platform::timer {

uint32_t frequency(rc::Cpu& c, uint32_t dest) {
	rc::wr32(c.mem, dest, 10000000);
	rc::wr32(c.mem, dest + 4, 0);
	return 1;
}

// Ticks of 100 ns, strictly increasing. jgl seeds a palette's serial number
// from the counter on every palette change and rebuilds the palette's colour
// tables only when the serial changes. The game makes a temporary palette for
// each map border edge: the default grey ramp, then the civilization's colours.
// Two reads of the same count leave the grey tables in place, and the edge is
// drawn grey. On the hardware of the time the two reads were always ticks
// apart; the recompiled code is fast enough to make them coincide.
uint32_t counter(rc::Cpu& c, uint32_t dest) {
	static std::atomic<uint64_t> last{0};
	platform::clock::on_query();
	uint64_t v = platform::clock::now_ns() / 100 + 10000000ull * 3600;
	uint64_t prev = last.load();
	do {
		v = std::max(v, prev + 1);
	} while (!last.compare_exchange_weak(prev, v));
	rc::wr32(c.mem, dest, static_cast<uint32_t>(v));
	rc::wr32(c.mem, dest + 4, static_cast<uint32_t>(v >> 32));
	platform::host::rounds::untimed_reading();
	return 1;
}

uint32_t ticks(rc::Cpu& c) { return milliseconds(c); }

void local_time(rc::Cpu&, uint32_t dest) {
	platform::host::write_systemtime(dest, platform::clock::calendar(true));
	platform::host::rounds::untimed_reading();
}

uint32_t milliseconds(rc::Cpu&) {
	platform::clock::on_query();
	const uint32_t now = platform::host::tick_count();
	platform::host::rounds::reading(now);
	return now;
}

void wait_until(rc::Cpu& c, Spin spin, uint32_t due) {
	// CIV3R_WAITS=spin: the original's spin, for bisecting a difference and
	// for comparing the processor time.
	static const bool spin_on = [] {
		const char* v = std::getenv("CIV3R_WAITS");
		const bool on = v && std::strcmp(v, "spin") == 0;
		if (on) RC_INFO("CIV3R_WAITS=spin: the waits in place of the original's spins return at once");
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
			rc::trap(c, spin.address(), what);
		}
		platform::clock::skip_queries_until_us(due_us);
		return;
	}
	if (ahead > 0) std::this_thread::sleep_for(std::chrono::microseconds(due_us - now_us));
}

} // namespace platform::timer

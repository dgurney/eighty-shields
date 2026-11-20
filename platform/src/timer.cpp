// KERNEL32/WINMM: clocks and calendar time.

#include "platform/clock.h"
#include "platform/host/guest.h"
#include "platform/timer.h"
#include "platform/host/timers.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>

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
	return 1;
}

uint32_t ticks(rc::Cpu& c) { return milliseconds(c); }

void local_time(rc::Cpu&, uint32_t dest) {
	platform::host::write_systemtime(dest, platform::clock::calendar(true));
}

uint32_t milliseconds(rc::Cpu&) {
	platform::clock::on_query();
	return platform::host::tick_count();
}

} // namespace platform::timer

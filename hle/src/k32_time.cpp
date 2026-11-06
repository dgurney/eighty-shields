// KERNEL32/WINMM: clocks and calendar time.

#include "hle/clock.h"
#include "hle/hle.h"
#include "platform/timer.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <ctime>

namespace hle {

namespace {

#ifdef _WIN32
// The UCRT's versions take their arguments the other way round.
void gmtime_r(const std::time_t* t, std::tm* out) { gmtime_s(out, t); }
#endif

uint64_t now_filetime() { return static_cast<uint64_t>(clock::unix_now_us() * 10) + 116444736000000000ull; }

void write_systemtime(uint32_t p, const std::tm& t, uint32_t ms) {
	wr16(p + 0, static_cast<uint16_t>(t.tm_year + 1900));
	wr16(p + 2, static_cast<uint16_t>(t.tm_mon + 1));
	wr16(p + 4, static_cast<uint16_t>(t.tm_wday));
	wr16(p + 6, static_cast<uint16_t>(t.tm_mday));
	wr16(p + 8, static_cast<uint16_t>(t.tm_hour));
	wr16(p + 10, static_cast<uint16_t>(t.tm_min));
	wr16(p + 12, static_cast<uint16_t>(t.tm_sec));
	wr16(p + 14, static_cast<uint16_t>(ms));
}

int64_t utc_offset_seconds() {
	if (clock::deterministic()) return 0;
	const std::time_t t = std::time(nullptr);
	std::tm lt;
#ifdef _WIN32
	// No tm_gmtoff: the local time read as UTC is ahead of UTC by the offset.
	localtime_s(&lt, &t);
	return static_cast<int64_t>(_mkgmtime(&lt) - t);
#else
	localtime_r(&t, &lt);
	return lt.tm_gmtoff;
#endif
}

} // namespace

// Windows' tick counters start at boot; start ours at an arbitrary non-zero
// value so code that treats 0 as "unset" behaves.
constexpr uint32_t kTickBase = 1000000;

uint32_t tick_count() { return static_cast<uint32_t>(ticks_ms() + kTickBase); }

HLE_API("kernel32", GetTickCount, 0) {
	clock::on_query();
	return tick_count();
}
HLE_API("winmm", timeGetTime, 0) { return platform::timer::milliseconds(c); }

HLE_API("kernel32", QueryPerformanceFrequency, 1) {
	wr32(A(0), 10000000);
	wr32(A(0) + 4, 0);
	return 1;
}

// Ticks of 100 ns, strictly increasing. jgl seeds a palette's serial number
// from the counter on every palette change and rebuilds the palette's colour
// tables only when the serial changes. The game makes a temporary palette for
// each map border edge: the default grey ramp, then the civilization's colours.
// Two reads of the same count leave the grey tables in place, and the edge is
// drawn grey. On the hardware of the time the two reads were always ticks
// apart; the recompiled code is fast enough to make them coincide.
HLE_API("kernel32", QueryPerformanceCounter, 1) {
	static std::atomic<uint64_t> last{0};
	clock::on_query();
	uint64_t v = clock::now_ns() / 100 + 10000000ull * 3600;
	uint64_t prev = last.load();
	do {
		v = std::max(v, prev + 1);
	} while (!last.compare_exchange_weak(prev, v));
	wr32(A(0), static_cast<uint32_t>(v));
	wr32(A(0) + 4, static_cast<uint32_t>(v >> 32));
	return 1;
}

HLE_API("kernel32", GetSystemTimeAsFileTime, 1) {
	const uint64_t ft = now_filetime();
	wr32(A(0), static_cast<uint32_t>(ft));
	wr32(A(0) + 4, static_cast<uint32_t>(ft >> 32));
	return 0;
}

HLE_API("kernel32", GetLocalTime, 1) {
	const int64_t us = clock::unix_now_us();
	const std::time_t t = static_cast<std::time_t>(us / 1000000) + utc_offset_seconds();
	std::tm lt;
	gmtime_r(&t, &lt);
	write_systemtime(A(0), lt, static_cast<uint32_t>((us / 1000) % 1000));
	return 0;
}

HLE_API("kernel32", GetSystemTime, 1) {
	const int64_t us = clock::unix_now_us();
	const std::time_t t = static_cast<std::time_t>(us / 1000000);
	std::tm ut;
	gmtime_r(&t, &ut);
	write_systemtime(A(0), ut, static_cast<uint32_t>((us / 1000) % 1000));
	return 0;
}

HLE_API("kernel32", FileTimeToLocalFileTime, 2) {
	const uint64_t ft = rd32(A(0)) | (static_cast<uint64_t>(rd32(A(0) + 4)) << 32);
	const uint64_t lt = ft + static_cast<uint64_t>(utc_offset_seconds() * 10000000);
	wr32(A(1), static_cast<uint32_t>(lt));
	wr32(A(1) + 4, static_cast<uint32_t>(lt >> 32));
	return 1;
}

HLE_API("kernel32", FileTimeToSystemTime, 2) {
	const uint64_t ft = rd32(A(0)) | (static_cast<uint64_t>(rd32(A(0) + 4)) << 32);
	const int64_t unix100 = static_cast<int64_t>(ft) - 116444736000000000ll;
	const std::time_t t = static_cast<std::time_t>(unix100 / 10000000);
	std::tm ut;
	gmtime_r(&t, &ut);
	write_systemtime(A(1), ut, static_cast<uint32_t>((unix100 / 10000) % 1000));
	return 1;
}

HLE_API("kernel32", GetTimeZoneInformation, 1) {
	const uint32_t p = A(0);
	std::memset(gw(p, 172), 0, 172);
	wr32(p, static_cast<uint32_t>(-utc_offset_seconds() / 60)); // Bias, minutes
	return 0; // TIME_ZONE_ID_UNKNOWN
}

} // namespace hle

namespace platform::timer {

uint32_t milliseconds(rc::Cpu&) {
	hle::clock::on_query();
	return hle::tick_count();
}

} // namespace platform::timer

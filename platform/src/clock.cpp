#include "platform/timer.h"
#include "platform/clock.h"
#include "platform/host/rounds.h"

#include "rc/runtime.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace platform::clock {

namespace {

const auto g_t0 = std::chrono::steady_clock::now();
std::atomic<uint64_t> g_virtual_us{0};
// Each time query advances the virtual clock by this much.
constexpr uint64_t kQueryStepUs = 10;
// Calendar date presented in deterministic mode: 2026-01-01 12:00:00 UTC.
constexpr int64_t kVirtualEpochUnixUs = 1767268800ll * 1000000;

bool init_deterministic() {
	const char* v = std::getenv("CIV3R_DETERMINISTIC");
	const bool on = v && std::strcmp(v, "0") != 0;
	if (on) {
		RC_INFO("deterministic mode: virtual clock, timers on the main thread");
		rc::set_rdtsc_source([] {
			on_query();
			return now_us() * 1000;
		});
	}
	return on;
}

int64_t host_us() {
	return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - g_t0).count();
}

// Holds the virtual clock back to the host's. Time the virtual clock fell
// behind (a long AI turn) is not made up for afterwards by running faster.
void pace() {
	static std::atomic<int64_t> offset{INT64_MIN}; // host minus virtual time
	const int64_t host = host_us(), virt = static_cast<int64_t>(g_virtual_us.load()), off = offset;
	if (host - virt >= off) {
		offset = host - virt;
		return;
	}
	const int64_t ahead = virt + off - host;
	// A sleep takes a millisecond on some hosts however short it is.
	if (ahead >= 1000) std::this_thread::sleep_for(std::chrono::microseconds(ahead));
}

} // namespace

bool deterministic() {
	static const bool on = init_deterministic();
	return on;
}

bool watching() {
	static const bool on = [] {
		const char* v = std::getenv("CIV3R_WATCH");
		const bool w = deterministic() && v && std::strcmp(v, "0") != 0;
		if (w) RC_INFO("watch mode: the virtual clock keeps to the host's, and the sound plays");
		return w;
	}();
	return on;
}

uint64_t now_us() {
	if (deterministic()) return g_virtual_us.load();
	return static_cast<uint64_t>(host_us());
}

uint64_t now_ns() {
	if (deterministic()) return g_virtual_us.load() * 1000;
	return static_cast<uint64_t>(
		std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - g_t0).count());
}

void on_query() {
	if (!deterministic()) return;
	g_virtual_us += kQueryStepUs;
	// Loops that poll the time until it has passed.
	if (watching()) pace();
}

void advance_us(uint64_t us) {
	if (!deterministic()) return;
	g_virtual_us += us;
	if (watching()) pace();
}

void skip_queries_until_us(uint64_t due_us) {
	if (!deterministic()) return;
	advance_us(queries_before(g_virtual_us.load(), due_us, kQueryStepUs) * kQueryStepUs);
}

int64_t unix_now_us() {
	if (deterministic()) return kVirtualEpochUnixUs + static_cast<int64_t>(now_us());
	return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

int64_t utc_offset_seconds() {
	if (deterministic()) return 0;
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

Calendar calendar_fields(int64_t seconds, uint16_t milliseconds) {
	const auto t = static_cast<std::time_t>(seconds);
	Calendar out{};
#ifdef _WIN32
	gmtime_s(&out.fields, &t);
#else
	gmtime_r(&t, &out.fields);
#endif
	out.milliseconds = milliseconds;
	return out;
}

Calendar calendar(bool local) {
	const int64_t us = unix_now_us();
	return calendar_fields(us / 1000000 + (local ? utc_offset_seconds() : 0), static_cast<uint16_t>((us / 1000) % 1000));
}

} // namespace platform::clock

namespace platform::timer {
void sleep(rc::Cpu&, uint32_t ms) {
	platform::host::rounds::effect("timer::sleep");
	if (platform::clock::deterministic()) {
		platform::clock::advance_us(ms ? ms * 1000ull : 100);
		return;
	}
	if (ms == 0) std::this_thread::yield();
	else std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

} // namespace platform::timer

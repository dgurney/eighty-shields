#include "hle/clock.h"

#include "rc/runtime.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace hle::clock {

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

int64_t unix_now_us() {
	if (deterministic()) return kVirtualEpochUnixUs + static_cast<int64_t>(now_us());
	return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

} // namespace hle::clock

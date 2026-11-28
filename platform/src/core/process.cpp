// The process's services: GUIDs, the debugger's output, and fatal errors.

#include "platform/log.h"
#include "platform/lifetime.h"
#include "platform/clock.h"
#include "platform/process.h"

#include <cstdlib>
#include <mutex>
#include <random>
#include <string>

namespace platform::process {

void debug_output(const char* text) {
	std::string s = text ? text : "";
	while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
	if (!s.empty()) PLATFORM_INFO("OutputDebugStringA: %s", s.c_str());
}

void make_guid(std::span<uint8_t, 16> destination) {
	static std::mutex mutex;
	static std::mt19937 rng{platform::clock::deterministic() ? 0x43495633u : std::random_device{}()};
	std::lock_guard lock(mutex);
	for (size_t i = 0; i < destination.size(); i += 4) {
		const uint32_t word = rng();
		for (size_t j = 0; j < 4; ++j) destination[i + j] = static_cast<uint8_t>(word >> (8 * j));
	}
}

void uncaught_throw(uint32_t site, const char* type, std::string_view what) {
	platform::fatal("Uncaught C++ exception at %08x: %s (%.*s)", site, type, static_cast<int>(what.size()), what.data());
}

void runtime_error(uint32_t number, std::string_view message) {
	const std::string text(message);
	PLATFORM_ERROR("C runtime error %u: %s", number, text.c_str());
	platform::lifetime::terminate(255);
	std::abort();
}

} // namespace platform::process

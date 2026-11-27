// KERNEL32: process, environment, modules, errors and diagnostics.

#include "platform/log.h"
#include "platform/lifetime.h"
#include "platform/clock.h"
#include "platform/host/guest.h"
#include "platform/objects.h"
#include "platform/vfs.h"
#include "platform/module.h"
#include "platform/process.h"
#include "platform/host/rounds.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <mutex>
#include <random>

namespace platform::host {
using namespace platform::sync;

namespace {
Paths g_paths;
} // namespace

const Paths& paths() { return g_paths; }
void set_paths(Paths p) { g_paths = std::move(p); }
uint64_t ticks_ms() { return platform::clock::now_us() / 1000; }

thread_local uint32_t thread_last_error{};
void set_last_error(uint32_t err) { thread_last_error = err; }
uint32_t last_error() { return thread_last_error; }

static void debug_output(const char* text) {
	std::string s = text ? text : "";
	while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
	if (!s.empty()) PLATFORM_INFO("OutputDebugStringA: %s", s.c_str());
}

} // namespace platform::host

namespace platform::process {

const char* command_line(rc::Cpu&) {
	static const std::string line = "\"" + std::string(platform::vfs::kInstallRoot) + "\\Conquests\\Civ3Conquests.exe\"";
	return line.c_str();
}
void debug_output(rc::Cpu&, const char* text) { platform::host::debug_output(text); }

uint32_t format_last_error(rc::Cpu&, char*, uint32_t) {
	platform::host::set_last_error(platform::host::ERROR_CALL_NOT_IMPLEMENTED);
	return 0;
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

void runtime_error(rc::Cpu& c, uint32_t number, std::string_view message) {
	const std::string text(message);
	PLATFORM_ERROR("C runtime error %u: %s", number, text.c_str());
	platform::lifetime::terminate(c, 255);
	std::abort();
}

} // namespace platform::process

namespace platform::module {

Handle game(rc::Cpu&) { return 0x400000; }

uint32_t file_name(char* buffer, uint32_t size) {
	if (!buffer || !size) return 0;
	const std::string path = std::string(platform::vfs::kInstallRoot) + "\\Conquests\\Civ3Conquests.exe";
	const auto count = std::min<size_t>(path.size(), size - 1);
	std::memcpy(buffer, path.data(), count);
	buffer[count] = 0;
	return static_cast<uint32_t>(count);
}

} // namespace platform::module

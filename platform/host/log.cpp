#include "platform/log.h"

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace platform {

namespace {
std::mutex g_log_lock;
std::atomic<LogLevel> g_level{LogLevel::info};
const auto g_start = std::chrono::steady_clock::now();
const char* const kNames[] = {"trace", "debug", "info", "warn", "error"};
LogSink g_sink = nullptr;
} // namespace

void set_log_level(LogLevel lvl) { g_level.store(lvl, std::memory_order_relaxed); }
bool log_enabled(LogLevel lvl) { return lvl >= log_level(); }
LogLevel log_level() { return g_level.load(std::memory_order_relaxed); }

void set_log_sink(LogSink sink) {
	std::lock_guard lk(g_log_lock);
	g_sink = sink;
}

void log(LogLevel lvl, const char* fmt, ...) {
	if (!log_enabled(lvl)) return;
	const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
	char buf[4096];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	std::lock_guard lk(g_log_lock);
	std::fprintf(stderr, "[%9.3f] %-5s %s\n", t, kNames[static_cast<int>(lvl)], buf);
	if (g_sink) g_sink(lvl, t, buf);
}

void fatal(const char* fmt, ...) {
	char buf[4096];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof buf, fmt, ap);
	va_end(ap);
	log(LogLevel::error, "fatal: %s", buf);
	std::fflush(stderr);
	std::abort();
}

} // namespace platform

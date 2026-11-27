#pragma once

namespace platform {

enum class LogLevel { trace, debug, info, warn, error };
void log(LogLevel lvl, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
#define PLATFORM_TRACE(...) ::platform::log(::platform::LogLevel::trace, __VA_ARGS__)
#define PLATFORM_DEBUG(...) ::platform::log(::platform::LogLevel::debug, __VA_ARGS__)
#define PLATFORM_INFO(...) ::platform::log(::platform::LogLevel::info, __VA_ARGS__)
#define PLATFORM_WARN(...) ::platform::log(::platform::LogLevel::warn, __VA_ARGS__)
#define PLATFORM_ERROR(...) ::platform::log(::platform::LogLevel::error, __VA_ARGS__)
void set_log_level(LogLevel lvl);
bool log_enabled(LogLevel lvl);
LogLevel log_level();
// Also hands each line that is logged, at its seconds since start, to `sink`
// (the debug overlay's log window); called with the log's lock held, from any
// thread. Null removes it.
using LogSink = void (*)(LogLevel lvl, double t, const char* text);
void set_log_sink(LogSink sink);
[[noreturn]] void fatal(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

} // namespace platform

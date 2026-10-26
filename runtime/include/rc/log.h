// The runtime's log, to stderr. Apart from the rest of rc/runtime.h, as
// hand-written game code (civ3/) uses it too, and also runs in the tester's
// driver, which links this and the guest CPU but none of the runtime's
// services.
#pragma once

namespace rc {

enum class LogLevel { trace, debug, info, warn, error };
void log(LogLevel lvl, const char* fmt, ...) __attribute__((format(printf, 2, 3)));
#define RC_TRACE(...) ::rc::log(::rc::LogLevel::trace, __VA_ARGS__)
#define RC_DEBUG(...) ::rc::log(::rc::LogLevel::debug, __VA_ARGS__)
#define RC_INFO(...) ::rc::log(::rc::LogLevel::info, __VA_ARGS__)
#define RC_WARN(...) ::rc::log(::rc::LogLevel::warn, __VA_ARGS__)
#define RC_ERROR(...) ::rc::log(::rc::LogLevel::error, __VA_ARGS__)
void set_log_level(LogLevel lvl);
bool log_enabled(LogLevel lvl);
LogLevel log_level();
// Also hands each line that is logged, at its seconds since start, to `sink`
// (the debug overlay's log window); called with the log's lock held, from any
// thread. Null removes it.
using LogSink = void (*)(LogLevel lvl, double t, const char* text);
void set_log_sink(LogSink sink);
[[noreturn]] void fatal(const char* fmt, ...) __attribute__((format(printf, 1, 2)));

} // namespace rc

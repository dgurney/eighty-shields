#include "civ3-core/src/bridge.rs.h"

#include "build_stamp.h"
#include "instance_lock.h"
#include "profile.h"
#include "platform/heap.h"
#include "platform/host/process.h"
#include "platform/host/rounds.h"
#include "platform/host/timers.h"
#include "platform/lifetime.h"
#include "platform/process.h"
#include "platform/stream.h"
#include "platform/thread.h"
#include "platform/version.h"
#include "platform/vfs.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace platform {
namespace {

rust::Slice<const uint8_t> bytes(std::string_view text) {
	return {reinterpret_cast<const uint8_t*>(text.data()), text.size()};
}

std::string overlay_path() {
	return vfs::overlay_active() ? vfs::overlay_dir().string() : std::string{};
}

clock::Calendar as_calendar(core_bridge::CalendarFields f) {
	clock::Calendar time{};
	time.fields.tm_year = f.year;
	time.fields.tm_mon = f.month;
	time.fields.tm_mday = f.day;
	time.fields.tm_hour = f.hour;
	time.fields.tm_min = f.minute;
	time.fields.tm_sec = f.second;
	time.fields.tm_wday = f.weekday;
	time.fields.tm_yday = f.yearday;
	time.milliseconds = f.milliseconds;
	return time;
}

std::string_view formatted(char (&buffer)[4096], const char* format, va_list args) {
	const int length = std::vsnprintf(buffer, sizeof buffer, format, args);
	if (length < 0) return {};
	return std::string_view(buffer);
}

// Start the host clock before the game enters main, including when logging
// and real time are first used much later.
const int clock_started = (core_bridge::initialize_clock(), 0);

} // namespace

namespace core_bridge {

void TimerCallback::tick(uint32_t id) const {
	host::rounds::game_code_ran();
	callback.tick(id, callback.user);
}

bool register_finish() { return std::atexit(finish_lifetime) == 0; }
bool register_destructor() { return std::atexit(destroy_last) == 0; }

void flush_streams() {
	stream::flush_all();
	std::fflush(nullptr);
}

#if defined(CIV3_COVERAGE) && defined(__clang__)
extern "C" int __llvm_profile_write_file(void);
#elif defined(CIV3_COVERAGE)
extern "C" void __gcov_dump(void);
#endif

void immediate_exit(uint32_t code) {
	std::fflush(stderr);
	// _Exit skips the coverage runtime's exit handlers.
#if defined(CIV3_COVERAGE) && defined(__clang__)
	__llvm_profile_write_file();
#elif defined(CIV3_COVERAGE)
	__gcov_dump();
#endif
	std::_Exit(static_cast<int>(code));
}

} // namespace core_bridge

void set_log_level(LogLevel level) { core_bridge::set_log_level(static_cast<uint8_t>(level)); }
bool log_enabled(LogLevel level) { return core_bridge::log_enabled(static_cast<uint8_t>(level)); }
LogLevel log_level() { return static_cast<LogLevel>(core_bridge::log_level()); }

void set_log_sink(LogSink sink) {
	core_bridge::set_log_sink(sink ? std::make_unique<core_bridge::Sink>(sink) : nullptr);
}

void log(LogLevel level, const char* format, ...) {
	if (!log_enabled(level)) return;
	char buffer[4096];
	va_list args;
	va_start(args, format);
	const auto message = formatted(buffer, format, args);
	va_end(args);
	core_bridge::log_message(static_cast<uint8_t>(level), bytes(message));
}

void fatal(const char* format, ...) {
	char buffer[4096];
	va_list args;
	va_start(args, format);
	const auto message = formatted(buffer, format, args);
	va_end(args);
	core_bridge::fatal_message(bytes(message));
	std::abort();
}

namespace clock {

bool deterministic() { return core_bridge::deterministic(); }
bool watching() { return core_bridge::watching(); }
uint64_t now_us() { return core_bridge::now_us(); }
uint64_t now_ns() { return core_bridge::now_ns(); }
void on_query() { core_bridge::on_query(); }
void advance_us(uint64_t us) { core_bridge::advance_us(us); }
void skip_queries_until_us(uint64_t due) { core_bridge::skip_queries_until_us(due); }
int64_t unix_now_us() { return core_bridge::unix_now_us(); }
int64_t utc_offset_seconds() { return core_bridge::utc_offset_seconds(); }
Calendar calendar_fields(int64_t seconds, uint16_t ms) { return as_calendar(core_bridge::calendar_fields(seconds, ms)); }
Calendar calendar(bool local) { return as_calendar(core_bridge::calendar(local)); }

} // namespace clock

namespace timer {

int64_t frequency() { return core_bridge::frequency(); }

int64_t counter() {
	const int64_t value = core_bridge::counter();
	host::rounds::untimed_reading();
	return value;
}

uint32_t milliseconds() {
	const uint32_t value = core_bridge::milliseconds();
	host::rounds::reading(value);
	return value;
}

uint32_t ticks() { return milliseconds(); }

clock::Calendar local_time() {
	const auto time = clock::calendar(true);
	host::rounds::untimed_reading();
	return time;
}

void sleep(uint32_t ms) {
	host::rounds::effect("timer::sleep");
	core_bridge::sleep(ms);
}

void wait_until(Spin spin, uint32_t due) { core_bridge::wait_until(spin.address(), due); }

} // namespace timer

namespace host {

uint32_t current_thread_id() { return core_bridge::current_thread_id(); }
uint32_t attach_thread_id() { return core_bridge::attach_thread_id(); }
void detach_thread_id() { core_bridge::detach_thread_id(); }

void at_process_exit(void (*cleanup)()) {
	core_bridge::at_process_exit(std::make_unique<core_bridge::Job>(cleanup));
}

void process_exit(uint32_t code) {
	core_bridge::process_exit(code);
	std::abort();
}

uint64_t ticks_ms() { return core_bridge::ticks_ms(); }
uint32_t tick_count() { return core_bridge::tick_count(); }

uint32_t start_threaded_timer(uint32_t interval, bool periodic, timer::Callback callback) {
	return core_bridge::start_threaded_timer(interval, periodic, std::make_unique<core_bridge::TimerCallback>(callback));
}

bool cancel_threaded_timer(uint32_t id) { return core_bridge::cancel_threaded_timer(id); }

namespace timers {
void run_due() { core_bridge::run_due(); }
uint64_t next_due_us() { return core_bridge::next_due_us(); }
} // namespace timers

namespace profile {
uint64_t stamp() { return core_bridge::profile_stamp(); }
void interval(Phase phase, uint64_t start) { core_bridge::profile_interval(static_cast<uint8_t>(phase), start); }
void write() { core_bridge::profile_write(); }
Span::Span(Phase phase) : phase_(phase), start_(core_bridge::profile_begin_span(outer_children_)) {}
Span::~Span() { core_bridge::profile_end_span(static_cast<uint8_t>(phase_), start_, outer_children_); }
} // namespace profile

} // namespace host

namespace thread {

void start(size_t stack_bytes, std::function<void()> job) {
	core_bridge::start_thread(stack_bytes, std::make_unique<core_bridge::Job>(std::move(job)));
}

} // namespace thread

namespace lifetime {

void start() { core_bridge::start_lifetime(); }

int on_exit(Destructor callback) {
	return core_bridge::on_exit(std::make_unique<core_bridge::Job>([callback = std::move(callback)] {
		host::rounds::game_code_ran();
		callback();
	}));
}

void terminate(uint32_t status) { host::process_exit(status); }

void exit(uint32_t status) {
	core_bridge::exit(status);
	std::abort();
}

} // namespace lifetime

namespace process {

bool acquire_instance_lock(std::string_view name) {
	return core_bridge::acquire_instance_lock(bytes(name), bytes(overlay_path()));
}

void release_instance_lock() { core_bridge::release_instance_lock(); }

#ifndef _WIN32
int instance_lock_descriptor() { return core_bridge::instance_lock_descriptor(); }
void move_instance_lock() { core_bridge::move_instance_lock(bytes(overlay_path())); }
void release_instance_lock_for_exit() { core_bridge::release_instance_lock_for_exit(); }
#endif

void make_guid(std::span<uint8_t, 16> destination) {
	const auto guid = core_bridge::make_guid();
	std::copy(guid.begin(), guid.end(), destination.begin());
}

void debug_output(const char* text) {
	if (text) core_bridge::debug_output(bytes(text));
}

void uncaught_throw(uint32_t site, const char* type, std::string_view what) {
	core_bridge::uncaught_throw(site, bytes(type), bytes(what));
	std::abort();
}

void runtime_error(uint32_t number, std::string_view message) {
	core_bridge::runtime_error(number, bytes(message));
	std::abort();
}

} // namespace process

namespace heap {

void* allocate(size_t bytes) { return core_bridge::heap_allocate(bytes); }

void* reallocate(void* block, size_t bytes) {
	return core_bridge::heap_reallocate(reinterpret_cast<uintptr_t>(block), bytes);
}

void release(void* block) { core_bridge::heap_release(reinterpret_cast<uintptr_t>(block)); }
size_t size(const void* block) { return core_bridge::heap_size(reinterpret_cast<uintptr_t>(block)); }
size_t available(const void* pointer) { return core_bridge::heap_available(reinterpret_cast<uintptr_t>(pointer)); }
void visit_blocks(const Visitor& visit) { core_bridge::heap_visit(core_bridge::BlockVisitor{visit}); }

Usage usage() {
	const auto [blocks, bytes] = core_bridge::heap_usage();
	return {blocks, bytes};
}

} // namespace heap

namespace version {

std::string_view commit_hash() { return build_stamp::commit_hash(); }

std::string_view title_suffix() {
	const auto hash = commit_hash();
	const auto suffix = core_bridge::title_suffix(rust::Str(hash.data(), hash.size()));
	return {suffix.data(), suffix.size()};
}

} // namespace version

} // namespace platform

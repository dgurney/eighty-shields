#pragma once

#include "platform/log.h"
#include "platform/timer.h"
#include "rust/cxx.h"

#include <functional>
#include <string>

#if defined(__clang__)
#if __has_feature(memory_sanitizer)
#include <sanitizer/msan_interface.h>
#endif
#endif

namespace platform::core_bridge {

struct Job {
	std::function<void()> callback;
	void run() const { callback(); }
};

struct TimerCallback {
	timer::Callback callback;
	void tick(uint32_t id) const;
};

struct Sink {
	LogSink callback;
	void emit(uint8_t level, double time, rust::Slice<const uint8_t> text) const {
		const std::string message(reinterpret_cast<const char*>(text.data()), text.size());
		callback(static_cast<LogLevel>(level), time, message.c_str());
	}
};

struct BlockVisitor {
	const std::function<void(const void*, size_t)>& callback;
	void visit(const uint8_t* block, size_t bytes) const { callback(block, bytes); }
};

bool register_finish();
bool register_destructor();
void flush_streams();
[[noreturn]] void immediate_exit(uint32_t code);
inline void mark_new_heap_bytes([[maybe_unused]] uint8_t* block, [[maybe_unused]] size_t bytes) {
#if defined(__clang__)
#if __has_feature(memory_sanitizer)
	// Physically zeroed bytes still represent unset game memory to MSan.
	__msan_allocated_memory(block, bytes);
#endif
#endif
}

} // namespace platform::core_bridge

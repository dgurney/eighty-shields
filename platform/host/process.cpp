#include "platform/host/process.h"
#include "platform/log.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>

namespace platform::host {
namespace {
thread_local uint32_t thread_id = 0;
std::atomic<uint32_t> next_id{0x100};
std::mutex g_exit_lock;
std::vector<void (*)()> g_exit_fns;
} // namespace

uint32_t current_thread_id() { return thread_id; }

uint32_t attach_thread_id() {
	if (!thread_id) thread_id = next_id.fetch_add(4, std::memory_order_relaxed);
	return thread_id;
}

void detach_thread_id() { thread_id = 0; }

#if defined(CIV3_COVERAGE) && defined(__clang__)
extern "C" int __llvm_profile_write_file(void);
#elif defined(CIV3_COVERAGE)
extern "C" void __gcov_dump(void);
#endif

void at_process_exit(void (*fn)()) {
	std::lock_guard lk(g_exit_lock);
	g_exit_fns.push_back(fn);
}

void process_exit(uint32_t code) {
	PLATFORM_INFO("process exit, code %u", code);
	{
		std::lock_guard lk(g_exit_lock);
		for (auto fn : g_exit_fns) fn();
	}
	std::fflush(stderr);
	// _Exit skips the coverage runtime's exit handlers.
#if defined(CIV3_COVERAGE) && defined(__clang__)
	__llvm_profile_write_file();
#elif defined(CIV3_COVERAGE)
	__gcov_dump();
#endif
	std::_Exit(static_cast<int>(code));
}


} // namespace platform::host

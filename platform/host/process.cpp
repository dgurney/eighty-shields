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
#ifdef CIV3_SHADOW
void (*g_copy_ended)(uint32_t code) = nullptr;
#endif
} // namespace

uint32_t current_thread_id() { return thread_id; }

uint32_t attach_thread_id() {
	if (!thread_id) thread_id = next_id.fetch_add(4, std::memory_order_relaxed);
	return thread_id;
}

void detach_thread_id() { thread_id = 0; }

// The instrumented build of profile-guided optimisation (CIV3_PGO_GENERATE,
// CMakeLists.txt) writes its profile at exit, which _Exit skips: process_exit
// writes it first. On Linux the writers are weak, null in every other build,
// and the call is in every build, because GCC refuses a profile of a function
// whose code differs from the one it reads it into; Clang only ignores that
// function's profile, so elsewhere the call is in the instrumented build alone.
#if defined(__linux__)
extern "C" int __llvm_profile_write_file(void) __attribute__((weak));
extern "C" void __gcov_dump(void) __attribute__((weak));
static void write_profile() {
	if (__llvm_profile_write_file) __llvm_profile_write_file();
	if (__gcov_dump) __gcov_dump();
}
#elif defined(CIV3_PGO_GENERATE) && defined(__clang__)
extern "C" int __llvm_profile_write_file(void);
static void write_profile() { __llvm_profile_write_file(); }
#else
static void write_profile() {}
#endif

void at_process_exit(void (*fn)()) {
	std::lock_guard lk(g_exit_lock);
	g_exit_fns.push_back(fn);
}

void process_exit(uint32_t code) {
#ifdef CIV3_SHADOW
	if (g_copy_ended) g_copy_ended(code);
#endif
	PLATFORM_INFO("process exit, code %u", code);
	{
		std::lock_guard lk(g_exit_lock);
		for (auto fn : g_exit_fns) fn();
	}
	std::fflush(stderr);
	write_profile();
	std::_Exit(static_cast<int>(code));
}

#ifdef CIV3_SHADOW
bool in_shadow_copy() { return g_copy_ended != nullptr; }

void enter_shadow_copy(void (*ended)(uint32_t code)) { g_copy_ended = ended; }
#endif

} // namespace platform::host

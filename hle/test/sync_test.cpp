// Checks of the critical section APIs (hle/src/k32_sync.cpp), called the way
// guest code calls them. Run with `ctest --test-dir build`.

#include "rc/runtime.h"

#include <cstdio>
#include <cstdlib>
#include <future>
#include <initializer_list>
#include <memory>
#include <thread>

static int g_fail = 0;
#define CHECK(cond)                                              \
	do {                                                         \
		if (!(cond)) {                                           \
			++g_fail;                                            \
			std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
		}                                                        \
	} while (0)

// Calls a kernel32 API on the calling thread's guest stack.
static uint32_t api(const char* name, std::initializer_list<uint32_t> args) {
	rc::Cpu& c = rc::current_thread()->cpu;
	const rc::HostFn fn = rc::find_api("kernel32", name);
	if (!fn) rc::fatal("kernel32!%s is not implemented", name);
	const uint32_t esp = c.esp;
	c.esp -= 4 + 4 * static_cast<uint32_t>(args.size());
	uint32_t at = c.esp + 4;
	for (const uint32_t a : args) {
		rc::wr32(c.mem, at, a);
		at += 4;
	}
	fn(c);
	if (c.esp != esp) rc::fatal("kernel32!%s popped the wrong number of arguments", name);
	return c.eax;
}

static uint32_t mutex_index(uint32_t cs) { return rc::rd32(rc::mem(), cs + 0x10); }

// Enters `cs` on a new guest thread, which then keeps it until `release` is
// set and exits without leaving it.
struct Holder {
	std::promise<void> entered, release;
	std::thread thread;
	explicit Holder(uint32_t cs) {
		thread = std::thread([this, cs] {
			rc::attach_thread(0x10000, "holder");
			api("EnterCriticalSection", {cs});
			entered.set_value();
			release.get_future().wait();
		});
		entered.get_future().wait();
	}
	~Holder() {
		release.set_value();
		thread.join();
	}
};

// True if a thread other than the caller can enter and leave `cs`. A probe
// that blocks is left behind; main ends with _Exit, which doesn't wait for it.
static bool enterable_elsewhere(uint32_t cs) {
	auto done = std::make_shared<std::promise<void>>();
	auto entered = done->get_future();
	std::thread([cs, done] {
		rc::attach_thread(0x10000, "probe");
		api("EnterCriticalSection", {cs});
		api("LeaveCriticalSection", {cs});
		done->set_value();
	}).detach();
	return entered.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
}

int main() {
	rc::memory_init();
	rc::attach_thread(0x10000, "main");
	const uint32_t page = rc::vm_reserve(0, 0x10000, "test");
	rc::vm_commit(page, 0x1000);
	const uint32_t cs1 = page, cs2 = page + 0x20, cs3 = page + 0x40;

	// An unheld section's mutex is reused by the next section.
	api("InitializeCriticalSection", {cs1});
	const uint32_t first = mutex_index(cs1);
	api("EnterCriticalSection", {cs1});
	api("LeaveCriticalSection", {cs1});
	api("DeleteCriticalSection", {cs1});
	CHECK(mutex_index(cs1) == 0);
	api("InitializeCriticalSection", {cs1});
	CHECK(mutex_index(cs1) == first);

	// The owner may delete a section it holds recursively; the reused mutex
	// is free for other threads.
	api("EnterCriticalSection", {cs1});
	api("EnterCriticalSection", {cs1});
	api("DeleteCriticalSection", {cs1});
	api("InitializeCriticalSection", {cs2});
	CHECK(mutex_index(cs2) == first);
	CHECK(enterable_elsewhere(cs2));

	// Another thread may hold a section while it is deleted. Its mutex stays
	// locked, so it must not be reused.
	{
		Holder holder(cs2);
		api("DeleteCriticalSection", {cs2});
		CHECK(mutex_index(cs2) == 0);
		api("InitializeCriticalSection", {cs3});
		CHECK(mutex_index(cs3) != first);
		CHECK(enterable_elsewhere(cs3));
	}

	if (!g_fail) std::printf("sync_test: ok\n");
	// The retired mutex is still locked and its holder has exited; skip the
	// static destructors like the game's own exit does.
	std::fflush(stdout);
	std::_Exit(g_fail ? 1 : 0);
}

// Checks of the critical section APIs (hle/src/k32_sync.cpp), called the way
// guest code calls them. Run with `ctest --test-dir build`.

#include "guest_api.h"

#include <cstdio>
#include <cstdlib>
#include <future>
#include <memory>
#include <thread>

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
	const uint32_t cs1 = page, cs2 = page + 0x20;
	api("InitializeCriticalSection", {cs1});
	api("InitializeCriticalSection", {cs2});
	api("EnterCriticalSection", {cs1});
	api("EnterCriticalSection", {cs1});
	CHECK(enterable_elsewhere(cs2));
	api("LeaveCriticalSection", {cs1});
	api("LeaveCriticalSection", {cs1});
	CHECK(enterable_elsewhere(cs1));

	// The owner may delete a section it holds recursively. A new section at
	// the same address starts unlocked.
	api("EnterCriticalSection", {cs1});
	api("EnterCriticalSection", {cs1});
	api("DeleteCriticalSection", {cs1});
	api("InitializeCriticalSection", {cs1});
	CHECK(enterable_elsewhere(cs1));

	// A held section can also be deleted from a different thread.
	{
		Holder holder(cs2);
		api("DeleteCriticalSection", {cs2});
		api("InitializeCriticalSection", {cs2});
		CHECK(enterable_elsewhere(cs2));
	}
	api("DeleteCriticalSection", {cs1});
	api("DeleteCriticalSection", {cs2});

	if (!g_fail) std::printf("sync_test: ok\n");
	// A failed probe may still be waiting. End as the game does on exit.
	std::fflush(stdout);
	std::_Exit(g_fail ? 1 : 0);
}

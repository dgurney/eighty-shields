// Threaded timers run on a worker thread or advance with the deterministic
// clock.

#include "platform/clock.h"
#include "platform/host/process.h"
#include "platform/host/timers.h"
#include "platform/host/rounds.h"
#include "platform/thread.h"
#include "platform/timer.h"

#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

namespace platform::host {
namespace {

struct ThreadedTimer {
	std::atomic<bool> cancelled{false};
	uint32_t id = 0, delay = 0;
	bool periodic = false;
	timer::Callback callback;
	uint64_t due_us = 0;

	void tick() const {
		rounds::game_code_ran();
		callback.tick(id, callback.user);
	}
};

std::mutex g_threaded_lock;
std::map<uint32_t, std::shared_ptr<ThreadedTimer>> g_threaded_timers;
uint32_t g_next_threaded = 1;

} // namespace

// The callbacks run on their own thread, as the original's multimedia
// timers' do.
uint32_t start_threaded_timer(uint32_t interval, bool periodic, timer::Callback callback) {
	const uint32_t delay = std::max<uint32_t>(interval, 1);
	auto t = std::make_shared<ThreadedTimer>();
	t->delay = delay;
	t->periodic = periodic;
	t->callback = callback;
	if (platform::clock::deterministic()) t->due_us = platform::clock::now_us() + uint64_t{delay} * 1000;
	{
		std::lock_guard lk(g_threaded_lock);
		t->id = g_next_threaded++;
		g_threaded_timers.emplace(t->id, t);
	}
	if (platform::clock::deterministic()) return t->id;
	// The callback runs game code, as deep as on the main thread.
	platform::thread::start(size_t{8} << 20, [t] {
		attach_thread_id();
		auto next = std::chrono::steady_clock::now();
		do {
			next += std::chrono::milliseconds(t->delay);
			std::this_thread::sleep_until(next);
			if (t->cancelled) break;
			t->tick();
		} while (t->periodic && !t->cancelled);
		if (!t->periodic) {
			// An expired one-shot timer is gone: cancelling it fails.
			std::lock_guard lk(g_threaded_lock);
			g_threaded_timers.erase(t->id);
		}
		detach_thread_id();
	});
	return t->id;
}

namespace timers {

void run_due() {
	if (!platform::clock::deterministic()) return;
	for (;;) {
		std::shared_ptr<ThreadedTimer> due;
		{
			std::lock_guard lk(g_threaded_lock);
			for (auto& [id, t] : g_threaded_timers)
				if (t->due_us <= platform::clock::now_us() && (!due || t->due_us < due->due_us)) due = t;
			if (!due) return;
			if (due->periodic) due->due_us += uint64_t{due->delay} * 1000; // TIME_PERIODIC
			else g_threaded_timers.erase(due->id);
		}
		due->tick();
	}
}

uint64_t next_due_us() {
	std::lock_guard lk(g_threaded_lock);
	uint64_t next = UINT64_MAX;
	for (auto& [id, t] : g_threaded_timers) next = std::min(next, t->due_us);
	return next;
}

} // namespace timers

bool cancel_threaded_timer(uint32_t id) {
	std::lock_guard lk(g_threaded_lock);
	auto it = g_threaded_timers.find(id);
	if (it == g_threaded_timers.end()) return false;
	it->second->cancelled = true;
	g_threaded_timers.erase(it);
	return true;
}

} // namespace platform::host

// Multimedia timers run on a worker or advance with the deterministic clock.

#include "platform/clock.h"
#include "platform/host/process.h"
#include "platform/host/guest.h"
#include "platform/objects.h"
#include "platform/host/timers.h"
#include "platform/host/rounds.h"
#include "platform/timer.h"

#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <thread>
#include <utility>

namespace platform::host {
using namespace platform::sync;

namespace {

struct MmTimer {
	std::atomic<bool> cancelled{false};
	uint32_t id = 0, delay = 0;
	bool periodic = false;
	TimerAction action;
	uint64_t due_us = 0;
};

std::mutex g_mm_lock;
std::map<uint32_t, std::shared_ptr<MmTimer>> g_mm_timers;
uint32_t g_next_mm = 1;

} // namespace

// timeSetEvent callbacks run on their own thread, like the real ones.
uint32_t start_callback_timer(uint32_t interval, bool periodic, TimerAction action) {
	const uint32_t delay = std::max<uint32_t>(interval, 1);
	auto t = std::make_shared<MmTimer>();
	t->delay = delay;
	t->periodic = periodic;
	t->action = std::move(action);
	if (platform::clock::deterministic()) t->due_us = platform::clock::now_us() + uint64_t{delay} * 1000;
	{
		std::lock_guard lk(g_mm_lock);
		t->id = g_next_mm++;
		g_mm_timers.emplace(t->id, t);
	}
	if (platform::clock::deterministic()) return t->id;
	start_host_thread(host_stack_for(0x10000), [t] {
		attach_thread_id();
		auto next = std::chrono::steady_clock::now();
		do {
			next += std::chrono::milliseconds(t->delay);
			std::this_thread::sleep_until(next);
			if (t->cancelled) break;
			t->action(t->id);
		} while (t->periodic && !t->cancelled);
		if (!t->periodic) {
			// An expired one-shot timer is gone: timeKillEvent fails for it.
			std::lock_guard lk(g_mm_lock);
			g_mm_timers.erase(t->id);
		}
		detach_thread_id();
	});
	return t->id;
}

namespace timers {

void run_due() {
	if (!platform::clock::deterministic()) return;
	for (;;) {
		std::shared_ptr<MmTimer> due;
		{
			std::lock_guard lk(g_mm_lock);
			for (auto& [id, t] : g_mm_timers)
				if (t->due_us <= platform::clock::now_us() && (!due || t->due_us < due->due_us)) due = t;
			if (!due) return;
			if (due->periodic) due->due_us += uint64_t{due->delay} * 1000; // TIME_PERIODIC
			else g_mm_timers.erase(due->id);
		}
		due->action(due->id);
	}
}

uint64_t next_due_us() {
	std::lock_guard lk(g_mm_lock);
	uint64_t next = UINT64_MAX;
	for (auto& [id, t] : g_mm_timers) next = std::min(next, t->due_us);
	return next;
}

} // namespace timers

uint32_t cancel_callback_timer(uint32_t id) {
	std::lock_guard lk(g_mm_lock);
	auto it = g_mm_timers.find(id);
	if (it == g_mm_timers.end()) return 97; // MMSYSERR_INVALPARAM
	it->second->cancelled = true;
	g_mm_timers.erase(it);
	return 0;
}

} // namespace platform::host

namespace platform::timer {

uint32_t start_callback(rc::Cpu& c, uint32_t interval, uint32_t, Callback callback, bool periodic) {
	platform::host::rounds::effect("timer::start_callback");
	return platform::host::start_callback_timer(interval, periodic, [&c, callback](uint32_t id) {
		platform::host::rounds::guest_ran();
		callback.tick(c, id, callback.user);
	});
}

uint32_t cancel_callback(rc::Cpu&, uint32_t id) {
	platform::host::rounds::effect("timer::cancel_callback");
	return platform::host::cancel_callback_timer(id);
}

} // namespace platform::timer

// WINMM: multimedia timers and the mmio RIFF helpers.

#include "platform/clock.h"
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

namespace platform::host {
using namespace platform::sync;

namespace {

struct MmTimer {
	std::atomic<bool> cancelled{false};
	// Deterministic mode only:
	uint32_t id = 0, delay = 0, proc = 0, user = 0, flags = 0;
	uint64_t due_us = 0;
};

void fire(uint32_t id, uint32_t proc, uint32_t user, uint32_t flags) {
	if (flags & 0x10) { // TIME_CALLBACK_EVENT_SET
		if (auto e = handle_as<Event>(proc)) {
			std::lock_guard lk(dispatcher_lock());
			e->state = true;
			dispatcher_notify();
		}
	} else {
		platform::host::rounds::guest_ran();
		rc::guest_call(proc, {id, 0, user, 0, 0});
	}
}
std::mutex g_mm_lock;
std::map<uint32_t, std::shared_ptr<MmTimer>> g_mm_timers;
uint32_t g_next_mm = 1;

} // namespace

// timeSetEvent callbacks run on their own thread, like the real ones.
uint32_t start_callback_timer(uint32_t interval, uint32_t proc, uint32_t user, uint32_t flags) {
	const uint32_t delay = std::max<uint32_t>(interval, 1);
	auto t = std::make_shared<MmTimer>();
	uint32_t id;
	{
		std::lock_guard lk(g_mm_lock);
		id = g_next_mm++;
		g_mm_timers[id] = t;
	}
	if (platform::clock::deterministic()) {
		t->id = id;
		t->delay = delay;
		t->proc = proc;
		t->user = user;
		t->flags = flags;
		t->due_us = platform::clock::now_us() + uint64_t{delay} * 1000;
		return id;
	}
	start_host_thread(host_stack_for(0x10000), [t, id, delay, proc, user, flags] {
		rc::attach_thread(0x10000, "mm timer");
		auto next = std::chrono::steady_clock::now();
		do {
			next += std::chrono::milliseconds(delay);
			std::this_thread::sleep_until(next);
			if (t->cancelled) break;
			fire(id, proc, user, flags);
		} while (flags & 1 && !t->cancelled); // TIME_PERIODIC
		if (!(flags & 1)) {
			// An expired one-shot timer is gone: timeKillEvent fails for it.
			std::lock_guard lk(g_mm_lock);
			g_mm_timers.erase(id);
		}
		rc::detach_thread();
	});
	return id;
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
			if (due->flags & 1) due->due_us += uint64_t{due->delay} * 1000; // TIME_PERIODIC
			else g_mm_timers.erase(due->id);
		}
		fire(due->id, due->proc, due->user, due->flags);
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

// The exe imports these but never opens an HMMIO itself.

} // namespace platform::host

namespace platform::timer {

uint32_t start_callback(rc::Cpu&, uint32_t interval, uint32_t, uint32_t callback, uint32_t user, bool periodic) {
	platform::host::rounds::effect("timer::start_callback");
	return platform::host::start_callback_timer(interval, callback, user, periodic ? 1 : 0);
}

uint32_t cancel_callback(rc::Cpu&, uint32_t id) {
	platform::host::rounds::effect("timer::cancel_callback");
	return platform::host::cancel_callback_timer(id);
}

} // namespace platform::timer

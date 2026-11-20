// WINMM: multimedia timers and the mmio RIFF helpers.

#include "platform/clock.h"
#include "hle/hle.h"
#include "hle/objects.h"
#include "hle/timers.h"
#include "platform/timer.h"

#include <atomic>
#include <chrono>
#include <map>
#include <mutex>
#include <thread>

namespace hle {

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

HLE_API("winmm", timeSetEvent, 5) { return start_callback_timer(A(0), A(2), A(3), A(4)); }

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

HLE_API("winmm", timeKillEvent, 1) { return platform::timer::cancel_callback(c, A(0)); }

HLE_API("winmm", timeBeginPeriod, 1) { return 0; }
HLE_API("winmm", timeEndPeriod, 1) { return 0; }
HLE_API("winmm", timeGetDevCaps, 2) {
	wr32(A(0), 1);
	wr32(A(0) + 4, 1000000);
	return 0;
}

HLE_API("winmm", mmioStringToFOURCCA, 2) {
	const uint32_t s = A(0), flags = A(1);
	uint32_t cc = 0;
	bool end = false;
	for (int i = 0; i < 4; ++i) {
		uint8_t ch = end ? ' ' : rd8(s + static_cast<uint32_t>(i));
		if (!ch) {
			end = true;
			ch = ' ';
		}
		if (flags & 0x10 && ch >= 'a' && ch <= 'z') ch = static_cast<uint8_t>(ch - 32); // MMIO_TOUPPER
		cc |= static_cast<uint32_t>(ch) << (8 * i);
	}
	return cc;
}

// The exe imports these but never opens an HMMIO itself.
HLE_API("winmm", mmioDescend, 4) {
	RC_WARN("mmioDescend(%08x) without mmioOpen", A(0));
	return 265; // MMIOERR_CHUNKNOTFOUND
}
HLE_API("winmm", mmioAscend, 3) { return 0; }
HLE_API("winmm", mmioRead, 3) { return 0xFFFFFFFF; }

} // namespace hle

namespace platform::timer {

uint32_t start_callback(rc::Cpu&, uint32_t interval, uint32_t, uint32_t callback, uint32_t user, bool periodic) {
	return hle::start_callback_timer(interval, callback, user, periodic ? 1 : 0);
}

uint32_t cancel_callback(rc::Cpu&, uint32_t id) { return hle::cancel_callback_timer(id); }

} // namespace platform::timer

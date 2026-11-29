// The engine's timers: the original starts one under 50 ms as a multimedia
// timer (timeSetEvent), on a thread of its own, and a longer one as a window
// timer (SetTimer), whose ticks come with the window's messages.
#include "civ3/engine/timer.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/crt/runtime.h"
#include "civ3/raw.h"
#include "platform/timer.h"
#include "platform/window.h"

namespace civ3::engine {
namespace {

CIV3_GLOBAL(timer_system_users, timer_system_users, uint32_t);

uint32_t start(civ3::EngineTimer timer, bool periodic) {
	if (!timer.callback() && !timer.method()) return 7;
	uint32_t id;
	if (periodic) timer.flags() &= ~uint32_t{1};
	if (timer.interval() < 50) {
		const auto tick = [](uint32_t timer_id, void* user) {
			timer_callback_tick(timer_id, 0, view_from_host<EngineTimer>(user), 0, 0);
		};
		id = platform::timer::start(platform::timer::Firing::threaded, timer.interval(), periodic, {tick, raw_bytes(timer.ptr())});
	} else {
		if (!periodic) timer.flags() = (timer.flags() & ~uint32_t{2}) | 1;
		const auto tick = [](uint32_t, void* user) {
			timer_message_tick(0, 0, view_from_host<EngineTimer>(user), 0);
		};
		id = platform::timer::start(platform::timer::Firing::queued, timer.interval(), true, {tick, raw_bytes(timer.ptr())});
	}
	timer.id() = id;
	return id ? 0 : 2;
}

void post_tick(EngineTimer timer) {
	if (!timer) return;
	if (!timer.posted()) {
		platform::window::post_timer_tick(&timer.native());
		timer.posted() = 1;
	}
}

} // namespace

civ3::EngineTimer timer_construct(const civ3::EngineTimer timer) {
	timer.vtable() = CIV3_VTABLE(timer_vtable);
	timer.direct_callback() = nullptr;
	timer.flags() = 0;
	timer.id() = 0;
	timer.callback() = nullptr;
	timer.method() = nullptr;
	timer.second_argument() = 0;
	timer.first_argument() = 0;
	timer.interval() = 0;
	timer.posted() = 0;
	timer.resolution() = 5;
	timer.reserved() = 0;
	return timer;
}

EngineTimer timer_delete(EngineTimer timer, uint32_t flags) {
	timer_destruct(timer);
	if (flags & 1) crt::operator_delete(timer.ptr());
	return timer;
}

uint32_t timer_destruct(EngineTimer timer) {
	timer.vtable() = CIV3_VTABLE(timer_vtable);
	return timer_reset(timer);
}

uint32_t timer_configure_callback(EngineTimer timer, TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution) {
	timer_reset(timer);
	timer.callback() = callback;
	timer.first_argument() = first_argument;
	timer.method() = nullptr;
	timer.second_argument() = 0;
	timer.interval() = interval;
	timer.resolution() = resolution;
	return 0;
}

uint32_t timer_configure_method(EngineTimer timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution) {
	timer_reset(timer);
	timer.method() = method;
	timer.second_argument() = second_argument;
	timer.callback() = nullptr;
	timer.first_argument() = first_argument;
	timer.interval() = interval;
	timer.resolution() = resolution;
	return 0;
}

uint32_t timer_set(EngineTimer timer, TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution) {
	timer_configure_callback(timer, callback, first_argument, interval, resolution);
	return timer_start_periodic(timer);
}

uint32_t timer_set_method(EngineTimer timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution) {
	timer_configure_method(timer, method, first_argument, second_argument, interval, resolution);
	return timer_start_periodic(timer);
}

uint32_t timer_set_window(EngineTimer timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution) {
	timer_configure_method(timer, method, first_argument, second_argument, interval, resolution);
	return timer_start_window(timer);
}

uint32_t timer_start_periodic(EngineTimer timer) { return start(timer, true); }
uint32_t timer_start_window(EngineTimer timer) { return start(timer, false); }

uint32_t timer_stop(const civ3::EngineTimer timer) {
	const uint32_t flags = timer.flags(), id = timer.id();
	if (id) {
		if (timer.interval() < 50) platform::timer::cancel(platform::timer::Firing::threaded, id);
		else if (window_graphics()) platform::timer::cancel(platform::timer::Firing::queued, id);
		timer.id() = 0;
	}
	if (!(flags & 1)) civ3::engine::timer_flush_messages();
	return 0;
}

// The timer stopped and cleared (0x006207b0), which its destructor and its
// set-ups run first.
uint32_t timer_reset(const civ3::EngineTimer timer) {
	timer_stop(timer);
	timer.resolution() = 5;
	timer.callback() = nullptr;
	timer.flags() = 0;
	timer.method() = nullptr;
	timer.second_argument() = 0;
	timer.first_argument() = 0;
	timer.interval() = 0;
	timer.posted() = 0;
	timer.reserved() = 0;
	return 0;
}

uint32_t timer_message_tick(uint32_t, uint32_t, EngineTimer timer, uint32_t) {
	post_tick(timer);
	return 0;
}

uint32_t timer_callback_tick(uint32_t, uint32_t, EngineTimer timer, uint32_t, uint32_t) {
	if (timer) {
		if (const Code<uint32_t()> callback = timer.direct_callback()) return callback();
		post_tick(timer);
	}
	return 0;
}

uint32_t timer_system_init() {
	timer_system_users() += 1;
	return 0;
}

uint32_t timer_system_shutdown() {
	const uint32_t remaining = timer_system_users().get() - 1;
	timer_system_users() = remaining;
	return remaining;
}

} // namespace civ3::engine


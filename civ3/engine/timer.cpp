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

uint32_t start(civ3::EngineTimer* timer, bool periodic) {
	if (!timer->callback && !timer->method) return 7;
	uint32_t id;
	if (periodic) timer->flags &= ~uint32_t{1};
	if (timer->interval < 50) {
		const auto tick = [](uint32_t timer_id, void* user) {
			timer_callback_tick(timer_id, 0, pointer_from_host<EngineTimer>(user), 0, 0);
		};
		id = platform::timer::start(platform::timer::Firing::threaded, timer->interval, periodic, {tick, raw_bytes(timer)});
	} else {
		if (!periodic) timer->flags = (timer->flags & ~uint32_t{2}) | 1;
		const auto tick = [](uint32_t, void* user) {
			timer_message_tick(0, 0, pointer_from_host<EngineTimer>(user), 0);
		};
		id = platform::timer::start(platform::timer::Firing::queued, timer->interval, true, {tick, raw_bytes(timer)});
	}
	timer->id = id;
	return id ? 0 : 2;
}

void post_tick(EngineTimer* timer) {
	if (!timer) return;
	if (!timer->posted) {
		platform::window::post_timer_tick(timer);
		timer->posted = 1;
	}
}

} // namespace

civ3::EngineTimer* timer_construct(civ3::EngineTimer* timer) {
	new (timer) civ3::EngineTimer;
	timer->direct_callback = nullptr;
	timer->flags = 0;
	timer->id = 0;
	timer->callback = nullptr;
	timer->method = nullptr;
	timer->second_argument = 0;
	timer->first_argument = 0;
	timer->interval = 0;
	timer->posted = 0;
	timer->resolution = 5;
	timer->reserved = 0;
	return timer;
}

} // namespace civ3::engine

civ3::EngineTimer* civ3::EngineTimer::scalar_deleting_destructor(uint32_t flags) {
	EngineTimer* timer = this;
	timer->destruct();
	if (flags & 1) crt::operator_delete(timer);
	return timer;
}

uint32_t civ3::EngineTimer::destruct() {
	EngineTimer* timer = this;
	return timer->reset();
}

uint32_t civ3::EngineTimer::configure_callback(TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution) {
	EngineTimer* timer = this;
	timer->reset();
	timer->callback = callback;
	timer->first_argument = first_argument;
	timer->method = nullptr;
	timer->second_argument = 0;
	timer->interval = interval;
	timer->resolution = resolution;
	return 0;
}

uint32_t civ3::EngineTimer::configure_method(TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution) {
	EngineTimer* timer = this;
	timer->reset();
	timer->method = method;
	timer->second_argument = second_argument;
	timer->callback = nullptr;
	timer->first_argument = first_argument;
	timer->interval = interval;
	timer->resolution = resolution;
	return 0;
}

uint32_t civ3::EngineTimer::set(TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution) {
	EngineTimer* timer = this;
	timer->configure_callback(callback, first_argument, interval, resolution);
	return timer->start_periodic();
}

uint32_t civ3::EngineTimer::set_method(TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution) {
	EngineTimer* timer = this;
	timer->configure_method(method, first_argument, second_argument, interval, resolution);
	return timer->start_periodic();
}

uint32_t civ3::EngineTimer::set_window(TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution) {
	EngineTimer* timer = this;
	timer->configure_method(method, first_argument, second_argument, interval, resolution);
	return timer->start_window();
}

uint32_t civ3::EngineTimer::start_periodic() {
	EngineTimer* timer = this;
	return engine::start(timer, true);
}

uint32_t civ3::EngineTimer::start_window() {
	EngineTimer* timer = this;
	return engine::start(timer, false);
}

uint32_t civ3::EngineTimer::stop() {
	EngineTimer* timer = this;
	const uint32_t flags = timer->flags, id = timer->id;
	if (id) {
		if (timer->interval < 50) platform::timer::cancel(platform::timer::Firing::threaded, id);
		else if (engine::window_graphics()) platform::timer::cancel(platform::timer::Firing::queued, id);
		timer->id = 0;
	}
	if (!(flags & 1)) civ3::engine::timer_flush_messages();
	return 0;
}

// The timer stopped and cleared (0x006207b0), which its destructor and its
// set-ups run first.
uint32_t civ3::EngineTimer::reset() {
	EngineTimer* timer = this;
	timer->stop();
	timer->resolution = 5;
	timer->callback = nullptr;
	timer->flags = 0;
	timer->method = nullptr;
	timer->second_argument = 0;
	timer->first_argument = 0;
	timer->interval = 0;
	timer->posted = 0;
	timer->reserved = 0;
	return 0;
}

namespace civ3::engine {

uint32_t timer_message_tick(uint32_t, uint32_t, EngineTimer* timer, uint32_t) {
	post_tick(timer);
	return 0;
}

uint32_t timer_callback_tick(uint32_t, uint32_t, EngineTimer* timer, uint32_t, uint32_t) {
	if (timer) {
		if (const auto callback = timer->direct_callback) return callback();
		post_tick(timer);
	}
	return 0;
}

uint32_t timer_system_init() {
	timer_system_users() += 1;
	return 0;
}

uint32_t timer_system_shutdown() {
	const uint32_t remaining = timer_system_users() - 1;
	timer_system_users() = remaining;
	return remaining;
}

} // namespace civ3::engine


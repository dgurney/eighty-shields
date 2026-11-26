// The engine's callback and window-message timers.
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/crt/runtime.h"
#include "platform/timer.h"


namespace civ3::engine {
namespace {

CIV3_GLOBAL(timer_system_users, timer_system_users, uint32_t);

uint32_t window_handle(rc::Cpu& c) {
	return window_graphics(c)->window_handle(c);
}

uint32_t start(rc::Cpu& c, civ3::EngineTimer timer, bool periodic) {
	if (!timer.callback() && !timer.method()) return 7;
	uint32_t id;
	if (periodic) timer.flags() &= ~uint32_t{1};
	if (timer.interval() < 50) {
		id = platform::timer::start_callback(c, timer.interval(), timer.resolution(),
		                                     civ3::to_platform(code_of<&timer_callback_tick>()), civ3::to_platform(timer), periodic);
	} else {
		if (!periodic) timer.flags() = (timer.flags() & ~uint32_t{2}) | 1;
		id = platform::timer::start_message(c, window_handle(c), civ3::to_platform(timer), timer.interval(),
		                                   civ3::to_platform(code_of<&timer_message_tick>()));
	}
	timer.id() = id;
	return id ? 0 : 2;
}

void post_tick(rc::Cpu& c, EngineTimer timer) {
	if (!timer) return;
	if (!timer.posted()) {
		platform::timer::post(c, window_handle(c), 0x401, civ3::to_platform(timer), 0);
		timer.posted() = 1;
	}
}

} // namespace

civ3::EngineTimer timer_construct(rc::Cpu&, const civ3::EngineTimer timer) {
	timer.vtable() = CIV3_VTABLE(timer_vtable);
	timer.direct_callback() = nullptr;
	timer.flags() = 0;
	timer.id() = 0;
	timer.callback() = nullptr;
	timer.method() = nullptr;
	timer.receiver() = 0;
	timer.user() = 0;
	timer.interval() = 0;
	timer.posted() = 0;
	timer.resolution() = 5;
	timer.reserved() = 0;
	return timer;
}

EngineTimer timer_delete(rc::Cpu& c, EngineTimer timer, uint32_t flags) {
	direct<timer_destruct>(c, timer);
	if (flags & 1) direct<crt::operator_delete>(c, timer.ptr());
	return timer;
}

uint32_t timer_destruct(rc::Cpu& c, EngineTimer timer) {
	timer.vtable() = CIV3_VTABLE(timer_vtable);
	return direct<timer_reset>(c, timer);
}

uint32_t timer_configure_callback(rc::Cpu& c, EngineTimer timer, TimerCallback callback, Word user,
                                  uint32_t interval, uint32_t resolution) {
	direct<timer_reset>(c, timer);
	timer.callback() = callback;
	timer.user() = user;
	timer.method() = nullptr;
	timer.receiver() = 0;
	timer.interval() = interval;
	timer.resolution() = resolution;
	return 0;
}

uint32_t timer_configure_method(rc::Cpu& c, EngineTimer timer, TimerMethod method, Word user,
                                Word receiver, uint32_t interval, uint32_t resolution) {
	direct<timer_reset>(c, timer);
	timer.method() = method;
	timer.receiver() = receiver;
	timer.callback() = nullptr;
	timer.user() = user;
	timer.interval() = interval;
	timer.resolution() = resolution;
	return 0;
}

uint32_t timer_set(rc::Cpu& c, EngineTimer timer, TimerCallback callback, Word user, uint32_t interval,
                   uint32_t resolution) {
	direct<timer_configure_callback>(c, timer, callback, user, interval, resolution);
	return direct<timer_start_periodic>(c, timer);
}

uint32_t timer_set_method(rc::Cpu& c, EngineTimer timer, TimerMethod method, Word user, Word receiver,
                          uint32_t interval, uint32_t resolution) {
	direct<timer_configure_method>(c, timer, method, user, receiver, interval, resolution);
	return direct<timer_start_periodic>(c, timer);
}

uint32_t timer_set_window(rc::Cpu& c, EngineTimer timer, TimerMethod method, Word user, Word receiver,
                          uint32_t interval, uint32_t resolution) {
	direct<timer_configure_method>(c, timer, method, user, receiver, interval, resolution);
	return direct<timer_start_window>(c, timer);
}

uint32_t timer_start_periodic(rc::Cpu& c, EngineTimer timer) { return start(c, timer, true); }
uint32_t timer_start_window(rc::Cpu& c, EngineTimer timer) { return start(c, timer, false); }

uint32_t timer_stop(rc::Cpu& c, const civ3::EngineTimer timer) {
	const uint32_t flags = timer.flags(), id = timer.id();
	if (id) {
		if (timer.interval() < 50) platform::timer::cancel_callback(c, id);
		else if (window_graphics(c)) platform::timer::cancel_message(c, window_handle(c), id);
		timer.id() = 0;
	}
	if (!(flags & 1)) civ3::direct<civ3::engine::timer_flush_messages>(c);
	return 0;
}

// The timer stopped and cleared (0x006207b0), which its destructor and its
// set-ups run first.
uint32_t timer_reset(rc::Cpu& c, const civ3::EngineTimer timer) {
	direct<timer_stop>(c, timer);
	timer.resolution() = 5;
	timer.callback() = nullptr;
	timer.flags() = 0;
	timer.method() = nullptr;
	timer.receiver() = 0;
	timer.user() = 0;
	timer.interval() = 0;
	timer.posted() = 0;
	timer.reserved() = 0;
	return 0;
}

uint32_t timer_message_tick(rc::Cpu& c, uint32_t, uint32_t, EngineTimer timer, uint32_t) {
	post_tick(c, timer);
	return 0;
}

uint32_t timer_callback_tick(rc::Cpu& c, uint32_t, uint32_t, EngineTimer timer, uint32_t, uint32_t) {
	if (timer) {
		if (const Code<uint32_t()> callback = timer.direct_callback()) return callback(c);
		post_tick(c, timer);
	}
	return 0;
}

uint32_t timer_system_init(rc::Cpu& c) {
	timer_system_users(c) += 1;
	return 0;
}

uint32_t timer_system_shutdown(rc::Cpu& c) {
	const uint32_t remaining = timer_system_users(c).get() - 1;
	timer_system_users(c) = remaining;
	return remaining;
}

} // namespace civ3::engine

CIV3_ADAPTER(timer_construct, civ3::engine::timer_construct);
CIV3_ADAPTER(timer_delete, civ3::engine::timer_delete);
CIV3_ADAPTER(timer_destruct, civ3::engine::timer_destruct);
CIV3_ADAPTER(timer_configure_callback, civ3::engine::timer_configure_callback);
CIV3_ADAPTER(timer_configure_method, civ3::engine::timer_configure_method);
CIV3_ADAPTER(timer_set, civ3::engine::timer_set);
CIV3_ADAPTER(timer_set_method, civ3::engine::timer_set_method);
CIV3_ADAPTER(timer_set_window, civ3::engine::timer_set_window);
CIV3_ADAPTER(timer_start_periodic, civ3::engine::timer_start_periodic);
CIV3_ADAPTER(timer_start_window, civ3::engine::timer_start_window);
CIV3_ADAPTER(timer_stop, civ3::engine::timer_stop);
CIV3_ADAPTER(timer_reset, civ3::engine::timer_reset);
CIV3_ADAPTER(timer_message_tick, civ3::engine::timer_message_tick);
CIV3_ADAPTER(timer_callback_tick, civ3::engine::timer_callback_tick);
CIV3_ADAPTER(timer_system_init, civ3::engine::timer_system_init);
CIV3_ADAPTER(timer_system_shutdown, civ3::engine::timer_system_shutdown);

// The engine's callback and window-message timers (docs/re/engine-windows.md).
#include "civ3/engine/timer.h"
#include "civ3/crt/runtime.h"
#include "platform/timer.h"

CIV3_HAND_WRITTEN(timer_stop);
CIV3_HAND_WRITTEN(main_screen_timer_poll);
CIV3_HAND_WRITTEN(timer_configure_callback);
CIV3_HAND_WRITTEN(timer_configure_method);
CIV3_HAND_WRITTEN(timer_start_periodic);
CIV3_HAND_WRITTEN(timer_start_window);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_RECOMPILED(timer_flush_messages);

namespace {

uint32_t window_handle(rc::Cpu& c) {
	return civ3::call_virtual(c, rc::rd32(c.mem, civ3::globals::jgl), 0x20);
}

uint32_t start(rc::Cpu& c, civ3::EngineTimer timer, bool periodic) {
	if (!timer.callback() && !timer.method()) return 7;
	uint32_t id;
	if (periodic) timer.flags() &= ~uint32_t{1};
	if (timer.interval() < 50) {
		id = platform::timer::start_callback(c, timer.interval(), timer.resolution(),
		                                     civ3::entries::timer_callback_tick, timer.addr, periodic);
	} else {
		if (!periodic) timer.flags() = (timer.flags() & ~uint32_t{2}) | 1;
		id = platform::timer::start_message(c, window_handle(c), timer.addr, timer.interval(),
		                                   civ3::entries::timer_message_tick);
	}
	timer.id() = id;
	return id ? 0 : 2;
}

void post_tick(rc::Cpu& c, uint32_t address) {
	if (!address) return;
	const civ3::EngineTimer timer(c, address);
	const uint32_t selected = rc::rd32(c.mem, civ3::globals::timer_selected);
	if ((!selected || selected == address) && !timer.posted()) {
		platform::timer::post(c, window_handle(c), 0x401, address, 0);
		timer.posted() = 1;
	}
}

} // namespace

CIV3_THISCALL(timer_construct, 0) {
	const civ3::EngineTimer timer(c, c.ecx);
	timer.vtable() = civ3::globals::timer_vtable;
	timer.direct_callback() = 0;
	timer.flags() = 0;
	timer.id() = 0;
	timer.callback() = 0;
	timer.method() = 0;
	timer.receiver() = 0;
	timer.user() = 0;
	timer.interval() = 0;
	timer.posted() = 0;
	timer.resolution() = 5;
	timer.reserved() = 0;
	return timer.addr;
}

CIV3_THISCALL(timer_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	civ3::call_method(c, civ3_timer_destruct, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, self);
	return self;
}

CIV3_THISCALL(timer_destruct, 0) {
	const uint32_t self = c.ecx;
	civ3::EngineTimer(c, self).vtable() = civ3::globals::timer_vtable;
	return civ3::call_method(c, civ3_main_screen_timer_poll, self);
}

CIV3_THISCALL(timer_configure_callback, 4) {
	const civ3::EngineTimer timer(c, c.ecx);
	const uint32_t callback = A(0), user = A(1), interval = A(2), resolution = A(3);
	civ3::call_method(c, civ3_main_screen_timer_poll, timer.addr);
	timer.callback() = callback;
	timer.user() = user;
	timer.method() = 0;
	timer.receiver() = 0;
	timer.interval() = interval;
	timer.resolution() = resolution;
	return 0;
}

CIV3_THISCALL(timer_configure_method, 5) {
	const civ3::EngineTimer timer(c, c.ecx);
	const uint32_t method = A(0), user = A(1), receiver = A(2), interval = A(3), resolution = A(4);
	civ3::call_method(c, civ3_main_screen_timer_poll, timer.addr);
	timer.method() = method;
	timer.receiver() = receiver;
	timer.callback() = 0;
	timer.user() = user;
	timer.interval() = interval;
	timer.resolution() = resolution;
	return 0;
}

CIV3_THISCALL(timer_set, 4) {
	const uint32_t self = c.ecx, callback = A(0), user = A(1), interval = A(2), resolution = A(3);
	civ3::call_method(c, civ3_timer_configure_callback, self, {callback, user, interval, resolution});
	return civ3::call_method(c, civ3_timer_start_periodic, self);
}

CIV3_THISCALL(timer_set_method, 5) {
	const uint32_t self = c.ecx, method = A(0), user = A(1), receiver = A(2), interval = A(3), resolution = A(4);
	civ3::call_method(c, civ3_timer_configure_method, self, {method, user, receiver, interval, resolution});
	return civ3::call_method(c, civ3_timer_start_periodic, self);
}

CIV3_THISCALL(timer_set_window, 5) {
	const uint32_t self = c.ecx, method = A(0), user = A(1), receiver = A(2), interval = A(3), resolution = A(4);
	civ3::call_method(c, civ3_timer_configure_method, self, {method, user, receiver, interval, resolution});
	return civ3::call_method(c, civ3_timer_start_window, self);
}

CIV3_THISCALL(timer_start_periodic, 0) { return start(c, civ3::EngineTimer(c, c.ecx), true); }
CIV3_THISCALL(timer_start_window, 0) { return start(c, civ3::EngineTimer(c, c.ecx), false); }

CIV3_THISCALL(timer_stop, 0) {
	const civ3::EngineTimer timer(c, c.ecx);
	const uint32_t flags = timer.flags(), id = timer.id();
	if (id) {
		if (timer.interval() < 50) platform::timer::cancel_callback(c, id);
		else if (rc::rd32(c.mem, civ3::globals::jgl)) platform::timer::cancel_message(c, window_handle(c), id);
		timer.id() = 0;
	}
	if (!(flags & 1)) civ3::call(c, civ3_timer_flush_messages);
	return 0;
}

CIV3_THISCALL(main_screen_timer_poll, 0) {
	const civ3::EngineTimer timer(c, c.ecx);
	civ3::call_method(c, civ3_timer_stop, timer.addr);
	timer.resolution() = 5;
	timer.callback() = 0;
	timer.flags() = 0;
	timer.method() = 0;
	timer.receiver() = 0;
	timer.user() = 0;
	timer.interval() = 0;
	timer.posted() = 0;
	timer.reserved() = 0;
	return 0;
}

CIV3_STDCALL(timer_message_tick, 4) {
	post_tick(c, A(2));
	return 0;
}

CIV3_STDCALL(timer_callback_tick, 5) {
	const uint32_t address = A(2);
	if (address) {
		const uint32_t callback = civ3::EngineTimer(c, address).direct_callback();
		if (callback) return civ3::call_indirect(c, callback);
		post_tick(c, address);
	}
	return 0;
}

CIV3_CDECL(timer_system_init) {
	const uint32_t value = rc::rd32(c.mem, civ3::globals::timer_system_users) + 1;
	rc::wr32(c.mem, civ3::globals::timer_system_users, value);
	return 0;
}

CIV3_CDECL(timer_system_shutdown) {
	const uint32_t value = rc::rd32(c.mem, civ3::globals::timer_system_users) - 1;
	rc::wr32(c.mem, civ3::globals::timer_system_users, value);
	return value;
}

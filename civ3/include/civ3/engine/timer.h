#pragma once

#include "civ3/guest/word.h"
#include "civ3/guest/native.h"

// The engine timer, shared by windows, buttons and hover regions.
namespace civ3 {

// event_sink dispatches the arguments in this order. Button timers take
// the event then the button, while main_screen_hold_timer takes the screen
// then a packed tile.
using TimerCallback = uint32_t (*)(Word);
using TimerMethod = uint32_t (*)(Word, Word);

struct EngineTimer {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	uint32_t (*direct_callback)();
	uint32_t flags;
	uint32_t id;
	TimerCallback callback;
	TimerMethod method;
	Word second_argument;
	Word first_argument;
	uint32_t interval;
	uint32_t posted;
	uint32_t resolution;
	uint32_t reserved;
	CIV3_FIELDS(vtable, direct_callback, flags, id, callback, method, second_argument, first_argument, interval, posted,
	            resolution, reserved)

	uint32_t destruct();
	uint32_t stop();
	uint32_t reset();
	EngineTimer* scalar_deleting_destructor(uint32_t flags);
	uint32_t configure_callback(TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution);
	uint32_t configure_method(TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
	uint32_t set(TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution);
	uint32_t set_method(TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
	uint32_t set_window(TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
	uint32_t start_periodic();
	uint32_t start_window();
};

} // namespace civ3

namespace civ3::engine {

civ3::EngineTimer* timer_construct(civ3::EngineTimer* timer);
uint32_t timer_callback_tick(uint32_t unused_arg_0, uint32_t unused_arg_1, EngineTimer* timer, uint32_t unused_arg_3, uint32_t unused_arg_4);
uint32_t timer_system_init();
uint32_t timer_system_shutdown();

uint32_t timer_message_tick(uint32_t, uint32_t, EngineTimer* timer, uint32_t);

} // namespace civ3::engine

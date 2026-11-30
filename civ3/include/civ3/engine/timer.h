#pragma once

#include "civ3/guest/code.h"
#include "civ3/guest/word.h"
#include "civ3/guest/native.h"

// The engine timer, shared by windows, buttons and hover regions.
namespace civ3 {

// event_sink dispatches the arguments in this order. Button timers take
// the event then the button, while main_screen_hold_timer takes the screen
// then a packed tile.
using TimerCallback = Code<uint32_t(Word)>;
using TimerMethod = Code<uint32_t(Word, Word)>;
// A native function as a timer's callback or method, whatever the types it
// takes its arguments as.
template <auto Fn> TimerCallback timer_callback() { return code_of<Fn>().template as<uint32_t(Word)>(); }
template <auto Fn> TimerMethod timer_method() { return code_of<Fn>().template as<uint32_t(Word, Word)>(); }

struct EngineTimer {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	Code<uint32_t()> direct_callback;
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
};

} // namespace civ3

namespace civ3::engine {

civ3::EngineTimer* timer_construct(civ3::EngineTimer* timer);
uint32_t timer_destruct(EngineTimer* timer);
uint32_t timer_stop(civ3::EngineTimer* timer);
uint32_t timer_reset(civ3::EngineTimer* timer);
uint32_t timer_callback_tick(uint32_t unused_arg_0, uint32_t unused_arg_1, EngineTimer* timer, uint32_t unused_arg_3, uint32_t unused_arg_4);
uint32_t timer_system_init();
uint32_t timer_system_shutdown();

EngineTimer* timer_delete(EngineTimer* timer, uint32_t flags);
uint32_t timer_configure_callback(EngineTimer* timer, TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_configure_method(EngineTimer* timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_set(EngineTimer* timer, TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_set_method(EngineTimer* timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_set_window(EngineTimer* timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_start_periodic(EngineTimer* timer);
uint32_t timer_start_window(EngineTimer* timer);
uint32_t timer_message_tick(uint32_t, uint32_t, EngineTimer* timer, uint32_t);

} // namespace civ3::engine

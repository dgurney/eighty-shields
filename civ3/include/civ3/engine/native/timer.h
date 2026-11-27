#pragma once

#include "civ3/engine/timer.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::EngineTimer timer_construct(civ3::EngineTimer timer);
uint32_t timer_destruct(EngineTimer timer);
uint32_t timer_stop(civ3::EngineTimer timer);
uint32_t timer_reset(civ3::EngineTimer timer);
uint32_t timer_callback_tick(uint32_t unused_arg_0, uint32_t unused_arg_1, EngineTimer timer, uint32_t unused_arg_3, uint32_t unused_arg_4);
uint32_t timer_system_init();
uint32_t timer_system_shutdown();

EngineTimer timer_delete(EngineTimer timer, uint32_t flags);
uint32_t timer_configure_callback(EngineTimer timer, TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_configure_method(EngineTimer timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_set(EngineTimer timer, TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_set_method(EngineTimer timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_set_window(EngineTimer timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_start_periodic(EngineTimer timer);
uint32_t timer_start_window(EngineTimer timer);
uint32_t timer_message_tick(uint32_t, uint32_t, EngineTimer timer, uint32_t);

} // namespace civ3::engine


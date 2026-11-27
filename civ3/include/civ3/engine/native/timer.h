#pragma once

#include "civ3/engine/timer.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::EngineTimer timer_construct(rc::Cpu& c, civ3::EngineTimer timer);
uint32_t timer_destruct(rc::Cpu& c, EngineTimer timer);
uint32_t timer_stop(rc::Cpu& c, civ3::EngineTimer timer);
uint32_t timer_reset(rc::Cpu& c, civ3::EngineTimer timer);
uint32_t timer_callback_tick(rc::Cpu& c, uint32_t unused_arg_0, uint32_t unused_arg_1, EngineTimer timer, uint32_t unused_arg_3, uint32_t unused_arg_4);
uint32_t timer_system_init(rc::Cpu& c);
uint32_t timer_system_shutdown(rc::Cpu& c);

EngineTimer timer_delete(rc::Cpu& c, EngineTimer timer, uint32_t flags);
uint32_t timer_configure_callback(rc::Cpu& c, EngineTimer timer, TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_configure_method(rc::Cpu& c, EngineTimer timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_set(rc::Cpu& c, EngineTimer timer, TimerCallback callback, Word first_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_set_method(rc::Cpu& c, EngineTimer timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_set_window(rc::Cpu& c, EngineTimer timer, TimerMethod method, Word first_argument, Word second_argument, uint32_t interval, uint32_t resolution);
uint32_t timer_start_periodic(rc::Cpu& c, EngineTimer timer);
uint32_t timer_start_window(rc::Cpu& c, EngineTimer timer);
uint32_t timer_message_tick(rc::Cpu& c, uint32_t, uint32_t, EngineTimer timer, uint32_t);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::timer_construct, timer_construct);
CIV3_NATIVE(thiscall, civ3::engine::timer_destruct, timer_destruct);
CIV3_NATIVE(thiscall, civ3::engine::timer_stop, timer_stop);
CIV3_NATIVE(thiscall, civ3::engine::timer_reset, timer_reset);
CIV3_NATIVE(stdcall, civ3::engine::timer_callback_tick, timer_callback_tick);
CIV3_NATIVE(cdecl, civ3::engine::timer_system_init, timer_system_init);
CIV3_NATIVE(cdecl, civ3::engine::timer_system_shutdown, timer_system_shutdown);
CIV3_NATIVE(thiscall, civ3::engine::timer_delete, timer_delete);
CIV3_NATIVE(thiscall, civ3::engine::timer_configure_callback, timer_configure_callback);
CIV3_NATIVE(thiscall, civ3::engine::timer_configure_method, timer_configure_method);
CIV3_NATIVE(thiscall, civ3::engine::timer_set, timer_set);
CIV3_NATIVE(thiscall, civ3::engine::timer_set_method, timer_set_method);
CIV3_NATIVE(thiscall, civ3::engine::timer_set_window, timer_set_window);
CIV3_NATIVE(thiscall, civ3::engine::timer_start_periodic, timer_start_periodic);
CIV3_NATIVE(thiscall, civ3::engine::timer_start_window, timer_start_window);
CIV3_NATIVE(stdcall, civ3::engine::timer_message_tick, timer_message_tick);

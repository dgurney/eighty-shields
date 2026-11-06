// Timers used by the engine. Message timers belong to a window and fire on
// its message thread; callback timers may run on another thread, except in
// deterministic replay, where the message pump advances them.
#pragma once

#include "rc/guest.h"

namespace platform::timer {

uint32_t milliseconds(rc::Cpu& c);

uint32_t start_message(rc::Cpu& c, uint32_t window, uint32_t id, uint32_t interval, uint32_t callback);
bool cancel_message(rc::Cpu& c, uint32_t window, uint32_t id);
uint32_t start_callback(rc::Cpu& c, uint32_t interval, uint32_t resolution, uint32_t callback,
	                   uint32_t user, bool periodic);
uint32_t cancel_callback(rc::Cpu& c, uint32_t id);
bool post(rc::Cpu& c, uint32_t window, uint32_t message, uint32_t wparam, uint32_t lparam);

} // namespace platform::timer

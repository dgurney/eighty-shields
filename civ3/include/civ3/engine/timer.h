// The engine timer, shared by windows, buttons and hover regions.
#pragma once

#include "civ3/guest/code.h"
#include "civ3/guest/word.h"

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

struct EngineTimerLayout {
	vptr vtable;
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
};
// Original EngineTimerLayout.direct_callback = 0x04.
// Original EngineTimerLayout.flags = 0x08.
// Original EngineTimerLayout.id = 0x0c.
// Original EngineTimerLayout.callback = 0x10.
// Original EngineTimerLayout.method = 0x14.
// Original EngineTimerLayout.second_argument = 0x18.
// Original EngineTimerLayout.first_argument = 0x1c.
// Original EngineTimerLayout.interval = 0x20.
// Original EngineTimerLayout.posted = 0x24.
// Original EngineTimerLayout.resolution = 0x28.
// Original EngineTimerLayout.reserved = 0x2c.
// Original EngineTimerLayout size = 0x30.
struct EngineTimer : View<EngineTimer, EngineTimerLayout> {
	using View::View;
	CIV3_FIELDS(vtable, direct_callback, flags, id, callback, method, second_argument, first_argument, interval, posted,
	            resolution, reserved)
};

} // namespace civ3

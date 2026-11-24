// The engine timer, shared by windows, buttons and hover regions.
#pragma once

#include "civ3/guest/code.h"

namespace civ3 {

using TimerCallback = Code<uint32_t(uint32_t)>;
using TimerMethod = Code<uint32_t(uint32_t, uint32_t)>;

struct EngineTimerLayout {
	vptr vtable;
	Code<uint32_t()> direct_callback;
	uint32_t flags;
	uint32_t id;
	TimerCallback callback;
	TimerMethod method;
	uint32_t receiver;
	uint32_t user;
	uint32_t interval;
	uint32_t posted;
	uint32_t resolution;
	uint32_t reserved;
};
static_assert(offsetof(EngineTimerLayout, direct_callback) == 0x04);
static_assert(offsetof(EngineTimerLayout, flags) == 0x08);
static_assert(offsetof(EngineTimerLayout, id) == 0x0c);
static_assert(offsetof(EngineTimerLayout, callback) == 0x10);
static_assert(offsetof(EngineTimerLayout, method) == 0x14);
static_assert(offsetof(EngineTimerLayout, receiver) == 0x18);
static_assert(offsetof(EngineTimerLayout, user) == 0x1c);
static_assert(offsetof(EngineTimerLayout, interval) == 0x20);
static_assert(offsetof(EngineTimerLayout, posted) == 0x24);
static_assert(offsetof(EngineTimerLayout, resolution) == 0x28);
static_assert(offsetof(EngineTimerLayout, reserved) == 0x2c);
static_assert(sizeof(EngineTimerLayout) == 0x30);

struct EngineTimer : View<EngineTimer, EngineTimerLayout> {
	using View::View;
	CIV3_FIELDS(vtable, direct_callback, flags, id, callback, method, receiver, user, interval, posted,
	            resolution, reserved)
};

} // namespace civ3

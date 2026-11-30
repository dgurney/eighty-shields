// The notification hooks inherited by engine windows.
#pragma once
#include "civ3/guest/virtual.h"
namespace civ3 {
struct WindowHooks {
	vptr vtable;
	uint32_t hook4,hook8;
	gaddr<void> opened_hook,closed_hook;
	struct WindowEventHook* event_hooks[34];
	CIV3_FIELDS(vtable,hook4,hook8,opened_hook,closed_hook,event_hooks)
};

struct WindowHookDefaults {
	uint32_t hook4;
	gaddr<void> opened_hook,closed_hook;
	uint32_t hook8;
	struct WindowEventHook* event_hooks[34];
	CIV3_FIELDS(hook4,opened_hook,closed_hook,hook8,event_hooks)
};

// The notification objects referenced by Window::event_hooks.
struct WindowEventHook {
	static constexpr bool partial = true;
	vptr vtable;
	CIV3_VIRTUAL(notify, 0x1c, void())
};

} // namespace civ3

namespace civ3::engine {

WindowHooks* window_hooks_construct(WindowHooks* hooks);
void window_hooks_reset(WindowHooks* hooks);

} // namespace civ3::engine


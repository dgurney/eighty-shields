// The notification hooks inherited by engine windows.
#pragma once
#include "civ3/guest/view.h"
namespace civ3 {
struct WindowHooksLayout {
	uint32_t vtable;
	uint32_t hook4,hook8;
	uint32_t opened_hook,closed_hook;
	uint32_t event_hooks[34];
};
static_assert(offsetof(WindowHooksLayout,opened_hook)==0xc);
static_assert(offsetof(WindowHooksLayout,closed_hook)==0x10);
static_assert(offsetof(WindowHooksLayout,event_hooks)==0x14);
static_assert(sizeof(WindowHooksLayout)==0x9c);
struct WindowHooks : View<WindowHooks,WindowHooksLayout> {
	using View::View;
	CIV3_FIELDS(vtable,hook4,hook8,opened_hook,closed_hook,event_hooks)
};
struct WindowHookDefaultsLayout {
	uint32_t hook4,opened_hook,closed_hook,hook8;
	uint32_t event_hooks[34];
};
static_assert(offsetof(WindowHookDefaultsLayout,event_hooks)==0x10);
static_assert(sizeof(WindowHookDefaultsLayout)==0x98);
struct WindowHookDefaults : View<WindowHookDefaults,WindowHookDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(hook4,opened_hook,closed_hook,hook8,event_hooks)
};
} // namespace civ3

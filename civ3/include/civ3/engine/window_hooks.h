// The notification hooks inherited by engine windows.
#pragma once
#include "civ3/guest/virtual.h"
namespace civ3 {
struct WindowHooksLayout {
	vptr vtable;
	uint32_t hook4,hook8;
	gaddr<void> opened_hook,closed_hook;
	gaddr<struct WindowEventHook> event_hooks[34];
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
	uint32_t hook4;
	gaddr<void> opened_hook,closed_hook;
	uint32_t hook8;
	gaddr<struct WindowEventHook> event_hooks[34];
};
static_assert(offsetof(WindowHookDefaultsLayout,event_hooks)==0x10);
static_assert(sizeof(WindowHookDefaultsLayout)==0x98);
struct WindowHookDefaults : View<WindowHookDefaults,WindowHookDefaultsLayout> {
	using View::View;
	CIV3_FIELDS(hook4,opened_hook,closed_hook,hook8,event_hooks)
};
// The notification objects referenced by Window::event_hooks.
struct WindowEventHookLayout {
	static constexpr bool partial = true;
	vptr vtable;
};
struct WindowEventHook : View<WindowEventHook, WindowEventHookLayout> {
	using View::View;
	CIV3_VIRTUAL(notify, 0x1c, void())
};
} // namespace civ3

namespace civ3::engine {

WindowHooks window_hooks_construct(rc::Cpu& c, WindowHooks hooks);
void window_hooks_reset(rc::Cpu& c, WindowHooks hooks);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::window_hooks_construct, window_hooks_construct);
CIV3_NATIVE(thiscall, civ3::engine::window_hooks_reset, window_hooks_reset);

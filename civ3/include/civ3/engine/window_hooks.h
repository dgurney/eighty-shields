// The notification hooks inherited by engine windows.
#pragma once
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
namespace civ3 {
// The sounds played on a window's events (Window::event_hooks).
struct SoundProxy;

struct WindowHooks {
	virtual Vtable class_vtable() const;
	virtual void delete_instance(uint32_t);
	Vtable vtable() const { return class_vtable(); }
	uint32_t hook4,hook8;
	struct SoundProxy* opened_hook,*closed_hook;
	struct SoundProxy* event_hooks[34];
	CIV3_FIELDS(vtable,hook4,hook8,opened_hook,closed_hook,event_hooks)
};

struct WindowHookDefaults {
	uint32_t hook4;
	struct SoundProxy* opened_hook,*closed_hook;
	uint32_t hook8;
	struct SoundProxy* event_hooks[34];
	CIV3_FIELDS(hook4,opened_hook,closed_hook,hook8,event_hooks)
};


} // namespace civ3

namespace civ3::engine {

WindowHooks* window_hooks_construct(WindowHooks* hooks);
void window_hooks_reset(WindowHooks* hooks);

} // namespace civ3::engine


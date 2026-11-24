// A window's notification hooks and the global defaults copied into them.
#include "civ3/engine/window_hooks.h"
#include "civ3/guest/override.h"

namespace civ3::engine {
namespace {
CIV3_GLOBAL(the_window_hook_defaults, window_hook_defaults, WindowHookDefaults);
} // namespace

// The reset at 0x0062bf30 copies the same defaults as the constructor.
void window_hooks_reset(rc::Cpu& c, WindowHooks hooks) {
	const WindowHookDefaults defaults = the_window_hook_defaults(c);
	hooks.hook4() = defaults.hook4();
	hooks.hook8() = defaults.hook8();
	hooks.opened_hook() = defaults.opened_hook();
	hooks.closed_hook() = defaults.closed_hook();
	for (uint32_t i = 0; i < 34; ++i) hooks.event_hooks()[i] = defaults.event_hooks()[i];
}

WindowHooks window_hooks_construct(rc::Cpu& c, WindowHooks hooks) {
	hooks.vtable() = CIV3_VTABLE(window_hooks_vtable);
	window_hooks_reset(c, hooks);
	return hooks;
}

} // namespace civ3::engine

CIV3_ADAPTER(window_hooks_construct, civ3::engine::window_hooks_construct);
CIV3_ADAPTER(window_hooks_reset, civ3::engine::window_hooks_reset);

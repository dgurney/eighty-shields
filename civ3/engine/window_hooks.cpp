// A window's notification hooks and the global defaults copied into them.
#include "civ3/engine/window_hooks.h"
#include "civ3/guest/override.h"
namespace {
void reset(rc::Cpu& c,civ3::WindowHooks hooks) {
	const civ3::WindowHookDefaults defaults(c,civ3::globals::window_hook_defaults);
	hooks.hook4()=defaults.hook4();hooks.hook8()=defaults.hook8();
	hooks.opened_hook()=defaults.opened_hook();hooks.closed_hook()=defaults.closed_hook();
	for (uint32_t i=0;i<34;++i) hooks.event_hooks()[i]=defaults.event_hooks()[i];
}
}
CIV3_THISCALL(window_hooks_construct,0) {
	const civ3::WindowHooks hooks(c,c.ecx);hooks.vtable()=civ3::globals::window_hooks_vtable;
	reset(c,hooks);
	return hooks.addr;
}
CIV3_THISCALL(window_hooks_reset,0) {reset(c,civ3::WindowHooks(c,c.ecx));return c.eax;}

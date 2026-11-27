// The debug window (0x00cccbd8): a form, which typing "mdebug" opens and
// closes, that shows the engine's network figures. These are its static
// object's lifetime: a form, a font and a timer, constructed at the
// process's start and destroyed at its exit.

#include "platform/lifetime.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/debug_window.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"

namespace civ3::engine {
namespace {

CIV3_GLOBAL(debug_window, debug_window, DebugWindow);

void set_vtables(DebugWindow self) {
	self.form().window().vtable() = CIV3_VTABLE(debug_window_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(debug_window_surface_vtable);
}

} // namespace

DebugWindow debug_window_construct(rc::Cpu& c, DebugWindow self) {
	direct<form_construct>(c, self.form());
	direct<font_construct>(c, self.font());
	direct<timer_construct>(c, self.timer());
	set_vtables(self);
	self.pending() = 0;
	return self;
}

void debug_window_reset(rc::Cpu&, DebugWindow self) { self.pending() = 0; }

void debug_window_destruct(rc::Cpu& c, DebugWindow self) {
	set_vtables(self);
	direct<debug_window_reset>(c, self);
	direct<timer_destruct>(c, self.timer());
	self.font().vtable() = CIV3_VTABLE(font_vtable);
	direct<font_release>(c, self.font());
	direct<form_destruct>(c, self.form());
}

DebugWindow debug_window_delete(rc::Cpu& c, DebugWindow self, uint32_t flags) {
	direct<debug_window_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

// The surface's deleting destructor jumps to the window's with the same flag.
DebugWindow debug_window_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	return debug_window_delete(c, Form::from_surface(surface).as<DebugWindow>(), flags);
}

uint32_t debug_window_initialize(rc::Cpu& c) {
	direct<debug_window_construct_static>(c);
	return direct<debug_window_register>(c);
}

DebugWindow debug_window_construct_static(rc::Cpu& c) {
	return direct<debug_window_construct>(c, debug_window(c));
}

uint32_t debug_window_register(rc::Cpu&) {
	return platform::lifetime::on_exit(&debug_window_destroy);
}

void debug_window_destroy(rc::Cpu& c) { direct<debug_window_destruct>(c, debug_window(c)); }

} // namespace civ3::engine

CIV3_ADAPTER(debug_window_construct, civ3::engine::debug_window_construct);
CIV3_ADAPTER(debug_window_reset, civ3::engine::debug_window_reset);
CIV3_ADAPTER(debug_window_destruct, civ3::engine::debug_window_destruct);
CIV3_ADAPTER(debug_window_delete, civ3::engine::debug_window_delete);
CIV3_ADAPTER(debug_window_surface_delete, civ3::engine::debug_window_surface_delete);
CIV3_ADAPTER(debug_window_initialize, civ3::engine::debug_window_initialize);
CIV3_ADAPTER(debug_window_construct_static, civ3::engine::debug_window_construct_static);
CIV3_ADAPTER(debug_window_register, civ3::engine::debug_window_register);
CIV3_ADAPTER(debug_window_destroy, civ3::engine::debug_window_destroy);

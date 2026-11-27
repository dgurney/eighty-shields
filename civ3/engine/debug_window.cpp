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

DebugWindow debug_window_construct(DebugWindow self) {
	form_construct(self.form());
	font_construct(self.font());
	timer_construct(self.timer());
	set_vtables(self);
	self.pending() = 0;
	return self;
}

void debug_window_reset(DebugWindow self) { self.pending() = 0; }

void debug_window_destruct(DebugWindow self) {
	set_vtables(self);
	debug_window_reset(self);
	timer_destruct(self.timer());
	self.font().vtable() = CIV3_VTABLE(font_vtable);
	font_release(self.font());
	form_destruct(self.form());
}

DebugWindow debug_window_delete(DebugWindow self, uint32_t flags) {
	debug_window_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

// The surface's deleting destructor jumps to the window's with the same flag.
DebugWindow debug_window_surface_delete(Surface surface, uint32_t flags) {
	return debug_window_delete(Form::from_surface(surface).as<DebugWindow>(), flags);
}

uint32_t debug_window_initialize() {
	debug_window_construct_static();
	return debug_window_register();
}

DebugWindow debug_window_construct_static() {
	return debug_window_construct(debug_window());
}

uint32_t debug_window_register() {
	return platform::lifetime::on_exit(&debug_window_destroy);
}

void debug_window_destroy() { debug_window_destruct(debug_window()); }

} // namespace civ3::engine


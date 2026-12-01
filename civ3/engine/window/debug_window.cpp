// The debug window (0x00cccbd8): a form, which typing "mdebug" opens and
// closes, that shows the engine's network figures. These are its static
// object's lifetime: a form, a font and a timer, constructed at the
// process's start and destroyed at its exit.

#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/crt/host.h"
#include "civ3/engine/window.h"
#include "civ3/engine/text.h"
#include "civ3/engine/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/exe_names.h"

civ3::engine::DebugWindow::DebugWindow() { pending = 0; }

void civ3::engine::DebugWindow::reset_debug() {
	DebugWindow* self = this;
	self->pending = 0;
}

civ3::engine::DebugWindow::~DebugWindow() { reset_debug(); }

namespace civ3::engine {

void civ3::engine::DebugWindow::delete_instance(uint32_t flags) {
	this->~DebugWindow();
	if (flags & 1) crt::operator_delete(this);
}

// The surface's deleting destructor jumps to the window's with the same flag.
void civ3::engine::DebugWindow::delete_owned(uint32_t flags) {
	static_cast<DebugWindow*>(Form::from_surface(static_cast<Surface*>(this)))->DebugWindow::delete_instance(flags);
}

uint32_t debug_window_initialize() {
	debug_window_construct_static();
	return debug_window_register();
}

DebugWindow* debug_window_construct_static() { return new (&debug_window()) DebugWindow; }

uint32_t debug_window_register() {
	return platform::lifetime::on_exit(&debug_window_destroy);
}

void debug_window_destroy() { std::destroy_at(&debug_window()); }

} // namespace civ3::engine


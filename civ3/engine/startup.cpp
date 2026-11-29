// jgl's object, which the engine loads before creating its windows.
#include "civ3/engine/startup.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window_state.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "jgl/graphsy.h"

namespace civ3::engine {

uint32_t engine_release_jgl() {
	if (const WindowGraphics graphics = window_graphics()) graphics.release();
	the_jgl() = nullptr;
	return 0;
}

WindowGraphics engine_load_jgl(gaddr<const char> path) {
	// WinMain (0x0056c30b) requests the linked JGL implementation by name.
	if (!path) return WindowGraphics::none();
	const WindowGraphics graphics = jgl::open_graphics().as<WindowGraphics>();
	if (!graphics) engine_release_jgl();
	the_jgl() = graphics.ptr().as<JglObject>();
	return graphics;
}

uint32_t engine_ui_init() {
	// Its region-table destructors flush timer messages even with no active
	// timer. Keep this lifetime: an empty drawing surface still pumps events.
	civ3::storage_t<Surface> temporary_storage{};
	const Surface temporary = civ3::local_view<Surface>(temporary_storage);
	surface_construct(temporary);
	for (uint32_t i = 0; i < 4; ++i) modal_windows()[i] = nullptr;
	debug_trace();
	surface_destruct(temporary);
	return 0;
}

uint32_t engine_ui_shutdown() {
	if (const WindowGraphics graphics = window_graphics()) graphics.shutdown();
	return 0;
}

void window_show(Window window) { window_system().fallback_input() = window; }

} // namespace civ3::engine


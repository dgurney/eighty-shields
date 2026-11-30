// Startup-owned drawing surfaces and their guarded atexit cleanup.
#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/crt/host.h"
#include "civ3/engine/window.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window_graphics.h"

namespace {
CIV3_GLOBAL(window_static_guards, window_static_guards, uint8_t);

void destroy(uint8_t flag, civ3::Surface* surface) {
	const uint8_t guards = window_static_guards();
	if (!(guards & flag)) {
		window_static_guards() = guards | flag;
		civ3::engine::surface_destruct(surface);
	}
}
} // namespace

uint32_t civ3::engine::engine_init_hook() {
	window_event_sink().vtable = CIV3_VTABLE(window_jgl_hook_vtable);
	return 0;
}
civ3::Surface* civ3::engine::engine_construct_surface_a() {
	return surface_construct(&pending_surface());
}
civ3::Surface* civ3::engine::engine_construct_surface_b() {
	return surface_construct(&screen_surface());
}
uint32_t civ3::engine::engine_register_surface_a() {
	return platform::lifetime::on_exit(&engine_destruct_surface_a);
}
uint32_t civ3::engine::engine_register_surface_b() {
	return platform::lifetime::on_exit(&engine_destruct_surface_b);
}
uint32_t civ3::engine::engine_init_surface_a() {
	civ3::engine::engine_construct_surface_a();
	return civ3::engine::engine_register_surface_a();
}
uint32_t civ3::engine::engine_init_surface_b() {
	civ3::engine::engine_construct_surface_b();
	return civ3::engine::engine_register_surface_b();
}
void civ3::engine::engine_destruct_surface_a() {
	destroy(1, &pending_surface());
}
void civ3::engine::engine_destruct_surface_b() {
	destroy(2, &screen_surface());
}

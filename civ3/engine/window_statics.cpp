// Startup-owned drawing surfaces and their guarded atexit cleanup.
#include "civ3/crt/host.h"
#include "civ3/engine/native/window_statics.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/window_graphics.h"


namespace {
CIV3_GLOBAL(window_static_guards, window_static_guards, uint8_t);

void destroy(rc::Cpu& c, uint8_t flag, civ3::Surface surface) {
	const uint8_t guards = window_static_guards(c);
	if (!(guards & flag)) {
		window_static_guards(c) = guards | flag;
		civ3::direct<civ3::engine::surface_destruct>(c, surface);
	}
}
} // namespace

uint32_t civ3::engine::engine_init_hook(rc::Cpu& c) {
	window_event_sink(c).vtable() = CIV3_VTABLE(window_jgl_hook_vtable);
	return 0;
}
CIV3_ADAPTER(engine_init_hook, civ3::engine::engine_init_hook);
uint32_t civ3::engine::engine_construct_surface_a(rc::Cpu& c) {
	return direct<surface_construct>(c, pending_surface(c)).addr;
}
CIV3_ADAPTER(engine_construct_surface_a, civ3::engine::engine_construct_surface_a);
uint32_t civ3::engine::engine_construct_surface_b(rc::Cpu& c) {
	return direct<surface_construct>(c, screen_surface(c)).addr;
}
CIV3_ADAPTER(engine_construct_surface_b, civ3::engine::engine_construct_surface_b);
uint32_t civ3::engine::engine_register_surface_a(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, code_of<&engine_destruct_surface_a>());
}
CIV3_ADAPTER(engine_register_surface_a, civ3::engine::engine_register_surface_a);
uint32_t civ3::engine::engine_register_surface_b(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, code_of<&engine_destruct_surface_b>());
}
CIV3_ADAPTER(engine_register_surface_b, civ3::engine::engine_register_surface_b);
uint32_t civ3::engine::engine_init_surface_a(rc::Cpu& c) {
	civ3::direct<civ3::engine::engine_construct_surface_a>(c);
	return civ3::direct<civ3::engine::engine_register_surface_a>(c);
}
CIV3_ADAPTER(engine_init_surface_a, civ3::engine::engine_init_surface_a);
uint32_t civ3::engine::engine_init_surface_b(rc::Cpu& c) {
	civ3::direct<civ3::engine::engine_construct_surface_b>(c);
	return civ3::direct<civ3::engine::engine_register_surface_b>(c);
}
CIV3_ADAPTER(engine_init_surface_b, civ3::engine::engine_init_surface_b);
void civ3::engine::engine_destruct_surface_a(rc::Cpu& c) {
	destroy(c, 1, pending_surface(c));
}
CIV3_ADAPTER(engine_destruct_surface_a, civ3::engine::engine_destruct_surface_a);
void civ3::engine::engine_destruct_surface_b(rc::Cpu& c) {
	destroy(c, 2, screen_surface(c));
}
CIV3_ADAPTER(engine_destruct_surface_b, civ3::engine::engine_destruct_surface_b);

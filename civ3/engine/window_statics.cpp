// Startup-owned drawing surfaces and their guarded atexit cleanup.
#include "civ3/engine/pcx.h"

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(engine_construct_surface_a);
CIV3_HAND_WRITTEN(engine_construct_surface_b);
CIV3_HAND_WRITTEN(engine_register_surface_a);
CIV3_HAND_WRITTEN(engine_register_surface_b);

namespace {
void destroy(rc::Cpu& c, uint8_t flag, uint32_t surface) {
	const uint8_t guards = rc::rd8(c.mem, civ3::globals::window_static_guards);
	if (!(guards & flag)) {
		rc::wr8(c.mem, civ3::globals::window_static_guards, guards | flag);
		civ3::call_method(c, civ3_surface_destruct, surface);
	}
}
} // namespace

CIV3_CDECL(engine_init_hook) {
	rc::wr32(c.mem, civ3::globals::window_jgl_hook, civ3::globals::window_jgl_hook_vtable);
	return 0;
}
CIV3_CDECL(engine_construct_surface_a) {
	return civ3::call_method(c, civ3_surface_construct, civ3::globals::window_pending_surface);
}
CIV3_CDECL(engine_construct_surface_b) {
	return civ3::call_method(c, civ3_surface_construct, civ3::globals::window_screen_surface);
}
CIV3_CDECL(engine_register_surface_a) {
	return civ3::call(c, civ3_atexit, {civ3::entries::engine_destruct_surface_a});
}
CIV3_CDECL(engine_register_surface_b) {
	return civ3::call(c, civ3_atexit, {civ3::entries::engine_destruct_surface_b});
}
CIV3_CDECL(engine_init_surface_a) {
	civ3::call(c, civ3_engine_construct_surface_a);
	return civ3::call(c, civ3_engine_register_surface_a);
}
CIV3_CDECL(engine_init_surface_b) {
	civ3::call(c, civ3_engine_construct_surface_b);
	return civ3::call(c, civ3_engine_register_surface_b);
}
CIV3_CDECL(engine_destruct_surface_a) {
	destroy(c, 1, civ3::globals::window_pending_surface);
	return 0;
}
CIV3_CDECL(engine_destruct_surface_b) {
	destroy(c, 2, civ3::globals::window_screen_surface);
	return 0;
}

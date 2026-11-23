// jgl's object, which the engine loads before creating its windows.
#include "civ3/guest/override.h"
#include "civ3/engine/pcx.h"

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(debug_trace);
#include "platform/module.h"

CIV3_HAND_WRITTEN(engine_release_jgl);

CIV3_CDECL(engine_release_jgl) {
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x0c);
	if (const uint32_t module = rc::rd32(c.mem, civ3::globals::jgl_module)) {
		platform::module::close(c, module);
		rc::wr32(c.mem, civ3::globals::jgl_module, 0);
	}
	rc::wr32(c.mem, civ3::globals::jgl, 0);
	return 0;
}

namespace {

// The export of jgl.dll that makes its graphics object.
CIV3_STRING(str_get_graphsy_object_ptr, "get_graphsy_object_ptr");

} // namespace

CIV3_CDECL(engine_load_jgl) {
	const uint32_t path = A(0);
	if (!path) return 0;
	const uint32_t module = platform::module::open(c, path);
	rc::wr32(c.mem, civ3::globals::jgl_module, module);
	if (!module) return 0;
	const uint32_t factory = platform::module::symbol(c, module, str_get_graphsy_object_ptr.ptr().addr);
	if (!factory) {
		civ3::call(c, civ3_engine_release_jgl);
		return 0;
	}
	const uint32_t object = civ3::call_indirect(c, factory);
	if (!object) civ3::call(c, civ3_engine_release_jgl);
	rc::wr32(c.mem, civ3::globals::jgl, object);
	return object;
}

CIV3_CDECL(engine_ui_init) {
	// Its region-table destructors flush timer messages even with no active
	// timer. Keep this lifetime: an empty drawing surface still pumps events.
	const uint32_t saved = c.esp;
	c.esp -= sizeof(civ3::SurfaceLayout);
	const civ3::Surface temporary(c, c.esp);
	civ3::call_method(c, civ3_surface_construct, temporary.addr);
	for (uint32_t i = 0; i < 4; ++i) rc::wr32(c.mem, civ3::globals::modal_windows + 4 * i, 0);
	civ3::call(c, civ3_debug_trace);
	civ3::call_method(c, civ3_surface_destruct, temporary.addr);
	c.esp = saved;
	return 0;
}

CIV3_CDECL(engine_ui_shutdown) {
	const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl);
	if (jgl) civ3::call_virtual(c, jgl, 8);
	return 0;
}

CIV3_CDECL(window_show) {
	rc::wr32(c.mem, civ3::globals::engine_input_root, A(0));
	return 0;
}

// jgl's object, which the engine loads before creating its windows.
#include "civ3/engine/native/startup.h"
#include "civ3/engine/window_state.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/native/surface.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "platform/module.h"

namespace civ3::engine {
namespace {

CIV3_GLOBAL(jgl_module, jgl_module, uint32_t);

// The export of jgl.dll that makes its graphics object.
CIV3_STRING(str_get_graphsy_object_ptr, "get_graphsy_object_ptr");

} // namespace

uint32_t engine_release_jgl(rc::Cpu& c) {
	if (const Ptr<WindowGraphics> graphics = window_graphics(c)) graphics->release(c);
	if (const uint32_t module = jgl_module(c)) {
		platform::module::close(c, module);
		jgl_module(c) = 0;
	}
	window_graphics(c) = nullptr;
	return 0;
}

WindowGraphics engine_load_jgl(rc::Cpu& c, gaddr<const char> path) {
	if (!path) return {c, 0};
	const uint32_t module = platform::module::open(c, civ3::to_platform(path));
	jgl_module(c) = module;
	if (!module) return {c, 0};
	const Code<WindowGraphics()> factory =
		civ3::from_platform<Code<WindowGraphics()>>(platform::module::symbol(c, module, civ3::to_platform(str_get_graphsy_object_ptr.ptr())));
	if (!factory) {
		direct<engine_release_jgl>(c);
		return {c, 0};
	}
	const WindowGraphics object = factory(c);
	if (!object) direct<engine_release_jgl>(c);
	window_graphics(c) = object;
	return object;
}

uint32_t engine_ui_init(rc::Cpu& c) {
	// Its region-table destructors flush timer messages even with no active
	// timer. Keep this lifetime: an empty drawing surface still pumps events.
	constexpr uint32_t depth = sizeof(SurfaceLayout);
	const Surface temporary = Frame(c).local<Surface>(depth);
	direct_at<surface_construct>(c, depth, temporary);
	for (uint32_t i = 0; i < 4; ++i) modal_windows(c)[i] = nullptr;
	direct_at<debug_trace>(c, depth);
	direct_at<surface_destruct>(c, depth, temporary);
	return 0;
}

uint32_t engine_ui_shutdown(rc::Cpu& c) {
	if (const Ptr<WindowGraphics> graphics = window_graphics(c)) graphics->shutdown(c);
	return 0;
}

void window_show(rc::Cpu& c, Window window) { input_root(c) = window; }

} // namespace civ3::engine

CIV3_ADAPTER(engine_release_jgl, civ3::engine::engine_release_jgl);
CIV3_ADAPTER(engine_load_jgl, civ3::engine::engine_load_jgl);
CIV3_ADAPTER(engine_ui_init, civ3::engine::engine_ui_init);
CIV3_ADAPTER(engine_ui_shutdown, civ3::engine::engine_ui_shutdown);
CIV3_ADAPTER(window_show, civ3::engine::window_show);

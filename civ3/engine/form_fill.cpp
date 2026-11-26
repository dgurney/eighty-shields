// A form's surface cleared or a rectangle of it filled (form_clear,
// form_fill_area), and its making at a rectangle (window_set_rect). A form
// of flag 0x80000 inside another form instead has its surface copied into
// its parent's at its place, and outlined in the debug colour where one is
// set.
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/surface_drawing.h"

namespace civ3::engine {
namespace {

constexpr uint32_t through_parent = 0x80000;
CIV3_GLOBAL(window_debug_outline, window_debug_outline, uint32_t);

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }

// A plain window answers false to the drawing surface check (slot 0x120).
Form drawing_parent(rc::Cpu& c, Form form) {
	if (form.window().flags() & through_parent) {
		const Window parent = form.window().parent()->as<Window>();
		if (parent && parent.has_drawing_surface(c)) return parent.as<Form>();
	}
	return Form(c, 0);
}

} // namespace

uint32_t form_clear(rc::Cpu& c, Form form, uint32_t colour) {
	const Form parent = drawing_parent(c, form);
	const Surface surface = form.surface();
	if (!parent) {
		direct<surface_clear>(c, surface, colour);
		return previous_result(c);
	}
	const Window window = form.window();
	const uint32_t x = u(window.area_left()) + u(window.left()), y = u(window.area_top()) + u(window.top());
	const JglSurface drawing = drawing_surface(c, surface);
	const uint32_t height = drawing ? drawing.height(c) : 0;
	const uint32_t width = drawing ? drawing.width(c) : 0;
	direct<surface_copy_area>(c, parent.surface(), surface, x, y, 0, 0, width, height);
	const uint32_t debug = window_debug_outline(c);
	if (!debug) return 0;
	const JglSurface outlined = drawing_surface(c, surface);
	const uint32_t h = outlined ? outlined.height(c) : 0, w = outlined ? outlined.width(c) : 0;
	return direct<surface_outline>(c, surface, 0, 0, w - 1, h - 1, debug);
}

uint32_t form_fill_area(rc::Cpu& c, Form form, UiRect area, uint32_t colour) {
	const Form parent = drawing_parent(c, form);
	const Surface surface = form.surface();
	if (!parent) return direct<surface_fill_rect>(c, surface, area.as<Clip>(), colour);
	const Window window = form.window();
	const uint32_t x = u(area.left()) + u(window.left()) + u(window.area_left());
	const uint32_t y = u(area.top()) + u(window.top()) + u(window.area_top());
	direct<surface_copy_area>(c, parent.surface(), surface, x, y, u(area.left()), u(area.top()),
	                          u(area.right()) - u(area.left()), u(area.bottom()) - u(area.top()));
	if (const uint32_t debug = window_debug_outline(c))
		direct<surface_outline>(c, surface, u(area.left()), u(area.top()), u(area.right()) - 1, u(area.bottom()) - 1, debug);
	return 0;
}

uint32_t window_set_rect(rc::Cpu& c, Form form, UiRect area, gaddr<const char> title, uint32_t flags,
                         Window parent, Window refreshed, WindowFrameMetrics frame) {
	if (!area) return 0x10;
	return direct<window_create>(c, form, area.left(), area.top(), area.right() - area.left(), area.bottom() - area.top(),
	                             title, flags, parent, refreshed, frame);
}

} // namespace civ3::engine

CIV3_ADAPTER(form_clear, civ3::engine::form_clear);
CIV3_ADAPTER(form_fill_area, civ3::engine::form_fill_area);
CIV3_ADAPTER(window_set_rect, civ3::engine::window_set_rect);

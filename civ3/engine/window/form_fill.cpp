// A form's surface cleared or a rectangle of it filled (form_clear,
// form_fill_area), and its making at a rectangle (window_set_rect). A form
// of flag 0x80000 inside another form instead has its surface copied into
// its parent's at its place, and outlined in the debug colour where one is
// set.
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"

namespace civ3::engine {
namespace {

constexpr uint32_t through_parent = 0x80000;
CIV3_GLOBAL(window_debug_outline, window_debug_outline, uint32_t);


// A plain window answers false to the drawing surface check (slot 0x120).
Form drawing_parent(Form form) {
	if (form.window().flags() & through_parent) {
		const Window parent = form.window().parent()->as<Window>();
		if (parent && parent.has_drawing_surface()) return parent.as<Form>();
	}
	return Form(0);
}

} // namespace

uint32_t form_clear(Form form, uint32_t colour) {
	const Form parent = drawing_parent(form);
	const Surface surface = form.surface();
	if (!parent) {
		surface_clear(surface, colour);
		return 0u;
	}
	const Window window = form.window();
	const uint32_t x = static_cast<uint32_t>(window.area_left()) + static_cast<uint32_t>(window.left()), y = static_cast<uint32_t>(window.area_top()) + static_cast<uint32_t>(window.top());
	const JglSurface drawing = drawing_surface(surface);
	const uint32_t height = drawing ? drawing.height() : 0;
	const uint32_t width = drawing ? drawing.width() : 0;
	surface_copy_area(parent.surface(), surface, x, y, 0, 0, width, height);
	const uint32_t debug = window_debug_outline();
	if (!debug) return 0;
	const JglSurface outlined = drawing_surface(surface);
	const uint32_t h = outlined ? outlined.height() : 0, w = outlined ? outlined.width() : 0;
	return surface_outline(surface, 0, 0, w - 1, h - 1, debug);
}

uint32_t form_fill_area(Form form, UiRect area, uint32_t colour) {
	const Form parent = drawing_parent(form);
	const Surface surface = form.surface();
	if (!parent) return surface_fill_rect(surface, area.as<Clip>(), colour);
	const Window window = form.window();
	const uint32_t x = static_cast<uint32_t>(area.left()) + static_cast<uint32_t>(window.left()) + static_cast<uint32_t>(window.area_left());
	const uint32_t y = static_cast<uint32_t>(area.top()) + static_cast<uint32_t>(window.top()) + static_cast<uint32_t>(window.area_top());
	surface_copy_area(parent.surface(), surface, x, y, static_cast<uint32_t>(area.left()), static_cast<uint32_t>(area.top()), static_cast<uint32_t>(area.right()) - static_cast<uint32_t>(area.left()), static_cast<uint32_t>(area.bottom()) - static_cast<uint32_t>(area.top()));
	if (const uint32_t debug = window_debug_outline())
		surface_outline(surface, static_cast<uint32_t>(area.left()), static_cast<uint32_t>(area.top()), static_cast<uint32_t>(area.right()) - 1, static_cast<uint32_t>(area.bottom()) - 1, debug);
	return 0;
}

uint32_t window_set_rect(Form form, UiRect area, gaddr<const char> title, uint32_t flags, Window parent, Window refreshed, WindowFrameMetrics frame) {
	if (!area) return 0x10;
	return window_create(form, area.left(), area.top(), area.right() - area.left(), area.bottom() - area.top(), title, flags, parent, refreshed, frame);
}

} // namespace civ3::engine


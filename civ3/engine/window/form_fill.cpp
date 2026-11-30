// A form's surface cleared or a rectangle of it filled (Form::clear,
// Form::fill_area), and its making at a rectangle (Form::set_rect). A form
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
Form* drawing_parent(Form* form) {
	if (form->flags & through_parent) {
		Window* parent = static_cast<Window*>(form->parent);
		if (parent && parent->has_drawing_surface()) return static_cast<Form*>(parent);
	}
	return nullptr;
}

} // namespace

} // namespace civ3::engine

uint32_t civ3::Form::clear(uint32_t colour) {
	Form* form = this;
	Form* parent = engine::drawing_parent(form);
	Surface* surface = form;
	if (!parent) {
		surface->Surface::clear(colour);
		return 0u;
	}
	Window* window = form;
	const uint32_t x = static_cast<uint32_t>(window->area_left) + static_cast<uint32_t>(window->left), y = static_cast<uint32_t>(window->area_top) + static_cast<uint32_t>(window->top);
	JglSurface* drawing = drawing_surface(surface);
	const uint32_t height = drawing ? drawing->get_height() : 0;
	const uint32_t width = drawing ? drawing->get_width() : 0;
	parent->Surface::copy_area(surface, x, y, 0, 0, width, height);
	const uint32_t debug = engine::window_debug_outline();
	if (!debug) return 0;
	JglSurface* outlined = drawing_surface(surface);
	const uint32_t h = outlined ? outlined->get_height() : 0, w = outlined ? outlined->get_width() : 0;
	return surface->Surface::outline(0, 0, w - 1, h - 1, debug);
}

uint32_t civ3::Form::fill_area(UiRect* area, uint32_t colour) {
	Form* form = this;
	Form* parent = engine::drawing_parent(form);
	Surface* surface = form;
	if (!parent) return surface->Surface::fill_rect(static_cast<Clip*>(area), colour);
	Window* window = form;
	const uint32_t x = static_cast<uint32_t>(area->left) + static_cast<uint32_t>(window->left) + static_cast<uint32_t>(window->area_left);
	const uint32_t y = static_cast<uint32_t>(area->top) + static_cast<uint32_t>(window->top) + static_cast<uint32_t>(window->area_top);
	parent->Surface::copy_area(surface, x, y, static_cast<uint32_t>(area->left), static_cast<uint32_t>(area->top), static_cast<uint32_t>(area->right) - static_cast<uint32_t>(area->left), static_cast<uint32_t>(area->bottom) - static_cast<uint32_t>(area->top));
	if (const uint32_t debug = engine::window_debug_outline())
		surface->Surface::outline(static_cast<uint32_t>(area->left), static_cast<uint32_t>(area->top), static_cast<uint32_t>(area->right) - 1, static_cast<uint32_t>(area->bottom) - 1, debug);
	return 0;
}

uint32_t civ3::Form::set_rect(UiRect* area, const char* title, uint32_t flags, Window* parent, Window* refreshed, engine::WindowFrameMetrics* frame) {
	Form* form = this;
	if (!area) return 0x10;
	return form->Form::create(area->left, area->top, area->right - area->left, area->bottom - area->top, title, flags, parent, refreshed, frame);
}


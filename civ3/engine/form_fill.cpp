// A form's surface cleared or a rectangle of it filled (0x00602230 and
// 0x00602360, named window_set_state and window_draw_cursor, guesses that
// predate this), and its making at a rectangle (window_set_rect). A form
// of flag 0x80000 inside another form instead has its surface copied into
// its parent's at its place, and outlined in the debug colour where one is
// set (docs/re/engine-windows.md, "Filling a form").
#include "civ3/ui/controls.h"

CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(surface_outline);
CIV3_HAND_WRITTEN(surface_clear);
CIV3_HAND_WRITTEN(surface_fill_rect);
CIV3_RECOMPILED(window_create);

namespace {

using civ3::Form;

constexpr uint32_t through_parent = 0x80000;

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }

// The form's parent where the form draws through it: a form itself (its
// slot 0x120, which a plain window answers 0).
uint32_t drawing_parent(rc::Cpu& c, Form form) {
	if (!(form.window().flags() & through_parent)) return 0;
	const uint32_t parent = form.window().parent();
	if (!parent || !civ3::call_virtual(c, parent, 0x120)) return 0;
	return parent;
}

int32_t surface_size(rc::Cpu& c, Form form, uint32_t slot) {
	const uint32_t s = form.surface().jgl_surface();
	return s ? static_cast<int32_t>(civ3::call_virtual(c, s, slot)) : 0;
}

} // namespace

// The surface cleared to `color`, or copied into the parent's.
CIV3_THISCALL(window_set_state, 1) {
	const Form form(c, c.ecx);
	const uint32_t parent = drawing_parent(c, form);
	const uint32_t surface = form.surface().addr;
	if (!parent) return civ3::call_method(c, civ3_surface_clear, surface, {A(0)});
	const civ3::Window w = form.window();
	const uint32_t x = u(w.area_left()) + u(w.left()), y = u(w.area_top()) + u(w.top());
	const int32_t height = surface_size(c, form, 0xdc);
	const int32_t width = surface_size(c, form, 0xd8);
	civ3::call_method(c, civ3_surface_copy_area, parent + Form::surface_at, {surface, x, y, 0, 0, u(width), u(height)});
	if (const uint32_t debug = rc::rd32(c.mem, civ3::globals::window_debug_outline)) {
		const int32_t h = surface_size(c, form, 0xdc), wd = surface_size(c, form, 0xd8);
		civ3::call_method(c, civ3_surface_outline, surface, {0, 0, u(wd) - 1, u(h) - 1, debug});
	}
	return c.eax;
}

// The rectangle filled with `color`, or that part of the surface copied
// into the parent's. 0 for the copy.
CIV3_THISCALL(window_draw_cursor, 2) {
	const Form form(c, c.ecx);
	const uint32_t rect = A(0);
	const uint32_t parent = drawing_parent(c, form);
	const uint32_t surface = form.surface().addr;
	if (!parent) return civ3::call_method(c, civ3_surface_fill_rect, surface, {rect, A(1)});
	const civ3::Window w = form.window();
	const civ3::UiRect r(c, rect);
	const uint32_t x = u(r.left()) + u(w.left()) + u(w.area_left());
	const uint32_t y = u(r.top()) + u(w.top()) + u(w.area_top());
	civ3::call_method(c, civ3_surface_copy_area, parent + Form::surface_at,
	                  {surface, x, y, u(r.left()), u(r.top()), u(r.right()) - u(r.left()), u(r.bottom()) - u(r.top())});
	if (const uint32_t debug = rc::rd32(c.mem, civ3::globals::window_debug_outline))
		civ3::call_method(c, civ3_surface_outline, surface,
		                  {u(r.left()), u(r.top()), u(r.right()) - 1, u(r.bottom()) - 1, debug});
	return 0;
}

// The window made at `rect`'s place and size, with the creation's other
// arguments; 0x10 without a rectangle.
CIV3_THISCALL(window_set_rect, 6) {
	const uint32_t rect = A(0);
	if (!rect) return 0x10;
	const civ3::UiRect r(c, rect);
	return civ3::call_method(c, civ3_window_create, c.ecx,
	                         {u(r.left()), u(r.top()), u(r.right()) - u(r.left()), u(r.bottom()) - u(r.top()),
	                          A(1), A(2), A(3), A(4), A(5)});
}

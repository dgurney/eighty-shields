// A form's area drawn again and shown: the windows over it redrawn into the
// screen, back to front, the software cursor's background saved under it,
// and the rectangle presented (docs/re/engine-windows.md, "Redrawing").
#include "civ3/ui/controls.h"
#include "platform/rect.h"

CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(window_to_screen);
CIV3_HAND_WRITTEN(window_redraw_area);
CIV3_HAND_WRITTEN(windows_redraw);
CIV3_HAND_WRITTEN(form_redraw);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_RECOMPILED(window_present_rectangle);

namespace {

using civ3::Form;
using civ3::UiRect;
using civ3::Window;

platform::Rect read(UiRect r) { return {r.left(), r.top(), r.right(), r.bottom()}; }
void write(UiRect r, const platform::Rect& v) {
	r.left() = v.left;
	r.top() = v.top;
	r.right() = v.right;
	r.bottom() = v.bottom;
}

int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) - static_cast<uint32_t>(b)); }

// The form's surface's clip (its jgl surface's slot 0xd4), which a shown
// form has: window_create fails without its surface.
UiRect clip(rc::Cpu& c, Form form) {
	const uint32_t s = form.surface().jgl_surface();
	return UiRect(c, s ? civ3::call_virtual(c, s, 0xd4) : 0);
}

bool shown(rc::Cpu& c, uint32_t window) { return civ3::call_method(c, civ3_window_shown, window) != 0; }

} // namespace

// The form's rectangle (x, y, width, height) drawn again with what is over
// it, invalidated and presented; a hidden form does nothing.
CIV3_THISCALL(form_redraw, 5) {
	const Window window(c, c.ecx);
	if (!shown(c, window.addr)) return c.eax;
	const int32_t x = static_cast<int32_t>(A(0)), y = static_cast<int32_t>(A(1));
	const UiRect area(c, c.esp - 16);
	write(area, {x, y, plus(x, static_cast<int32_t>(A(2))), plus(y, static_cast<int32_t>(A(3)))});
	civ3::method_at(c, 16, civ3_window_redraw_area, window.addr, {area.addr});
	civ3::method_at(c, 16, civ3_window_invalidate, window.addr, {area.addr});
	civ3::call_at(c, 16, civ3_window_present_rectangle, {area.addr});
	return c.eax;
}

// The form's rectangle, or all of its surface's clip, drawn again.
CIV3_THISCALL(window_redraw_rect, 2) {
	const Form form(c, c.ecx);
	const UiRect r = A(0) ? UiRect(c, A(0)) : clip(c, form);
	civ3::call_method(c, civ3_form_redraw, form.addr,
	                  {static_cast<uint32_t>(r.left().get()), static_cast<uint32_t>(r.top().get()),
	                   static_cast<uint32_t>(minus(r.right(), r.left())), static_cast<uint32_t>(minus(r.bottom(), r.top())), 0});
	return 0;
}

// The whole form drawn again: its clip's width (of the second read) and
// height (of the first).
CIV3_THISCALL(window_present, 1) {
	const Form form(c, c.ecx);
	const UiRect first = clip(c, form);
	const UiRect second = clip(c, form);
	civ3::call_method(c, civ3_form_redraw, form.addr,
	                  {0, 0, static_cast<uint32_t>(minus(second.right(), second.left())),
	                   static_cast<uint32_t>(minus(first.bottom(), first.top())), 0});
	return c.eax;
}

// A shown form's surface clip, moved to the screen, presented by jgl
// (slot 0x30). A form without a jgl surface leaves the rectangle unset in
// the original; a shown form always has one (window_create).
CIV3_THISCALL(window_blit, 0) {
	const Form form(c, c.ecx);
	if (!shown(c, form.addr)) return c.eax;
	const UiRect r(c, c.esp - 16);
	write(r, {});
	if (const uint32_t s = form.surface().jgl_surface()) civ3::virtual_at(c, 24, s, 0xd0, {r.addr});
	const uint32_t point = c.esp - 24;
	rc::wr32(c.mem, point, 0);
	rc::wr32(c.mem, point + 4, 0);
	civ3::method_at(c, 24, civ3_window_to_screen, form.addr, {point, point + 4});
	const int32_t dx = static_cast<int32_t>(rc::rd32(c.mem, point)), dy = static_cast<int32_t>(rc::rd32(c.mem, point + 4));
	write(r, {plus(r.left(), dx), plus(r.top(), dy), plus(r.right(), dx), plus(r.bottom(), dy)});
	civ3::virtual_at(c, 24, rc::rd32(c.mem, civ3::globals::jgl), 0x30, {r.addr});
	return c.eax;
}

// The window's rectangle, in its own coordinates (none: everything), drawn
// again by windows_redraw. The original keeps the offset in its argument's
// slot, which no caller reads after the call.
CIV3_THISCALL(window_redraw_area, 1) {
	const Window window(c, c.ecx);
	const uint32_t rect = A(0);
	if (!rect) {
		civ3::call(c, civ3_windows_redraw, {0, window.addr});
		return c.eax;
	}
	const uint32_t x = c.esp + 4, y = c.esp - 20;
	rc::wr32(c.mem, x, 0);
	rc::wr32(c.mem, y, 0);
	civ3::method_at(c, 24, civ3_window_to_screen, window.addr, {x, y});
	const int32_t dx = static_cast<int32_t>(rc::rd32(c.mem, x)), dy = static_cast<int32_t>(rc::rd32(c.mem, y));
	const UiRect from(c, rect), screen(c, c.esp - 16);
	write(screen, {plus(from.left(), dx), plus(from.top(), dy), plus(from.right(), dx), plus(from.bottom(), dy)});
	civ3::call_at(c, 24, civ3_windows_redraw, {screen.addr, window.addr});
	return c.eax;
}

// The screen's rectangle (none: everything) drawn again: each window of the
// drawing order from the top down asked to draw it (a framed one's frame,
// slot 0x140 with -1, then its drawing owner's slot 0x13c), then the
// software cursor's background saved again where the rectangle covers it.
// The original would start from the window named at ui_defaults+0x18 and
// stop at `from`'s owner, but nothing sets that cell
// (docs/re/engine-windows.md, "The window manager").
CIV3_CDECL(windows_redraw) {
	const uint32_t rect = A(0);
	const int32_t count = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::window_drawing_count));
	if (!count) return c.eax;
	for (int32_t i = count - 1; i >= 0; --i) {
		const uint32_t at = civ3::globals::window_drawing_order + 4 * static_cast<uint32_t>(i);
		if (!shown(c, rc::rd32(c.mem, at))) continue;
		const Window window(c, rc::rd32(c.mem, at));
		if (window.style() & Window::child) civ3::call_virtual(c, window.addr, 0x140, {rect, 0xffffffff});
		civ3::call_virtual(c, window.routing_root(), 0x13c, {rect});
	}
	const uint32_t cursor = rc::rd32(c.mem, civ3::globals::window_cursor_sprite);
	if (!cursor) return c.eax;
	const int32_t cx = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::window_cursor_x));
	const int32_t cy = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::window_cursor_y));
	platform::Rect r{cx, cy, plus(cx, static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::window_cursor_width))),
	                 plus(cy, static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::window_cursor_height)))};
	if (rect) {
		r = r.intersect(read(UiRect(c, rect)));
		if (r.empty()) return c.eax;
	}
	civ3::call_method(c, civ3_surface_copy_area, civ3::globals::window_screen_surface,
	                  {civ3::globals::window_pending_surface, static_cast<uint32_t>(r.left), static_cast<uint32_t>(r.top),
	                   static_cast<uint32_t>(minus(r.left, cx)), static_cast<uint32_t>(minus(r.top, cy)),
	                   static_cast<uint32_t>(minus(r.right, r.left)), static_cast<uint32_t>(minus(r.bottom, r.top))});
	return c.eax;
}

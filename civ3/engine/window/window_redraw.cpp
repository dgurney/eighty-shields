// A form's area drawn again and shown: the windows over it redrawn into the
// screen, back to front, the software cursor's background saved under it,
// and the rectangle presented.
#include "civ3/guest/global.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window_graphics.h"
#include "platform/rect.h"

namespace civ3::engine {
namespace {

platform::Rect read(UiRect* r) { return {r->left, r->top, r->right, r->bottom}; }
void write(UiRect* r, const platform::Rect& v) {
	r->left = v.left;
	r->top = v.top;
	r->right = v.right;
	r->bottom = v.bottom;
}

// The form's surface's clip (its jgl surface's slot 0xd4), which a shown
// form has: window_create fails without its surface.
UiRect* clip(Form* form) {
	WindowSurface* surface = static_cast<WindowSurface*>(form->jgl_surface);
	return surface ? surface->bounds_rect() : nullptr;
}

} // namespace

} // namespace civ3::engine

// The form's rectangle (x, y, width, height) drawn again with what is over
// it, invalidated and presented; a hidden form does nothing.
void civ3::Window::redraw(int32_t x, int32_t y, int32_t width, int32_t height, uint32_t) {
	Window* window = this;
	if (!window->Window::shown()) return;
	UiRect area_storage{};
	UiRect* area = &area_storage;
	engine::write(area, {x, y, x + width, y + height});
	window->Window::redraw_area(area);
	window->Window::invalidate(area);
	engine::window_present_rectangle(area);
}

// The form's rectangle, or all of its surface's clip, drawn again.
uint32_t civ3::Form::redraw_rect(UiRect* rect, uint32_t) {
	Form* form = this;
	UiRect* r = rect ? rect : engine::clip(form);
	static_cast<Window*>(form)->Window::redraw(r->left, r->top, r->right - r->left, r->bottom - r->top, 0);
	return 0;
}

// The whole form drawn again: its clip's width (of the second read) and
// height (of the first).
void civ3::Form::present_window(uint32_t) {
	Form* form = this;
	UiRect* first = engine::clip(form);
	UiRect* second = engine::clip(form);
	static_cast<Window*>(form)->Window::redraw(0, 0, second->right - second->left, first->bottom - first->top, 0);
}

// A shown form's surface clip, moved to the screen, presented by jgl
// (slot 0x30). A form without a jgl surface leaves the rectangle unset in
// the original; a shown form always has one (window_create).
uint32_t civ3::Form::blit() {
	Form* form = this;
	Window* window = static_cast<Window*>(form);
	if (!window->Window::shown()) return 0;

	UiRect r_storage{};
	UiRect* r = &r_storage;
	engine::write(r, {});
	if (engine::WindowSurface* surface = static_cast<engine::WindowSurface*>(form->jgl_surface)) surface->get_bounds(r);
	int32_t y_storage{};
	int32_t x_storage{};
	int32_t& x = x_storage, &y = y_storage;
	x = 0;
	y = 0;
	window->Window::to_screen(&x, &y);
	const int32_t dx = x, dy = y;
	engine::write(r, {r->left + dx, r->top + dy, r->right + dx, r->bottom + dy});
	return engine::window_graphics()->invalidate_window(r);
}

// The window's rectangle, in its own coordinates (none: everything), drawn
// again by windows_redraw.
void civ3::Window::redraw_area(UiRect* from) {
	Window* window = this;
	int32_t x_storage{};
	if (!from) {
		engine::windows_redraw(from, window);
		return;
	}

	int32_t y_storage{};
	int32_t& x = x_storage, &y = y_storage;
	x = 0;
	y = 0;
	window->Window::to_screen(&x, &y);
	const int32_t dx = x, dy = y;
	UiRect screen_storage{};
	UiRect* screen = &screen_storage;
	engine::write(screen, {from->left + dx, from->top + dy, from->right + dx, from->bottom + dy});
	engine::windows_redraw(screen, window);
}

namespace civ3::engine {

// The screen's rectangle (none: everything) drawn again: each window of the
// drawing order from the top down asked to draw it (a framed one's frame,
// slot 0x140 with -1, then its drawing owner's slot 0x13c), then the
// software cursor's background saved again where the rectangle covers it.
// The original would start from the window named at ui_defaults+0x18 and
// stop at `from`'s owner, but nothing sets that cell.
void windows_redraw(UiRect* rect, Window*) {
	const int32_t count = static_cast<int32_t>(window_drawing_count());
	if (!count) return;
	for (int32_t i = count - 1; i >= 0; --i) {
		Window* window = window_drawing_order()[i];
		if (!window->Window::shown()) continue;
		if (window->style & Window::child) window->paint_frame(rect, -1);
		static_cast<Window*>(window->routing_root)->paint_surface(rect);
	}
	if (!window_cursor_sprite()) return;
	const int32_t cx = window_cursor_x(), cy = window_cursor_y();
	platform::Rect r{cx, cy, cx + (static_cast<int32_t>(window_cursor_width())),
	                 cy + (static_cast<int32_t>(window_cursor_height()))};
	if (rect) {
		r = r.intersect(read(rect));
		if (r.empty()) return;
	}
	screen_surface().Surface::copy_area(&pending_surface(), r.left, r.top, r.left - cx, r.top - cy, r.right - r.left, r.bottom - r.top);
}

} // namespace civ3::engine


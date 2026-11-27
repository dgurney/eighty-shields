// A form's area drawn again and shown: the windows over it redrawn into the
// screen, back to front, the software cursor's background saved under it,
// and the rectangle presented.
#include "civ3/guest/frame.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/engine/window_graphics.h"
#include "platform/rect.h"

namespace civ3::engine {
namespace {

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
UiRect clip(Form form) {
	const WindowSurface surface = form.surface().jgl_surface()->as<WindowSurface>();
	return surface ? surface.bounds() : UiRect(0);
}

} // namespace

// The form's rectangle (x, y, width, height) drawn again with what is over
// it, invalidated and presented; a hidden form does nothing.
void form_redraw(Window window, int32_t x, int32_t y, int32_t width, int32_t height, uint32_t) {
	if (!window_shown(window)) return;
	civ3::storage_t<UiRect> area_storage{};
	const UiRect area = civ3::local_view<UiRect>(area_storage);
	write(area, {x, y, plus(x, width), plus(y, height)});
	window_redraw_area(window, area);
	window_invalidate(window, area);
	window_present_rectangle(area);
}

// The form's rectangle, or all of its surface's clip, drawn again.
uint32_t window_redraw_rect(Form form, UiRect rect, uint32_t) {
	const UiRect r = rect ? rect : clip(form);
	form_redraw(form.as<Window>(), r.left(), r.top(), minus(r.right(), r.left()), minus(r.bottom(), r.top()), 0);
	return 0;
}

// The whole form drawn again: its clip's width (of the second read) and
// height (of the first).
void window_present(Form form, uint32_t) {
	const UiRect first = clip(form);
	const UiRect second = clip(form);
	form_redraw(form.as<Window>(), 0, 0, minus(second.right(), second.left()), minus(first.bottom(), first.top()), 0);
}

// A shown form's surface clip, moved to the screen, presented by jgl
// (slot 0x30). A form without a jgl surface leaves the rectangle unset in
// the original; a shown form always has one (window_create).
uint32_t window_blit(Form form) {
	const Window window = form.as<Window>();
	if (!window_shown(window)) return 0;

	civ3::storage_t<UiRect> r_storage{};
	const UiRect r = civ3::local_view<UiRect>(r_storage);
	write(r, {});
	if (const WindowSurface surface = form.surface().jgl_surface()->as<WindowSurface>()) surface.get_bounds(r);
	civ3::storage_t<int32_t> y_storage{};
	civ3::storage_t<int32_t> x_storage{};
	const Local<int32_t> x = civ3::local_view<int32_t>(x_storage), y = civ3::local_view<int32_t>(y_storage);
	x.set(0);
	y.set(0);
	window_to_screen(window, x.ptr(), y.ptr());
	const int32_t dx = x, dy = y;
	write(r, {plus(r.left(), dx), plus(r.top(), dy), plus(r.right(), dx), plus(r.bottom(), dy)});
	return window_graphics()->invalidate_window(r);
}

// The window's rectangle, in its own coordinates (none: everything), drawn
// again by windows_redraw.
void window_redraw_area(Window window, UiRect from) {
	civ3::storage_t<int32_t> x_storage{};
	if (!from) {
		windows_redraw(from, window);
		return;
	}

	civ3::storage_t<int32_t> y_storage{};
	const Local<int32_t> x = civ3::local_view<int32_t>(x_storage), y = civ3::local_view<int32_t>(y_storage);
	x.set(0);
	y.set(0);
	window_to_screen(window, x.ptr(), y.ptr());
	const int32_t dx = x, dy = y;
	civ3::storage_t<UiRect> screen_storage{};
	const UiRect screen = civ3::local_view<UiRect>(screen_storage);
	write(screen, {plus(from.left(), dx), plus(from.top(), dy), plus(from.right(), dx), plus(from.bottom(), dy)});
	windows_redraw(screen, window);
}

// The screen's rectangle (none: everything) drawn again: each window of the
// drawing order from the top down asked to draw it (a framed one's frame,
// slot 0x140 with -1, then its drawing owner's slot 0x13c), then the
// software cursor's background saved again where the rectangle covers it.
// The original would start from the window named at ui_defaults+0x18 and
// stop at `from`'s owner, but nothing sets that cell.
void windows_redraw(UiRect rect, Window) {
	const int32_t count = static_cast<int32_t>(window_drawing_count().get());
	if (!count) return;
	for (int32_t i = count - 1; i >= 0; --i) {
		const Window window = *window_drawing_order()[i];
		if (!window_shown(window)) continue;
		if (window.style() & Window::child) window.paint_frame(rect, -1);
		Window(window.routing_root()).paint_surface(rect);
	}
	if (!cursor_sprite()) return;
	const int32_t cx = cursor_x(), cy = cursor_y();
	platform::Rect r{cx, cy, plus(cx, static_cast<int32_t>(cursor_width().get())),
	                 plus(cy, static_cast<int32_t>(cursor_height().get()))};
	if (rect) {
		r = r.intersect(read(rect));
		if (r.empty()) return;
	}
	surface_copy_area(screen_surface(), pending_surface(), r.left, r.top, minus(r.left, cx), minus(r.top, cy), minus(r.right, r.left), minus(r.bottom, r.top));
}

} // namespace civ3::engine


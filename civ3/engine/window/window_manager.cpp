// The window manager: the root windows, front to back, the drawing order
// that windows_update makes of the shown windows, back to front, and each
// window's clipping rectangle, its frame's on the screen cut by its
// parents'.
#include "civ3/globals.h"
#include "civ3/engine/state.h"
#include "civ3/engine/window.h"
#include "civ3/ui/controls.h"
#include "civ3/engine/window_graphics.h"
#include "platform/rect.h"

namespace civ3::engine {
namespace {

using civ3::UiRect;
using civ3::Window;

// The root windows (window_roots, window_root_count), whose top is first;
// a window of flag 0x2000000 stays at the back.
constexpr uint32_t stays_back = 0x2000000;
// A child of flag 0x20 is drawn after its siblings, over them, and takes
// its parent's clip as its own; one of 0x8000 is clipped by its parent's
// outer rectangle rather than its client area.
constexpr uint32_t over_siblings = 0x20, clipped_by_frame = 0x8000;

int32_t root_count() { return window_root_count(); }
void set_root_count(int32_t n) { window_root_count() = n; }
Window* root(int32_t i) { return window_roots()[i]; }
void set_root(int32_t i, Window* w) { window_roots()[i] = w; }

// The roots 0..i-1 moved one place back, and the window at the front.
void to_front(int32_t i, Window* window) {
	for (; i > 0; --i) set_root(i, root(i - 1));
	set_root(0, window);
}

// The screen surface's jgl surface. The exit destroys the surface before the
// roots that are still open, whose ends refresh the clips; its destructor's
// release has cleared the field the original reads then, so none.
WindowSurface* screen_jgl_surface() {
	if (screen_surface_ended()) return nullptr;
	return static_cast<WindowSurface*>(screen_surface().jgl_surface);
}

platform::Rect read(UiRect* r) { return {r->left, r->top, r->right, r->bottom}; }
void write(UiRect* r, const platform::Rect& v) {
	r->left = v.left;
	r->top = v.top;
	r->right = v.right;
	r->bottom = v.bottom;
}
void copy(UiRect* into, UiRect* from) { write(into, read(from)); }

// A rectangle's size from its origin, as the original subtracts: 32-bit.
platform::Rect extent(int32_t left, int32_t top, int32_t right, int32_t bottom) {
	return {0, 0, right - left, bottom - top};
}

} // namespace

} // namespace civ3::engine

// A window put at the top: in its parent's children, or of the roots.
void civ3::Window::register_window() {
	Window* window = this;
	if (window->parent) static_cast<civ3::Window*>(window->parent)->Window::raise_child(window);
	else civ3::engine::window_raise_root(window);
}

// A new root, at the front unless it stays at the back.
void civ3::engine::window_register_root(Window* window) {
	if (!window) return;
	const int32_t count = engine::root_count();
	if (window->flags & engine::stays_back) engine::set_root(count, window);
	else engine::to_front(count, window);
	engine::set_root_count(count + 1);
}

// A root taken out of the roots, then closed (its slot 8); the count goes
// down before the close, the array closes up after it.
void civ3::engine::window_unregister_root(Window* window) {
	if (!window) return;
	int32_t i = 0;
	while (i < engine::root_count() && engine::root(i) != window) ++i;
	if (i >= engine::root_count()) return;
	engine::set_root_count(engine::root_count() - 1);
	window->close();
	for (; i < engine::root_count(); ++i) engine::set_root(i, engine::root(i + 1));
}

// A root brought to the front, then the drawing order made again.
void civ3::engine::window_raise_root(Window* window) {
	if (!window || (window->flags & engine::stays_back)) return;
	for (int32_t i = 0; i < engine::root_count(); ++i) {
		if (engine::root(i) == window) {
			engine::to_front(i, window);
			break;
		}
	}
	civ3::engine::windows_update();
}

// The shown windows under `window`, then it, appended to the drawing order:
// its children last to first as the array holds them, those over their
// siblings after the others (where the window owns its drawing). The
// original also stops at a window named at ui_defaults+0x18, which nothing
// sets.
void civ3::Window::append_drawing_order() {
	Window* window = this;
	for (int32_t i = 0; i < window->descendant_count; ++i) {
		Window* child = window->descendants[i];
		if (!(child->flags & engine::over_siblings) && civ3::engine::is_window_shown(child))
			static_cast<civ3::Window*>(window->descendants[i])->Window::append_drawing_order();
	}
	for (int32_t i = 0; i < window->descendant_count; ++i) {
		if (window->routing_root != window) continue;
		Window* child = window->descendants[i];
		if ((child->flags & engine::over_siblings) && civ3::engine::is_window_shown(child))
			static_cast<civ3::Window*>(window->descendants[i])->Window::append_drawing_order();
	}
	if (civ3::engine::is_window_shown(window)) {
		const uint32_t count = engine::window_drawing_count();
		engine::window_drawing_order()[static_cast<int32_t>(count)] = window;
		engine::window_drawing_count() = count + 1;
	}
}

namespace civ3::engine {

// Every open root's clip from the screen's (its surface's slot 0xd0). With
// no screen surface, which only the shutdown's release of jgl leaves (the
// exit's destruction of open roots, engine_windows.rs's SHUTDOWN_REACHED),
// the original passes a rectangle it never set; this one passes an empty
// one. Only the roots being destroyed get that clip, and nothing draws them
// again: every presentation goes through jgl (Form::blit's slot 0x30).
void windows_refresh_clips() {
	UiRect screen_storage{};
	UiRect* screen = &screen_storage;
	write(screen, {});
	if (WindowSurface* surface = screen_jgl_surface()) surface->get_bounds(screen);
	for (int32_t i = 0; i < root_count(); ++i) {
		Window* window = static_cast<Window*>(root(i));
		if (window->style & Window::open_style)
			window->Window::update_clip(screen);
	}
}

// The drawing order made anew from the open roots, back to front, then the
// clips.
void windows_update() {
	window_drawing_count() = 0;
	for (int32_t i = 0; i < root_count(); ++i) {
		Window* window = static_cast<Window*>(root(i));
		if (window->style & Window::open_style)
			window->Window::append_drawing_order();
	}
	windows_refresh_clips();
}

} // namespace civ3::engine

// The window's frame and client area invalidated, then cut by `enclosing`
// for its children; a shown window keeps `enclosing` as its clip if it is
// drawn over its siblings, the screen surface's clip otherwise.
void civ3::Window::update_clip(UiRect* enclosing) {
	Window* window = this;
	UiRect inner_storage{};
	UiRect outer_storage{};
	UiRect* outer = &outer_storage, *inner = &inner_storage;
	engine::write(outer, engine::extent(window->left, window->top, window->right, window->bottom));
	window->Window::invalidate_child(outer);
	engine::write(inner, engine::extent(window->area_left, window->area_top, window->area_right, window->area_bottom));
	window->Window::invalidate(inner);
	engine::write(inner, engine::read(inner).intersect(engine::read(enclosing)));
	engine::write(outer, engine::read(outer).intersect(engine::read(enclosing)));
	for (int32_t i = 0; i < window->descendant_count; ++i) {
		Window* child = window->descendants[i];
		if (!child->Window::shown()) continue;
		UiRect* clip = (static_cast<Window*>(window->descendants[i])->flags & engine::clipped_by_frame) ? outer : inner;
		static_cast<Window*>(window->descendants[i])->Window::update_clip(clip);
	}
	if (!window->Window::shown()) return;
	if (window->flags & engine::over_siblings) {
		engine::copy(&window->clip_area, enclosing);
		return;
	}
	engine::WindowSurface* surface = engine::screen_jgl_surface();
	if (!surface || !surface->bounds_rect()) return;
	engine::WindowSurface* again = engine::screen_jgl_surface();
	engine::copy(&window->clip_area, again ? again->bounds_rect() : nullptr);
}

// The window moved to (x, y), its frame's corner if it has one, else its
// client area's, then its clip made again.
uint32_t civ3::Window::move(uint32_t x, uint32_t y) {
	Window* window = this;
	if (window->style & Window::child) {
		const int32_t dx = static_cast<int32_t>(x) - window->left;
		const int32_t dy = static_cast<int32_t>(y) - window->top;
		window->left += dx;
		window->right += dx;
		window->top += dy;
		window->bottom += dy;
	} else {
		const int32_t dx = static_cast<int32_t>(x) - window->area_left;
		const int32_t dy = static_cast<int32_t>(y) - window->area_top;
		window->area_left += dx;
		window->area_right += dx;
		window->area_top += dy;
		window->area_bottom += dy;
	}
	window->Window::update_clip(&window->clip_area);
	return 0;
}

// The window moved to the middle of the screen, in its parent's coordinates
// where it has one.
void civ3::Window::center() {
	Window* window = this;
	const bool framed = window->style & Window::child;
	const int32_t width = civ3::ui::screen_width();
	const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(framed ? window->left : window->area_left) -
	                                       static_cast<uint32_t>(framed ? window->right : window->area_right) +
	                                       static_cast<uint32_t>(width)) / 2;
	const int32_t height = civ3::ui::screen_height();
	const int32_t y = static_cast<int32_t>(static_cast<uint32_t>(framed ? window->top : window->area_top) -
	                                       static_cast<uint32_t>(framed ? window->bottom : window->area_bottom) +
	                                       static_cast<uint32_t>(height)) / 2;

	int32_t target_y_storage{};
	int32_t target_x_storage{};
	int32_t& target_x = target_x_storage, &target_y = target_y_storage;
	target_x = x;
	target_y = y;
	if (window->parent) static_cast<Window*>(window->parent)->Window::from_screen(&target_x, &target_y);
	window->Window::move(static_cast<uint32_t>(target_x), static_cast<uint32_t>(target_y));
}


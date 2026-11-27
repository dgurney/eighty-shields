// The window manager: the root windows, front to back, the drawing order
// that windows_update makes of the shown windows, back to front, and each
// window's clipping rectangle, its frame's on the screen cut by its
// parents'.
#include "civ3/guest/frame.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/engine/native/window_raise_child.h"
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

CIV3_GLOBAL(window_root_count, window_root_count, int32_t);
CIV3_GLOBAL(window_roots, window_roots, gaddr<Window>[0x200 / sizeof(uint32_t)]);

int32_t root_count() { return window_root_count(); }
void set_root_count(int32_t n) { window_root_count() = n; }
gaddr<Window> root(int32_t i) { return window_roots()[i].get(); }
void set_root(int32_t i, gaddr<Window> w) { window_roots()[i].set(w); }

// The roots 0..i-1 moved one place back, and the window at the front.
void to_front(int32_t i, Window window) {
	for (; i > 0; --i) set_root(i, root(i - 1));
	set_root(0, window.ptr());
}

bool shown(Window window) { return civ3::engine::window_shown(window) != 0; }

WindowSurface screen_jgl_surface() { return screen_surface().jgl_surface()->as<WindowSurface>(); }

platform::Rect read(UiRect r) { return {r.left(), r.top(), r.right(), r.bottom()}; }
void write(UiRect r, const platform::Rect& v) {
	r.left() = v.left;
	r.top() = v.top;
	r.right() = v.right;
	r.bottom() = v.bottom;
}
void copy(UiRect into, UiRect from) { write(into, read(from)); }

// A rectangle's size from its origin, as the original subtracts: 32-bit.
platform::Rect extent(int32_t left, int32_t top, int32_t right, int32_t bottom) {
	return {0, 0, static_cast<int32_t>(static_cast<uint32_t>(right) - static_cast<uint32_t>(left)),
	        static_cast<int32_t>(static_cast<uint32_t>(bottom) - static_cast<uint32_t>(top))};
}

int32_t plus(int32_t a, uint32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + b); }

} // namespace

// A window put at the top: in its parent's children, or of the roots.
void window_register(const civ3::Window window) {
	if (window.parent()) civ3::engine::window_raise_child(window.parent()->as<civ3::Window>(), window);
	else civ3::engine::window_raise_root(window);
}

// A new root, at the front unless it stays at the back.
void window_register_root(const Window window) {
	if (!window) return;
	const int32_t count = root_count();
	if (window.flags() & stays_back) set_root(count, window.ptr());
	else to_front(count, window);
	set_root_count(count + 1);
}

// A root taken out of the roots, then closed (its slot 8); the count goes
// down before the close, the array closes up after it.
void window_unregister_root(const Window window) {
	if (!window) return;
	int32_t i = 0;
	while (i < root_count() && root(i) != window) ++i;
	if (i >= root_count()) return;
	set_root_count(root_count() - 1);
	window.close();
	for (; i < root_count(); ++i) set_root(i, root(i + 1));
}

// A root brought to the front, then the drawing order made again.
void window_raise_root(const Window window) {
	if (!window || (window.flags() & stays_back)) return;
	for (int32_t i = 0; i < root_count(); ++i) {
		if (root(i) == window) {
			to_front(i, window);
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
void windows_append_drawing_order(const civ3::Window window) {
	for (int32_t i = 0; i < window.descendant_count(); ++i) {
		const Window child = *window.descendants()[i];
		if (!(child.flags() & over_siblings) && shown(child))
			civ3::engine::windows_append_drawing_order(civ3::Window(window.descendants()[i]));
	}
	for (int32_t i = 0; i < window.descendant_count(); ++i) {
		if (window.routing_root() != window) continue;
		const Window child = *window.descendants()[i];
		if ((child.flags() & over_siblings) && shown(child))
			civ3::engine::windows_append_drawing_order(civ3::Window(window.descendants()[i]));
	}
	if (shown(window)) {
		const uint32_t count = window_drawing_count();
		window_drawing_order()[count] = window;
		window_drawing_count() = count + 1;
	}
}

// Every open root's clip from the screen's (its surface's slot 0xd0). With
// no screen surface, which only the shutdown's release of jgl leaves (the
// exit's destruction of open roots, engine_windows.rs's SHUTDOWN_REACHED),
// the original passes a rectangle it never set; this one passes an empty
// one. Only the roots being destroyed get that clip, and nothing draws them
// again: every presentation goes through jgl (window_blit's slot 0x30).
void windows_refresh_clips() {
	civ3::storage_t<UiRect> screen_storage{};
	const UiRect screen = civ3::local_view<UiRect>(screen_storage);
	write(screen, {});
	if (const WindowSurface surface = screen_jgl_surface()) surface.get_bounds(screen);
	for (int32_t i = 0; i < root_count(); ++i) {
		const Window window = Window(root(i));
		if (window.style() & Window::open_style)
			window_update_clip(window, screen);
	}
}

// The drawing order made anew from the open roots, back to front, then the
// clips.
void windows_update() {
	window_drawing_count() = 0;
	for (int32_t i = 0; i < root_count(); ++i) {
		const Window window = Window(root(i));
		if (window.style() & Window::open_style)
			civ3::engine::windows_append_drawing_order(window);
	}
	windows_refresh_clips();
}

// The window's frame and client area invalidated, then cut by `enclosing`
// for its children; a shown window keeps `enclosing` as its clip if it is
// drawn over its siblings, the screen surface's clip otherwise.
void window_update_clip(Window window, UiRect enclosing) {
	civ3::storage_t<UiRect> inner_storage{};
	civ3::storage_t<UiRect> outer_storage{};
	const UiRect outer = civ3::local_view<UiRect>(outer_storage), inner = civ3::local_view<UiRect>(inner_storage);
	write(outer, extent(window.left(), window.top(), window.right(), window.bottom()));
	window_invalidate_child(window, outer);
	write(inner, extent(window.area_left(), window.area_top(), window.area_right(), window.area_bottom()));
	window_invalidate(window, inner);
	write(inner, read(inner).intersect(read(enclosing)));
	write(outer, read(outer).intersect(read(enclosing)));
	for (int32_t i = 0; i < window.descendant_count(); ++i) {
		const Window child = *window.descendants()[i];
		if (!civ3::engine::window_shown(child)) continue;
		const UiRect clip = (Window(window.descendants()[i]).flags() & clipped_by_frame) ? outer : inner;
		window_update_clip(Window(window.descendants()[i]), clip);
	}
	if (!civ3::engine::window_shown(window)) return;
	if (window.flags() & over_siblings) {
		copy(window.clip_area(), enclosing);
		return;
	}
	const WindowSurface surface = screen_jgl_surface();
	if (!surface || !surface.bounds()) return;
	const WindowSurface again = screen_jgl_surface();
	copy(window.clip_area(), again ? again.bounds() : UiRect(0));
}

// The window moved to (x, y), its frame's corner if it has one, else its
// client area's, then its clip made again.
uint32_t window_move(Window window, uint32_t x, uint32_t y) {
	if (window.style() & Window::child) {
		const uint32_t dx = x - static_cast<uint32_t>(window.left().get());
		const uint32_t dy = y - static_cast<uint32_t>(window.top().get());
		window.left() = plus(window.left(), dx);
		window.right() = plus(window.right(), dx);
		window.top() = plus(window.top(), dy);
		window.bottom() = plus(window.bottom(), dy);
	} else {
		const uint32_t dx = x - static_cast<uint32_t>(window.area_left().get());
		const uint32_t dy = y - static_cast<uint32_t>(window.area_top().get());
		window.area_left() = plus(window.area_left(), dx);
		window.area_right() = plus(window.area_right(), dx);
		window.area_top() = plus(window.area_top(), dy);
		window.area_bottom() = plus(window.area_bottom(), dy);
	}
	window_update_clip(window, window.clip_area());
	return 0;
}

// The window moved to the middle of the screen, in its parent's coordinates
// where it has one.
void window_center(Window window) {
	const bool framed = window.style() & Window::child;
	const int32_t width = civ3::ui::screen_width();
	const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(framed ? window.left() : window.area_left()) -
	                                       static_cast<uint32_t>(framed ? window.right() : window.area_right()) +
	                                       static_cast<uint32_t>(width)) / 2;
	const int32_t height = civ3::ui::screen_height();
	const int32_t y = static_cast<int32_t>(static_cast<uint32_t>(framed ? window.top() : window.area_top()) -
	                                       static_cast<uint32_t>(framed ? window.bottom() : window.area_bottom()) +
	                                       static_cast<uint32_t>(height)) / 2;

	civ3::storage_t<int32_t> target_y_storage{};
	civ3::storage_t<int32_t> target_x_storage{};
	Local<int32_t> target_x = civ3::local_view<int32_t>(target_x_storage), target_y = civ3::local_view<int32_t>(target_y_storage);
	target_x = x;
	target_y = y;
	if (window.parent()) window_from_screen(window.parent()->as<Window>(), target_x.ptr(), target_y.ptr());
	window_move(window, static_cast<uint32_t>(target_x.get()), static_cast<uint32_t>(target_y.get()));
}

} // namespace civ3::engine


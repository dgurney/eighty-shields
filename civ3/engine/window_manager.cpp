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

int32_t root_count(rc::Cpu& c) { return window_root_count(c); }
void set_root_count(rc::Cpu& c, int32_t n) { window_root_count(c) = n; }
gaddr<Window> root(rc::Cpu& c, int32_t i) { return window_roots(c)[i].get(); }
void set_root(rc::Cpu& c, int32_t i, gaddr<Window> w) { window_roots(c)[i].set(w); }

// The roots 0..i-1 moved one place back, and the window at the front.
void to_front(rc::Cpu& c, int32_t i, Window window) {
	for (; i > 0; --i) set_root(c, i, root(c, i - 1));
	set_root(c, 0, window.ptr());
}

bool shown(rc::Cpu& c, Window window) { return civ3::direct<civ3::engine::window_shown>(c,
	window) != 0; }

WindowSurface screen_jgl_surface(rc::Cpu& c) { return screen_surface(c).jgl_surface()->as<WindowSurface>(); }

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
void window_register(rc::Cpu& c, const civ3::Window window) {
	if (window.parent()) civ3::direct<civ3::engine::window_raise_child>(c, window.parent()->as<civ3::Window>(),
		window);
	else civ3::direct<civ3::engine::window_raise_root>(c, window);
}

// A new root, at the front unless it stays at the back.
void window_register_root(rc::Cpu& c, const Window window) {
	if (!window) return;
	const int32_t count = root_count(c);
	if (window.flags() & stays_back) set_root(c, count, window.ptr());
	else to_front(c, count, window);
	set_root_count(c, count + 1);
}

// A root taken out of the roots, then closed (its slot 8); the count goes
// down before the close, the array closes up after it.
void window_unregister_root(rc::Cpu& c, const Window window) {
	if (!window) return;
	int32_t i = 0;
	while (i < root_count(c) && root(c, i) != window) ++i;
	if (i >= root_count(c)) return;
	set_root_count(c, root_count(c) - 1);
	window.close(c);
	for (; i < root_count(c); ++i) set_root(c, i, root(c, i + 1));
}

// A root brought to the front, then the drawing order made again.
void window_raise_root(rc::Cpu& c, const Window window) {
	if (!window || (window.flags() & stays_back)) return;
	for (int32_t i = 0; i < root_count(c); ++i) {
		if (root(c, i) == window) {
			to_front(c, i, window);
			break;
		}
	}
	civ3::direct<civ3::engine::windows_update>(c);
}

// The shown windows under `window`, then it, appended to the drawing order:
// its children last to first as the array holds them, those over their
// siblings after the others (where the window owns its drawing). The
// original also stops at a window named at ui_defaults+0x18, which nothing
// sets.
void windows_append_drawing_order(rc::Cpu& c, const civ3::Window window) {
	for (int32_t i = 0; i < window.descendant_count(); ++i) {
		const Window child = *window.descendants()[i];
		if (!(child.flags() & over_siblings) && shown(c, child))
			civ3::direct<civ3::engine::windows_append_drawing_order>(c, civ3::Window(c, window.descendants()[i]));
	}
	for (int32_t i = 0; i < window.descendant_count(); ++i) {
		if (window.routing_root() != window) continue;
		const Window child = *window.descendants()[i];
		if ((child.flags() & over_siblings) && shown(c, child))
			civ3::direct<civ3::engine::windows_append_drawing_order>(c, civ3::Window(c, window.descendants()[i]));
	}
	if (shown(c, window)) {
		const uint32_t count = window_drawing_count(c);
		window_drawing_order(c)[count] = window;
		window_drawing_count(c) = count + 1;
	}
}

// Every open root's clip from the screen's (its surface's slot 0xd0). With
// no screen surface, which only the shutdown's release of jgl leaves (the
// exit's destruction of open roots, engine_windows.rs's SHUTDOWN_REACHED),
// the original passes a rectangle it never set; this one passes an empty
// one. Only the roots being destroyed get that clip, and nothing draws them
// again: every presentation goes through jgl (window_blit's slot 0x30).
void windows_refresh_clips(rc::Cpu& c) {
	civ3::storage_t<UiRect> screen_storage{};
	const UiRect screen = civ3::local_view<UiRect>(screen_storage);
	write(screen, {});
	if (const WindowSurface surface = screen_jgl_surface(c)) surface.get_bounds_at(c, 16, screen);
	for (int32_t i = 0; i < root_count(c); ++i) {
		const Window window = Window(c, root(c, i));
		if (window.style() & Window::open_style)
			direct_at<window_update_clip>(c, 16, window, screen);
	}
}

// The drawing order made anew from the open roots, back to front, then the
// clips.
void windows_update(rc::Cpu& c) {
	window_drawing_count(c) = 0;
	for (int32_t i = 0; i < root_count(c); ++i) {
		const Window window = Window(c, root(c, i));
		if (window.style() & Window::open_style)
			civ3::direct<civ3::engine::windows_append_drawing_order>(c, window);
	}
	direct<windows_refresh_clips>(c);
}

// The window's frame and client area invalidated, then cut by `enclosing`
// for its children; a shown window keeps `enclosing` as its clip if it is
// drawn over its siblings, the screen surface's clip otherwise.
void window_update_clip(rc::Cpu& c, Window window, UiRect enclosing) {
	civ3::storage_t<UiRect> inner_storage{};
	civ3::storage_t<UiRect> outer_storage{};
	const UiRect outer = civ3::local_view<UiRect>(outer_storage), inner = civ3::local_view<UiRect>(inner_storage);
	write(outer, extent(window.left(), window.top(), window.right(), window.bottom()));
	direct_at<window_invalidate_child>(c, 32, window, outer);
	write(inner, extent(window.area_left(), window.area_top(), window.area_right(), window.area_bottom()));
	direct_at<window_invalidate>(c, 32, window, inner);
	write(inner, read(inner).intersect(read(enclosing)));
	write(outer, read(outer).intersect(read(enclosing)));
	for (int32_t i = 0; i < window.descendant_count(); ++i) {
		const Window child = *window.descendants()[i];
		if (!civ3::direct_at<civ3::engine::window_shown>(c, 32, child)) continue;
		const UiRect clip = (Window(c, window.descendants()[i]).flags() & clipped_by_frame) ? outer : inner;
		direct_at<window_update_clip>(c, 32, Window(c, window.descendants()[i]), clip);
	}
	if (!civ3::direct_at<civ3::engine::window_shown>(c, 32, window)) return;
	if (window.flags() & over_siblings) {
		copy(window.clip_area(), enclosing);
		return;
	}
	const WindowSurface surface = screen_jgl_surface(c);
	if (!surface || !surface.bounds_at(c, 32)) return;
	const WindowSurface again = screen_jgl_surface(c);
	copy(window.clip_area(), again ? again.bounds_at(c, 32) : UiRect(c, 0));
}

// The window moved to (x, y), its frame's corner if it has one, else its
// client area's, then its clip made again.
uint32_t window_move(rc::Cpu& c, Window window, uint32_t x, uint32_t y) {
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
	direct<window_update_clip>(c, window, window.clip_area());
	return 0;
}

// The window moved to the middle of the screen, in its parent's coordinates
// where it has one.
void window_center(rc::Cpu& c, Window window) {
	const bool framed = window.style() & Window::child;
	const int32_t width = civ3::ui::screen_width(c);
	const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(framed ? window.left() : window.area_left()) -
	                                       static_cast<uint32_t>(framed ? window.right() : window.area_right()) +
	                                       static_cast<uint32_t>(width)) / 2;
	const int32_t height = civ3::ui::screen_height(c);
	const int32_t y = static_cast<int32_t>(static_cast<uint32_t>(framed ? window.top() : window.area_top()) -
	                                       static_cast<uint32_t>(framed ? window.bottom() : window.area_bottom()) +
	                                       static_cast<uint32_t>(height)) / 2;

	civ3::storage_t<int32_t> target_y_storage{};
	civ3::storage_t<int32_t> target_x_storage{};
	Local<int32_t> target_x = civ3::local_view<int32_t>(target_x_storage), target_y = civ3::local_view<int32_t>(target_y_storage);
	target_x = x;
	target_y = y;
	if (window.parent()) direct_at<window_from_screen>(c, 8, window.parent()->as<Window>(), target_x.ptr(), target_y.ptr());
	direct_at<window_move>(c, 8, window, static_cast<uint32_t>(target_x.get()), static_cast<uint32_t>(target_y.get()));
}

} // namespace civ3::engine

CIV3_ADAPTER(window_register, civ3::engine::window_register);
CIV3_ADAPTER(window_register_root, civ3::engine::window_register_root);
CIV3_ADAPTER(window_unregister_root, civ3::engine::window_unregister_root);
CIV3_ADAPTER(window_raise_root, civ3::engine::window_raise_root);
CIV3_ADAPTER(windows_append_drawing_order, civ3::engine::windows_append_drawing_order);
CIV3_ADAPTER(windows_refresh_clips, civ3::engine::windows_refresh_clips);
CIV3_ADAPTER(windows_update, civ3::engine::windows_update);
CIV3_ADAPTER(window_update_clip, civ3::engine::window_update_clip);
CIV3_ADAPTER(window_move, civ3::engine::window_move);
CIV3_ADAPTER(window_center, civ3::engine::window_center);

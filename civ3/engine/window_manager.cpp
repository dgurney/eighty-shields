// The window manager: the root windows, front to back, the drawing order
// that windows_update makes of the shown windows, back to front, and each
// window's clipping rectangle, its frame's on the screen cut by its
// parents'.
#include "civ3/ui/controls.h"
#include "platform/rect.h"

CIV3_HAND_WRITTEN(window_update_clip);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_raise_child);
CIV3_HAND_WRITTEN(window_raise_root);
CIV3_HAND_WRITTEN(windows_refresh_clips);
CIV3_HAND_WRITTEN(windows_append_drawing_order);
CIV3_HAND_WRITTEN(windows_update);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(window_invalidate_child);
CIV3_HAND_WRITTEN(window_from_screen);
CIV3_HAND_WRITTEN(window_move);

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

int32_t root_count(rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::window_root_count)); }
void set_root_count(rc::Cpu& c, int32_t n) { rc::wr32(c.mem, civ3::globals::window_root_count, static_cast<uint32_t>(n)); }
uint32_t root(rc::Cpu& c, int32_t i) { return rc::rd32(c.mem, civ3::globals::window_roots + 4 * static_cast<uint32_t>(i)); }
void set_root(rc::Cpu& c, int32_t i, uint32_t w) { rc::wr32(c.mem, civ3::globals::window_roots + 4 * static_cast<uint32_t>(i), w); }

// The roots 0..i-1 moved one place back, and the window at the front.
void to_front(rc::Cpu& c, int32_t i, uint32_t window) {
	for (; i > 0; --i) set_root(c, i, root(c, i - 1));
	set_root(c, 0, window);
}

bool shown(rc::Cpu& c, uint32_t window) { return civ3::call_method(c, civ3_window_shown, window) != 0; }

uint32_t screen_surface(rc::Cpu& c) { return rc::rd32(c.mem, civ3::globals::window_screen_surface + 4); }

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
CIV3_THISCALL(window_register, 0) {
	const Window window(c, c.ecx);
	if (window.parent()) civ3::call_method(c, civ3_window_raise_child, window.parent(), {window.addr});
	else civ3::call(c, civ3_window_raise_root, {window.addr});
	return c.eax;
}

// A new root, at the front unless it stays at the back.
CIV3_CDECL(window_register_root) {
	const uint32_t window = A(0);
	if (!window) return c.eax;
	const int32_t count = root_count(c);
	if (Window(c, window).flags() & stays_back) set_root(c, count, window);
	else to_front(c, count, window);
	set_root_count(c, count + 1);
	return c.eax;
}

// A root taken out of the roots, then closed (its slot 8); the count goes
// down before the close, the array closes up after it.
CIV3_CDECL(window_unregister_root) {
	const uint32_t window = A(0);
	if (!window) return c.eax;
	int32_t i = 0;
	while (i < root_count(c) && root(c, i) != window) ++i;
	if (i >= root_count(c)) return c.eax;
	set_root_count(c, root_count(c) - 1);
	civ3::call_virtual(c, window, Window::close_slot);
	for (; i < root_count(c); ++i) set_root(c, i, root(c, i + 1));
	return c.eax;
}

// A root brought to the front, then the drawing order made again.
CIV3_CDECL(window_raise_root) {
	const uint32_t window = A(0);
	if (!window || (Window(c, window).flags() & stays_back)) return c.eax;
	for (int32_t i = 0; i < root_count(c); ++i) {
		if (root(c, i) == window) {
			to_front(c, i, window);
			break;
		}
	}
	civ3::call(c, civ3_windows_update);
	return c.eax;
}

// The shown windows under `window`, then it, appended to the drawing order:
// its children last to first as the array holds them, those over their
// siblings after the others (where the window owns its drawing). The
// original also stops at a window named at ui_defaults+0x18, which nothing
// sets.
CIV3_CDECL(windows_append_drawing_order) {
	const Window window(c, A(0));
	for (int32_t i = 0; i < window.descendant_count(); ++i) {
		const uint32_t child = window.descendants()[i];
		if (!(Window(c, child).flags() & over_siblings) && shown(c, child))
			civ3::call(c, civ3_windows_append_drawing_order, {window.descendants()[i]});
	}
	for (int32_t i = 0; i < window.descendant_count(); ++i) {
		if (window.routing_root() != window.addr) continue;
		const uint32_t child = window.descendants()[i];
		if ((Window(c, child).flags() & over_siblings) && shown(c, child))
			civ3::call(c, civ3_windows_append_drawing_order, {window.descendants()[i]});
	}
	if (shown(c, window.addr)) {
		const uint32_t count = rc::rd32(c.mem, civ3::globals::window_drawing_count);
		rc::wr32(c.mem, civ3::globals::window_drawing_order + 4 * count, window.addr);
		rc::wr32(c.mem, civ3::globals::window_drawing_count, count + 1);
	}
	return c.eax;
}

// Every open root's clip from the screen's (its surface's slot 0xd0). With
// no screen surface, which only the shutdown's release of jgl leaves (the
// exit's destruction of open roots, engine_windows.rs's SHUTDOWN_REACHED),
// the original passes a rectangle it never set; this one passes an empty
// one. Only the roots being destroyed get that clip, and nothing draws them
// again: every presentation goes through jgl (window_blit's slot 0x30).
CIV3_CDECL(windows_refresh_clips) {
	const UiRect screen(c, c.esp - 16);
	write(screen, {});
	if (const uint32_t surface = screen_surface(c)) civ3::virtual_at(c, 16, surface, 0xd0, {screen.addr});
	for (int32_t i = 0; i < root_count(c); ++i) {
		const uint32_t window = root(c, i);
		if (Window(c, window).style() & Window::open_style)
			civ3::call_at(c, 16, civ3_window_update_clip, {window, screen.addr});
	}
	return c.eax;
}

// The drawing order made anew from the open roots, back to front, then the
// clips.
CIV3_CDECL(windows_update) {
	rc::wr32(c.mem, civ3::globals::window_drawing_count, 0);
	for (int32_t i = 0; i < root_count(c); ++i) {
		const uint32_t window = root(c, i);
		if (Window(c, window).style() & Window::open_style)
			civ3::call(c, civ3_windows_append_drawing_order, {window});
	}
	civ3::call(c, civ3_windows_refresh_clips);
	return c.eax;
}

// The window's frame and client area invalidated, then cut by `enclosing`
// for its children; a shown window keeps `enclosing` as its clip if it is
// drawn over its siblings, the screen surface's clip otherwise.
CIV3_CDECL(window_update_clip) {
	const Window window(c, A(0));
	const UiRect enclosing(c, A(1));
	const UiRect outer(c, c.esp - 32), inner(c, c.esp - 16);
	write(outer, extent(window.left(), window.top(), window.right(), window.bottom()));
	civ3::method_at(c, 32, civ3_window_invalidate_child, window.addr, {outer.addr});
	write(inner, extent(window.area_left(), window.area_top(), window.area_right(), window.area_bottom()));
	civ3::method_at(c, 32, civ3_window_invalidate, window.addr, {inner.addr});
	write(inner, read(inner).intersect(read(enclosing)));
	write(outer, read(outer).intersect(read(enclosing)));
	for (int32_t i = 0; i < window.descendant_count(); ++i) {
		const uint32_t child = window.descendants()[i];
		if (!civ3::method_at(c, 32, civ3_window_shown, child)) continue;
		const uint32_t clip = (Window(c, window.descendants()[i]).flags() & clipped_by_frame) ? outer.addr : inner.addr;
		civ3::call_at(c, 32, civ3_window_update_clip, {window.descendants()[i], clip});
	}
	if (!civ3::method_at(c, 32, civ3_window_shown, window.addr)) return c.eax;
	if (window.flags() & over_siblings) {
		copy(window.clip_area(), enclosing);
		return c.eax;
	}
	const uint32_t surface = screen_surface(c);
	if (!surface || !civ3::virtual_at(c, 32, surface, 0xd4)) return c.eax;
	const uint32_t again = screen_surface(c);
	copy(window.clip_area(), UiRect(c, again ? civ3::virtual_at(c, 32, again, 0xd4) : 0));
	return c.eax;
}

// The window moved to (x, y), its frame's corner if it has one, else its
// client area's, then its clip made again.
CIV3_THISCALL(window_move, 2) {
	const Window window(c, c.ecx);
	const uint32_t x = A(0), y = A(1);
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
	civ3::call(c, civ3_window_update_clip, {window.addr, window.clip_area().addr});
	return 0;
}

// The window moved to the middle of the screen, in its parent's coordinates
// where it has one.
CIV3_THISCALL(window_center, 0) {
	const Window window(c, c.ecx);
	const bool framed = window.style() & Window::child;
	const int32_t width = civ3::ui::screen_width(c);
	const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(framed ? window.left() : window.area_left()) -
	                                       static_cast<uint32_t>(framed ? window.right() : window.area_right()) +
	                                       static_cast<uint32_t>(width)) / 2;
	const int32_t height = civ3::ui::screen_height(c);
	const int32_t y = static_cast<int32_t>(static_cast<uint32_t>(framed ? window.top() : window.area_top()) -
	                                       static_cast<uint32_t>(framed ? window.bottom() : window.area_bottom()) +
	                                       static_cast<uint32_t>(height)) / 2;
	const uint32_t point = c.esp - 8;
	rc::wr32(c.mem, point, static_cast<uint32_t>(x));
	rc::wr32(c.mem, point + 4, static_cast<uint32_t>(y));
	if (window.parent()) civ3::method_at(c, 8, civ3_window_from_screen, window.parent(), {point, point + 4});
	civ3::method_at(c, 8, civ3_window_move, window.addr, {rc::rd32(c.mem, point), rc::rd32(c.mem, point + 4)});
	return c.eax;
}

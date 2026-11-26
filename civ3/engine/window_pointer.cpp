// The pointer: the window it is over, found from the windows that hold it,
// the modal window or the roots by a hit test of each window's tree (its
// frame's transparent pixels excluded), and the cursor that window shows: a
// sprite of its own drawn by the engine over the hidden system cursor, a
// system cursor, or a resize cursor over its frame's edges.
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/window_pointer.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_state.h"
#include "platform/guest_rect.h"
#include "civ3/ui/controls.h"
#include "platform/input.h"
#include "platform/rect.h"


namespace civ3::engine {
namespace {

using civ3::Surface;
using civ3::UiRect;
using civ3::Window;

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s(uint32_t v) { return static_cast<int32_t>(v); }
int32_t add(int32_t a, int32_t b) { return s(u(a) + u(b)); }
int32_t sub(int32_t a, int32_t b) { return s(u(a) - u(b)); }

struct PointerPositionLayout { int32_t x, y; };
struct PointerPosition : View<PointerPosition, PointerPositionLayout> {
	using View::View;
	CIV3_FIELDS(x, y)
};

struct CursorHandleLayout { uint32_t unused_0, handle; };
struct CursorHandle : View<CursorHandle, CursorHandleLayout> {
	using View::View;
	CIV3_FIELDS(handle)
};
static_assert(offsetof(CursorHandleLayout, handle) == 4);

CIV3_GLOBAL(pointer_screen, pointer_screen, PointerPosition);
CIV3_GLOBAL(window_roots, window_roots, gaddr<Window>[0x80]);
CIV3_GLOBAL(window_root_count, window_root_count, int32_t);
CIV3_GLOBAL(transparent_color, color_key, uint32_t);
CIV3_GLOBAL(cursor_hotspot, window_cursor_hotspot, PointerPosition);
CIV3_GLOBAL(resize_cursor, window_resize_cursor, uint32_t);

bool open(Window w) { return w.style() & Window::open_style; }
uint32_t key(rc::Cpu& c) { return transparent_color(c).get() & 0x7fffffff; }
uint32_t pixel(rc::Cpu& c, Surface surface, int32_t x, int32_t y) {
	return direct<surface_get_pixel>(c, surface, u(x), u(y));
}

constexpr uint32_t titled = 0x10, untitled = 0x400000;

} // namespace

// The window under the screen point (*x, *y), which it converts to that
// window's coordinates: the windows that hold the pointer first (the
// hovered ones, then those that hold the input; one that has closed is
// forgotten), then the modal window and its companion, or else the roots,
// front first, by window_hit_test. A window found in its frame is
// answered as itself, one found in its client area as its drawing owner.
Window window_at_pointer(rc::Cpu& c, gaddr<int32_t> px, gaddr<int32_t> py) {
	const WindowSystemState state = window_system(c);
	const PointerPosition saved = pointer_screen(c);
	saved.x() = deref(c, px).get();
	saved.y() = deref(c, py).get();
	Window held2 = *state.secondary_hovered_window(), input1 = *state.input_holder(), input2 = *state.secondary_input_holder();
	for (;;) {
		if (const Window held = *state.hovered_window()) {
			if (open(held)) {
				direct<window_from_screen>(c, held, px, py);
				state.pointer_in_frame() = 0;
				if (const Window result = *state.hovered_window()) return result;
				break;
			}
			state.hovered_window() = nullptr;
			continue;
		}
		if (held2) {
			if (open(held2)) {
				direct<window_origin_from_screen>(c, held2, px, py);
				state.pointer_in_frame() = 1;
				if (const Window result = *state.secondary_hovered_window()) return result;
				break;
			}
			held2 = Window(c, 0);
			state.secondary_hovered_window() = nullptr;
			continue;
		}
		if (input1) {
			if (open(input1)) {
				direct<window_from_screen>(c, input1, px, py);
				state.pointer_in_frame() = 0;
				if (const Window result = *state.input_holder()) return result;
				break;
			}
			input1 = Window(c, 0);
			state.input_holder() = nullptr;
			continue;
		}
		if (input2) {
			if (open(input2)) {
				direct<window_origin_from_screen>(c, input2, px, py);
				state.pointer_in_frame() = 1;
				if (const Window result = *state.secondary_input_holder()) return result;
				break;
			}
			input2 = Window(c, 0);
			state.secondary_input_holder() = nullptr;
			continue;
		}
		break;
	}
	Window found(c, 0);
	if (const Window modal = *state.modal_window()) {
		direct<window_origin_from_screen>(c, modal, px, py);
		found = direct<window_hit_test>(c, *state.modal_window(), px, py);
		if (!found && state.modal_other()) {
			deref(c, px) = saved.x().get();
			deref(c, py) = saved.y().get();
			direct<window_origin_from_screen>(c, *state.modal_other(), px, py);
			found = direct<window_hit_test>(c, *state.modal_other(), px, py);
		}
		if (!found) {
			deref(c, px) = saved.x().get();
			deref(c, py) = saved.y().get();
			direct<window_from_screen>(c, *state.modal_window(), px, py);
			state.pointer_in_frame() = 0;
			found = *state.modal_window();
		}
	} else {
		for (int32_t i = 0; i < window_root_count(c); ++i) {
			found = direct<window_hit_test>(c, *window_roots(c)[i], px, py);
			if (found) break;
		}
	}
	if (found && !state.pointer_in_frame()) found = Window(c, found.routing_root());
	return found;
}

// The window of `window`'s tree that the point (*x, *y) is over, in its
// parent's coordinates (those of the screen for a window not drawn in its
// parent, flag 0x20), converted to the found window's own: its children
// drawn in it first (back to front as they are listed), then its frame
// (in_frame set; a frame of sprites is not hit where its pixel is the
// colour key), its children drawn over it and itself, unless it lets the
// pointer through (flag 2) or, as a form of flag 0x1000000 (not 0x100), its
// surface's pixel there is the colour key, or 0 where it is blended. Where
// nothing is hit the point is put back. The original keeps the point's y,
// and the frame's heights, in its arguments' slots.
Window window_hit_test(rc::Cpu& c, Window w, gaddr<int32_t> px, gaddr<int32_t> py) {
	const Window empty(c, 0);
	if (!direct<window_shown>(c, w)) return empty;
	const int32_t sx = deref(c, px);
	const Frame frame(c);
	Local<int32_t> y_slot = frame.arg<int32_t>(2);
	y_slot = deref(c, py).get();
	auto restore = [&]() -> Window {
		deref(c, px) = sx;
		deref(c, py) = y_slot.get();
		return empty;
	};
	auto x = [&]() { return deref(c, px).get(); };
	auto y = [&]() { return deref(c, py).get(); };
	auto move = [&](int32_t dx, int32_t dy) {
		deref(c, px) = sub(x(), dx);
		deref(c, py) = sub(y(), dy);
	};
	if (!(w.flags() & 0x20)) {
		const PointerPosition point = pointer_screen(c);
		deref(c, px) = point.x().get();
		deref(c, py) = point.y().get();
	}
	for (int32_t i = 0; i < w.descendant_count(); ++i) {
		const Window child = *w.descendants()[i];
		if (child.flags() & 0x20) continue;
		if (const Window hit = direct<window_hit_test>(c, child, px, py)) return hit;
	}
	// The children drawn over the window: those clipped by its frame
	// (flag 0x8000) as its frame is tested, the others after it.
	auto over = [&](bool framed) -> Window {
		for (int32_t i = 0; i < w.descendant_count(); ++i) {
			if (w != w.routing_root()) continue;
			const Window child = *w.descendants()[i];
			const uint32_t f = child.flags();
			if (bool(f & 0x8000) == framed && (f & 0x20))
				if (const Window hit = direct<window_hit_test>(c, child, px, py)) return hit;
		}
		return empty;
	};
	if (!(w.style() & Window::child)) {
		if (!direct<ui::rect_contains>(c, x(), y(), civ3::cast<UiRect>(c, w.area_left()))) return restore();
		move(w.area_left(), w.area_top());
	} else {
		if (!direct<ui::rect_contains>(c, x(), y(), civ3::cast<UiRect>(c, w.left()))) return restore();
		move(w.left(), w.top());
		if (const Window r = over(true)) return r;
		if (!direct<ui::rect_contains>(c, x(), y(), civ3::cast<UiRect>(c, w.area_left()))) {
			if (w.has_drawing_surface(c) && (w.flags() & 0x10000000)) {
				const int32_t top = (w.flags() & titled) && !(w.flags() & untitled) ? w.frame_width() : w.frame_top();
				const int32_t bottom = w.frame_bottom() == -1 ? w.frame_top() : w.frame_bottom();
				// The original keeps the heights in its first two arguments'
				// slots.
				frame.arg<int32_t>(1) = top;
				frame.arg<int32_t>(0) = bottom;
				const int32_t at_y = y();
				uint32_t p;
				if (at_y < top) {
					p = pixel(c, Surface(c, w.frame_surfaces()[0]), x(), at_y);
				} else if (at_y > sub(sub(w.bottom(), w.top()), bottom)) {
					p = pixel(c, Surface(c, w.frame_surfaces()[3]), x(), add(add(sub(w.top(), w.bottom()), at_y), bottom));
				} else if (x() < w.frame_top()) {
					p = pixel(c, Surface(c, w.frame_surfaces()[2]), x(), sub(at_y, top));
				} else {
					p = pixel(c, Surface(c, w.frame_surfaces()[1]), add(add(sub(w.frame_top(), w.right()), w.left()), x()),
					          sub(at_y, top));
				}
				if (p == key(c)) {
					move(sub(0, w.left()), sub(0, w.top()));
					return restore();
				}
			}
			window_system(c).pointer_in_frame() = 1;
			return w;
		}
		move(w.area_left(), w.area_top());
	}
	window_system(c).pointer_in_frame() = 0;
	if (const Window r = over(false)) return r;
	if (w.flags() & 2) return restore();
	if (!w.has_drawing_surface(c) || !(w.flags() & 0x1000000) || (w.flags() & 0x100)) return w;
	const uint32_t p = pixel(c, w.as<Form>().surface(), x(), y());
	if (p == key(c)) return restore();
	if (!w.blit_alpha() || p) return w;
	return restore();
}

// The cursor at the pointer's place (x, y, or where jgl says the pointer is
// for -1) over `window` (none: the window at the pointer): the arrow over
// no window; a window's sprite drawn by the engine, the system cursor
// hidden, its background saved and the rectangle joined to the dirty one,
// presented at once where `present` is set; or its system cursor. Over a
// window's frame (or anywhere on one of flag 0x4000000) its slot 0x144
// says which part, and the frame's edges and corners show the resize
// cursors, its caption the arrow. The original keeps the point in its
// arguments' slots.
void window_cursor_update(rc::Cpu& c, Window window, uint32_t present, int32_t x, int32_t y) {
	constexpr uint32_t depth = 0x24;
	const Frame frame(c);
	Local<int32_t> lx = frame.local<int32_t>(0x18), ly = frame.local<int32_t>(0x14);
	if (x != -1 && y != -1) {
		lx = x;
		ly = y;
	} else if (const Ptr<WindowGraphics> graphics = window_graphics(c)) {
		graphics->screen_to_client_at(c, depth, lx.ptr(), ly.ptr());
	} else {
		// With no graphics object the original leaves the point unset.
		lx = 0;
		ly = 0;
	}
	Local<int32_t> xs = frame.arg<int32_t>(2), ys = frame.arg<int32_t>(3);
	xs = lx.get();
	ys = ly.get();
	if (!window) window = direct_at<window_at_pointer>(c, depth, xs.ptr(), ys.ptr());
	else direct_at<window_origin_from_screen>(c, depth, window, xs.ptr(), ys.ptr());
	auto erase = [&](uint32_t show) { direct_at<window_cursor_erase>(c, depth, show); };
	auto system = [&](uint32_t name) {
		cursor_sprite(c) = nullptr;
		platform::input::set_cursor(c, platform::input::load_cursor(c, 0, name));
	};
	if (!window) {
		erase(1);
		system(0x7f00);
		return;
	}
	const Window w = window;
	if (!window_system(c).pointer_in_frame().get() && !(w.flags() & 0x4000000)) {
		if (w.cursor_image()) {
			if (!cursor_sprite(c).get()) {
				while (platform::input::show_cursor(c, false) >= 0) {
				}
			} else {
				erase(0);
			}
			if (w.cursor_image() != cursor_sprite(c).get()) {
				const civ3::Sprite sprite(c, w.cursor_image());
				cursor_width(c) = u(sprite.width());
				cursor_height(c) = u(sprite.height());
				cursor_hotspot(c).x() = w.cursor_x();
				cursor_hotspot(c).y() = w.cursor_y();
				const Surface pending = pending_surface(c);
				const JglSurface before = drawing_surface(c, pending);
				const uint32_t cw = cursor_width(c), ch = cursor_height(c);
				bool same = u(before ? before.width_at(c, depth) : 0) == cw;
				if (same) {
					const JglSurface again = drawing_surface(c, pending);
					same = u(again ? again.height_at(c, depth) : 0) == ch;
				}
				if (!same)
					direct_at<surface_init>(c, depth, pending, cursor_width(c).get(), cursor_height(c).get(), 0, 1, 0, 0);
			}
			const int32_t cx = sub(lx.get(), cursor_hotspot(c).x().get());
			const int32_t cy = sub(ly.get(), cursor_hotspot(c).y().get());
			cursor_x(c) = cx;
			cursor_y(c) = cy;
			cursor_sprite(c).set(w.cursor_image());
			const uint32_t cw = cursor_width(c).get();
			const uint32_t ch = cursor_height(c).get();
			direct_at<surface_copy_area>(c, depth, screen_surface(c), pending_surface(c),
			                             u(cx), u(cy), 0, 0, cw, ch);
			const UiRect r = civ3::Frame(c).local<UiRect>(0x10);
			r.left() = cx;
			r.top() = cy;
			r.right() = s(cw + u(cx));
			r.bottom() = s(ch + u(cy));
			const UiRect dirty = cursor_dirty(c);
			civ3::platform_at<platform::rect::unite>(c, depth, civ3::to_platform(dirty), civ3::to_platform(r), civ3::to_platform(dirty));
			if (!present) return;
			const uint32_t was = window_system(c).presenting();
			window_system(c).presenting() = 1;
			direct_at<window_present_rectangle>(c, depth, dirty);
			window_system(c).presenting() = was;
			dirty.left() = dirty.right();
			return;
		}
		if (cursor_sprite(c).get()) {
			erase(1);
			while (platform::input::show_cursor(c, true) < 1) {
			}
		}
		cursor_sprite(c) = nullptr;
		if (const CursorHandle cursor = CursorHandle(c, w.cursor_214().get().as<CursorHandle>()); cursor && cursor.handle()) {
			platform::input::set_cursor(c, cursor.handle());
			return;
		}
		const uint32_t name = w.system_cursor();
		platform::input::set_cursor(c, platform::input::load_cursor(c, 0, name ? name : 0x7f00));
		return;
	}
	const int32_t part = w.hit_frame_at(c, depth, xs.get(), ys.get());
	uint32_t name;
	switch (part) {
	case -2:
	case -1:
	case 1:
		return;
	case 0:
	case 2:
		erase(1);
		resize_cursor(c) = 1;
		system(0x7f00);
		return;
	case 10:
	case 11:
		name = 0x7f84;  // IDC_SIZEWE
		break;
	case 12:
	case 15:
		name = 0x7f85;  // IDC_SIZENS
		break;
	case 13:
	case 17:
		name = 0x7f82;  // IDC_SIZENWSE
		break;
	case 14:
	case 16:
		name = 0x7f83;  // IDC_SIZENESW
		break;
	default:
		erase(1);
		system(0x7f00);
		return;
	}
	erase(1);
	cursor_sprite(c) = nullptr;
	resize_cursor(c) = 1;
	platform::input::set_cursor(c, platform::input::load_cursor(c, 0, name));
}

} // namespace civ3::engine

CIV3_ADAPTER(window_at_pointer, civ3::engine::window_at_pointer);
CIV3_ADAPTER(window_hit_test, civ3::engine::window_hit_test);
CIV3_ADAPTER(window_cursor_update, civ3::engine::window_cursor_update);

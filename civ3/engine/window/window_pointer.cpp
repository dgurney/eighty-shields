// The pointer: the window it is over, found from the windows that hold it,
// the modal window or the roots by a hit test of each window's tree (its
// frame's transparent pixels excluded), and the cursor that window shows: a
// sprite of its own drawn by the engine over the hidden system cursor, a
// system cursor, or a resize cursor over its frame's edges.
#include "civ3/guest/bytes.h"
#include "civ3/engine/window.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_state.h"
#include "civ3/engine/rectangle.h"
#include "civ3/ui/controls.h"
#include "platform/input.h"
#include "platform/rect.h"

namespace civ3::engine {
namespace {

using civ3::Surface;
using civ3::UiRect;
using civ3::Window;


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
uint32_t key() { return transparent_color().get() & 0x7fffffff; }
uint32_t pixel(Surface surface, int32_t x, int32_t y) {
	return surface_get_pixel(surface, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
}

constexpr uint32_t titled = 0x10, untitled = 0x400000;

} // namespace

// The window under the screen point (*x, *y), which it converts to that
// window's coordinates: the windows that hold the pointer first (the
// hovered ones, then those that hold the input; one that has closed is
// forgotten), then the modal window and its companion, or else the roots,
// front first, by window_hit_test. A window found in its frame is
// answered as itself, one found in its client area as its drawing owner.
Window window_at_pointer(gaddr<int32_t> px, gaddr<int32_t> py) {
	const WindowSystemState state = window_system();
	const PointerPosition saved = pointer_screen();
	saved.x() = deref(px).get();
	saved.y() = deref(py).get();
	Window held2 = *state.secondary_hovered_window(), input1 = *state.input_holder(), input2 = *state.secondary_input_holder();
	for (;;) {
		if (const Window held = *state.hovered_window()) {
			if (open(held)) {
				window_from_screen(held, px, py);
				state.pointer_in_frame() = 0;
				if (const Window result = *state.hovered_window()) return result;
				break;
			}
			state.hovered_window() = nullptr;
			continue;
		}
		if (held2) {
			if (open(held2)) {
				window_origin_from_screen(held2, px, py);
				state.pointer_in_frame() = 1;
				if (const Window result = *state.secondary_hovered_window()) return result;
				break;
			}
			held2 = Window(0);
			state.secondary_hovered_window() = nullptr;
			continue;
		}
		if (input1) {
			if (open(input1)) {
				window_from_screen(input1, px, py);
				state.pointer_in_frame() = 0;
				if (const Window result = *state.input_holder()) return result;
				break;
			}
			input1 = Window(0);
			state.input_holder() = nullptr;
			continue;
		}
		if (input2) {
			if (open(input2)) {
				window_origin_from_screen(input2, px, py);
				state.pointer_in_frame() = 1;
				if (const Window result = *state.secondary_input_holder()) return result;
				break;
			}
			input2 = Window(0);
			state.secondary_input_holder() = nullptr;
			continue;
		}
		break;
	}
	Window found(0);
	if (const Window modal = *state.modal_window()) {
		window_origin_from_screen(modal, px, py);
		found = window_hit_test(*state.modal_window(), px, py);
		if (!found && state.modal_other()) {
			deref(px) = saved.x().get();
			deref(py) = saved.y().get();
			window_origin_from_screen(*state.modal_other(), px, py);
			found = window_hit_test(*state.modal_other(), px, py);
		}
		if (!found) {
			deref(px) = saved.x().get();
			deref(py) = saved.y().get();
			window_from_screen(*state.modal_window(), px, py);
			state.pointer_in_frame() = 0;
			found = *state.modal_window();
		}
	} else {
		for (int32_t i = 0; i < window_root_count(); ++i) {
			found = window_hit_test(*window_roots()[i], px, py);
			if (found) break;
		}
	}
	if (found && !state.pointer_in_frame()) found = Window(found.routing_root());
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
Window window_hit_test(Window w, gaddr<int32_t> px, gaddr<int32_t> py) {
	const Window empty(0);
	if (!window_shown(w)) return empty;
	const int32_t sx = deref(px);
	const int32_t sy = deref(py).get();
	auto restore = [&]() -> Window {
		deref(px) = sx;
		deref(py) = sy;
		return empty;
	};
	auto x = [&]() { return deref(px).get(); };
	auto y = [&]() { return deref(py).get(); };
	auto move = [&](int32_t dx, int32_t dy) {
		deref(px) = x() - dx;
		deref(py) = y() - dy;
	};
	if (!(w.flags() & 0x20)) {
		const PointerPosition point = pointer_screen();
		deref(px) = point.x().get();
		deref(py) = point.y().get();
	}
	for (int32_t i = 0; i < w.descendant_count(); ++i) {
		const Window child = *w.descendants()[i];
		if (child.flags() & 0x20) continue;
		if (const Window hit = window_hit_test(child, px, py)) return hit;
	}
	// The children drawn over the window: those clipped by its frame
	// (flag 0x8000) as its frame is tested, the others after it.
	auto over = [&](bool framed) -> Window {
		for (int32_t i = 0; i < w.descendant_count(); ++i) {
			if (w != w.routing_root()) continue;
			const Window child = *w.descendants()[i];
			const uint32_t f = child.flags();
			if (bool(f & 0x8000) == framed && (f & 0x20))
				if (const Window hit = window_hit_test(child, px, py)) return hit;
		}
		return empty;
	};
	if (!(w.style() & Window::child)) {
		if (!ui::rect_contains(x(), y(), civ3::cast<UiRect>(w.area_left()))) return restore();
		move(w.area_left(), w.area_top());
	} else {
		if (!ui::rect_contains(x(), y(), civ3::cast<UiRect>(w.left()))) return restore();
		move(w.left(), w.top());
		if (const Window r = over(true)) return r;
		if (!ui::rect_contains(x(), y(), civ3::cast<UiRect>(w.area_left()))) {
			if (w.has_drawing_surface() && (w.flags() & 0x10000000)) {
				const int32_t top = (w.flags() & titled) && !(w.flags() & untitled) ? w.frame_width() : w.frame_top();
				const int32_t bottom = w.frame_bottom() == -1 ? w.frame_top() : w.frame_bottom();
				const int32_t at_y = y();
				uint32_t p;
				if (at_y < top) {
					p = pixel(Surface(w.frame_surfaces()[0]), x(), at_y);
				} else if (at_y > w.bottom() - w.top() - bottom) {
					p = pixel(Surface(w.frame_surfaces()[3]), x(), w.top() - w.bottom() + at_y + bottom);
				} else if (x() < w.frame_top()) {
					p = pixel(Surface(w.frame_surfaces()[2]), x(), at_y - top);
				} else {
					p = pixel(Surface(w.frame_surfaces()[1]), w.frame_top() - w.right() + w.left() + x(), at_y - top);
				}
				if (p == key()) {
					move(0 - w.left(), 0 - w.top());
					return restore();
				}
			}
			window_system().pointer_in_frame() = 1;
			return w;
		}
		move(w.area_left(), w.area_top());
	}
	window_system().pointer_in_frame() = 0;
	if (const Window r = over(false)) return r;
	if (w.flags() & 2) return restore();
	if (!w.has_drawing_surface() || !(w.flags() & 0x1000000) || (w.flags() & 0x100)) return w;
	const uint32_t p = pixel(w.as<Form>().surface(), x(), y());
	if (p == key()) return restore();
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
void window_cursor_update(Window window, uint32_t present, int32_t x, int32_t y) {
	int32_t x_slot_storage = x;
	int32_t y_slot_storage = y;

	civ3::storage_t<int32_t> ly_storage{};
	civ3::storage_t<int32_t> lx_storage{};
	Local<int32_t> lx = civ3::local_view<int32_t>(lx_storage), ly = civ3::local_view<int32_t>(ly_storage);
	if (x != -1 && y != -1) {
		lx = x;
		ly = y;
	} else if (const Ptr<WindowGraphics> graphics = window_graphics()) {
		graphics->screen_to_client(lx.ptr(), ly.ptr());
	} else {
		// With no graphics object the original leaves the point unset.
		lx = 0;
		ly = 0;
	}
	Local<int32_t> xs = civ3::local_view<int32_t>(x_slot_storage), ys = civ3::local_view<int32_t>(y_slot_storage);
	xs = lx.get();
	ys = ly.get();
	if (!window) window = window_at_pointer(xs.ptr(), ys.ptr());
	else window_origin_from_screen(window, xs.ptr(), ys.ptr());
	auto erase = [&](uint32_t show) { window_cursor_erase(show); };
	auto system = [&](uint32_t name) {
		cursor_sprite() = nullptr;
		platform::input::set_cursor(static_cast<platform::input::SystemCursor>(name));
	};
	if (!window) {
		erase(1);
		system(0x7f00);
		return;
	}
	const Window w = window;
	if (!window_system().pointer_in_frame().get() && !(w.flags() & 0x4000000)) {
		if (w.cursor_image()) {
			if (!cursor_sprite().get()) {
				while (platform::input::show_cursor(false) >= 0) {
				}
			} else {
				erase(0);
			}
			if (w.cursor_image() != cursor_sprite().get()) {
				const civ3::Sprite sprite(w.cursor_image());
				cursor_width() = static_cast<uint32_t>(sprite.width());
				cursor_height() = static_cast<uint32_t>(sprite.height());
				cursor_hotspot().x() = w.cursor_x();
				cursor_hotspot().y() = w.cursor_y();
				const Surface pending = pending_surface();
				const JglSurface before = drawing_surface(pending);
				const uint32_t cw = cursor_width(), ch = cursor_height();
				bool same = static_cast<uint32_t>(before ? before.width() : 0) == cw;
				if (same) {
					const JglSurface again = drawing_surface(pending);
					same = static_cast<uint32_t>(again ? again.height() : 0) == ch;
				}
				if (!same)
					surface_init(pending, cursor_width().get(), cursor_height().get(), 0, 1, 0, 0);
			}
			const int32_t cx = lx.get() - cursor_hotspot().x().get();
			const int32_t cy = ly.get() - cursor_hotspot().y().get();
			cursor_x() = cx;
			cursor_y() = cy;
			cursor_sprite().set(w.cursor_image());
			const uint32_t cw = cursor_width().get();
			const uint32_t ch = cursor_height().get();
			surface_copy_area(screen_surface(), pending_surface(), static_cast<uint32_t>(cx), static_cast<uint32_t>(cy), 0, 0, cw, ch);
			civ3::storage_t<UiRect> r_storage{};
			const UiRect r = civ3::local_view<UiRect>(r_storage);
			r.left() = cx;
			r.top() = cy;
			r.right() = static_cast<int32_t>(cw + static_cast<uint32_t>(cx));
			r.bottom() = static_cast<int32_t>(ch + static_cast<uint32_t>(cy));
			const UiRect dirty = cursor_dirty();
			civ3::set_rect(dirty, civ3::get_rect(r).united(civ3::get_rect(dirty)));
			if (!present) return;
			const uint32_t was = window_system().presenting();
			window_system().presenting() = 1;
			window_present_rectangle(dirty);
			window_system().presenting() = was;
			dirty.left() = dirty.right();
			return;
		}
		if (cursor_sprite().get()) {
			erase(1);
			while (platform::input::show_cursor(true) < 1) {
			}
		}
		cursor_sprite() = nullptr;
		if (const CursorHandle cursor = CursorHandle(w.cursor_214().get().as<CursorHandle>()); cursor && cursor.handle()) {
			platform::input::set_cursor(static_cast<platform::input::SystemCursor>(cursor.handle().get()));
			return;
		}
		const uint32_t name = w.system_cursor();
		platform::input::set_cursor(static_cast<platform::input::SystemCursor>(name ? name : 0x7f00));
		return;
	}
	const int32_t part = w.hit_frame(xs.get(), ys.get());
	uint32_t name;
	switch (part) {
	case -2:
	case -1:
	case 1:
		return;
	case 0:
	case 2:
		erase(1);
		resize_cursor() = 1;
		system(0x7f00);
		return;
	case 10:
	case 11:
		name = static_cast<uint32_t>(platform::input::SystemCursor::size_we);
		break;
	case 12:
	case 15:
		name = static_cast<uint32_t>(platform::input::SystemCursor::size_ns);
		break;
	case 13:
	case 17:
		name = static_cast<uint32_t>(platform::input::SystemCursor::size_nwse);
		break;
	case 14:
	case 16:
		name = static_cast<uint32_t>(platform::input::SystemCursor::size_nesw);
		break;
	default:
		erase(1);
		system(0x7f00);
		return;
	}
	erase(1);
	cursor_sprite() = nullptr;
	resize_cursor() = 1;
	platform::input::set_cursor(static_cast<platform::input::SystemCursor>(name));
}

} // namespace civ3::engine


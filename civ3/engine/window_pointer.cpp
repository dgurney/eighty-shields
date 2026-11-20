// The pointer: the window it is over, found from the windows that hold it,
// the modal window or the roots by a hit test of each window's tree (its
// frame's transparent pixels excluded), and the cursor that window shows: a
// sprite of its own drawn by the engine over the hidden system cursor, a
// system cursor, or a resize cursor over its frame's edges.
#include "platform/guest_rect.h"
#include "civ3/ui/controls.h"
#include "platform/input.h"
#include "platform/rect.h"

CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_from_screen);
CIV3_HAND_WRITTEN(window_origin_from_screen);
CIV3_HAND_WRITTEN(window_at_pointer);
CIV3_HAND_WRITTEN(window_hit_test);
CIV3_HAND_WRITTEN(window_cursor_erase);
CIV3_HAND_WRITTEN(window_present_rectangle);
CIV3_HAND_WRITTEN(surface_get_pixel);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_copy_area);

namespace {

using civ3::Surface;
using civ3::UiRect;
using civ3::Window;

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s(uint32_t v) { return static_cast<int32_t>(v); }
int32_t add(int32_t a, int32_t b) { return s(u(a) + u(b)); }
int32_t sub(int32_t a, int32_t b) { return s(u(a) - u(b)); }

uint32_t state(rc::Cpu& c, uint32_t offset) { return rc::rd32(c.mem, civ3::globals::ui_defaults + offset); }
void set_state(rc::Cpu& c, uint32_t offset, uint32_t v) { rc::wr32(c.mem, civ3::globals::ui_defaults + offset, v); }

// ui_defaults' cells of the pointer: whether the window found is over its
// frame (its own coordinates then its outer rectangle's) rather than its
// client area, and whether the cursor is being presented.
constexpr uint32_t in_frame = 0x50, presenting = 0x84;
using namespace civ3::ui::window_state;

bool open(rc::Cpu& c, uint32_t w) { return Window(c, w).style() & Window::open_style; }

int32_t saved_x(rc::Cpu& c) { return s(rc::rd32(c.mem, civ3::globals::pointer_screen)); }
int32_t saved_y(rc::Cpu& c) { return s(rc::rd32(c.mem, civ3::globals::pointer_screen + 4)); }

uint32_t key(rc::Cpu& c) { return rc::rd32(c.mem, civ3::globals::color_key) & 0x7fffffff; }
uint32_t pixel(rc::Cpu& c, uint32_t surface, int32_t x, int32_t y) {
	return civ3::call_method(c, civ3_surface_get_pixel, surface, {u(x), u(y)});
}
bool contains(rc::Cpu& c, int32_t x, int32_t y, uint32_t rect) {
	return civ3::direct<civ3::ui::rect_contains>(c, x, y, UiRect(c, rect));
}

constexpr uint32_t titled = 0x10, untitled = 0x400000;

} // namespace

// The window under the screen point (*x, *y), which it converts to that
// window's coordinates: the windows that hold the pointer first (the
// hovered ones, then those that hold the input; one that has closed is
// forgotten), then the modal window and its companion, or else the roots,
// front first, by window_hit_test. A window found in its frame is
// answered as itself, one found in its client area as its drawing owner.
CIV3_CDECL(window_at_pointer) {
	const uint32_t px = A(0), py = A(1);
	rc::wr32(c.mem, civ3::globals::pointer_screen, rc::rd32(c.mem, px));
	rc::wr32(c.mem, civ3::globals::pointer_screen + 4, rc::rd32(c.mem, py));
	uint32_t held2 = state(c, hovered_window2), input1 = state(c, input), input2_ = state(c, input2);
	for (;;) {
		if (const uint32_t h = state(c, hovered_window)) {
			if (open(c, h)) {
				civ3::call_method(c, civ3_window_from_screen, h, {px, py});
				set_state(c, in_frame, 0);
				if (const uint32_t w = state(c, hovered_window)) return w;
				break;
			}
			set_state(c, hovered_window, 0);
			continue;
		}
		if (held2) {
			if (open(c, held2)) {
				civ3::call_method(c, civ3_window_origin_from_screen, held2, {px, py});
				set_state(c, in_frame, 1);
				if (const uint32_t w = state(c, hovered_window2)) return w;
				break;
			}
			held2 = 0;
			set_state(c, hovered_window2, 0);
			continue;
		}
		if (input1) {
			if (open(c, input1)) {
				civ3::call_method(c, civ3_window_from_screen, input1, {px, py});
				set_state(c, in_frame, 0);
				if (const uint32_t w = state(c, input)) return w;
				break;
			}
			input1 = 0;
			set_state(c, input, 0);
			continue;
		}
		if (input2_) {
			if (open(c, input2_)) {
				civ3::call_method(c, civ3_window_origin_from_screen, input2_, {px, py});
				set_state(c, in_frame, 1);
				if (const uint32_t w = state(c, input2)) return w;
				break;
			}
			input2_ = 0;
			set_state(c, input2, 0);
			continue;
		}
		break;
	}
	uint32_t found = 0;
	if (const uint32_t modal = state(c, modal_window)) {
		civ3::call_method(c, civ3_window_origin_from_screen, modal, {px, py});
		found = civ3::call(c, civ3_window_hit_test, {state(c, modal_window), px, py});
		if (!found) {
			if (state(c, modal_other)) {
				rc::wr32(c.mem, px, u(saved_x(c)));
				rc::wr32(c.mem, py, u(saved_y(c)));
				civ3::call_method(c, civ3_window_origin_from_screen, state(c, modal_other), {px, py});
				found = civ3::call(c, civ3_window_hit_test, {state(c, modal_other), px, py});
			}
		}
		if (!found) {
			rc::wr32(c.mem, px, u(saved_x(c)));
			rc::wr32(c.mem, py, u(saved_y(c)));
			civ3::call_method(c, civ3_window_from_screen, state(c, modal_window), {px, py});
			set_state(c, in_frame, 0);
			found = state(c, modal_window);
			if (!found) return 0;
		}
	} else {
		for (int32_t i = 0; i < s(rc::rd32(c.mem, civ3::globals::window_root_count)); ++i) {
			found = civ3::call(c, civ3_window_hit_test,
			                   {rc::rd32(c.mem, civ3::globals::window_roots + 4 * u(i)), px, py});
			if (found) break;
		}
		if (!found) return 0;
	}
	if (!state(c, in_frame)) found = Window(c, found).routing_root();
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
CIV3_CDECL(window_hit_test) {
	const Window w(c, A(0));
	const uint32_t px = A(1), py = A(2);
	if (!civ3::call_method(c, civ3_window_shown, w.addr)) return 0;
	const int32_t sx = s(rc::rd32(c.mem, px));
	const uint32_t y_slot = c.esp + 12;
	rc::wr32(c.mem, y_slot, rc::rd32(c.mem, py));
	auto restore = [&]() -> uint32_t {
		rc::wr32(c.mem, px, u(sx));
		rc::wr32(c.mem, py, rc::rd32(c.mem, y_slot));
		return 0;
	};
	auto x = [&]() { return s(rc::rd32(c.mem, px)); };
	auto y = [&]() { return s(rc::rd32(c.mem, py)); };
	auto move = [&](int32_t dx, int32_t dy) {
		rc::wr32(c.mem, px, u(sub(x(), dx)));
		rc::wr32(c.mem, py, u(sub(y(), dy)));
	};
	if (!(w.flags() & 0x20)) {
		rc::wr32(c.mem, px, u(saved_x(c)));
		rc::wr32(c.mem, py, u(saved_y(c)));
	}
	for (int32_t i = 0; i < w.descendant_count(); ++i) {
		const uint32_t child = w.descendants()[i];
		if (Window(c, child).flags() & 0x20) continue;
		if (const uint32_t r = civ3::call(c, civ3_window_hit_test, {child, px, py})) return r;
	}
	// The children drawn over the window: those clipped by its frame
	// (flag 0x8000) as its frame is tested, the others after it.
	auto over = [&](bool framed) -> uint32_t {
		for (int32_t i = 0; i < w.descendant_count(); ++i) {
			if (w.addr != w.routing_root()) continue;
			const uint32_t child = w.descendants()[i];
			const uint32_t f = Window(c, child).flags();
			if (bool(f & 0x8000) == framed && (f & 0x20))
				if (const uint32_t r = civ3::call(c, civ3_window_hit_test, {child, px, py})) return r;
		}
		return 0;
	};
	if (!(w.style() & Window::child)) {
		if (!contains(c, x(), y(), w.addr + 0x1ac)) return restore();
		move(w.area_left(), w.area_top());
	} else {
		if (!contains(c, x(), y(), w.addr + 0x1bc)) return restore();
		move(w.left(), w.top());
		if (const uint32_t r = over(true)) return r;
		if (!contains(c, x(), y(), w.addr + 0x1ac)) {
			if (civ3::call_virtual(c, w.addr, 0x120) && (w.flags() & 0x10000000)) {
				const int32_t top = (w.flags() & titled) && !(w.flags() & untitled) ? w.frame_width() : w.frame_top();
				const int32_t bottom = w.frame_bottom() == -1 ? w.frame_top() : w.frame_bottom();
				// The original keeps the heights in its first two arguments'
				// slots.
				rc::wr32(c.mem, c.esp + 8, u(top));
				rc::wr32(c.mem, c.esp + 4, u(bottom));
				const int32_t at_y = y();
				uint32_t p;
				if (at_y < top) {
					p = pixel(c, w.frame_surfaces()[0], x(), at_y);
				} else if (at_y > sub(sub(w.bottom(), w.top()), bottom)) {
					p = pixel(c, w.frame_surfaces()[3], x(), add(add(sub(w.top(), w.bottom()), at_y), bottom));
				} else if (x() < w.frame_top()) {
					p = pixel(c, w.frame_surfaces()[2], x(), sub(at_y, top));
				} else {
					p = pixel(c, w.frame_surfaces()[1], add(add(sub(w.frame_top(), w.right()), w.left()), x()),
					          sub(at_y, top));
				}
				if (p == key(c)) {
					move(sub(0, w.left()), sub(0, w.top()));
					return restore();
				}
			}
			set_state(c, in_frame, 1);
			return w.addr;
		}
		move(w.area_left(), w.area_top());
	}
	set_state(c, in_frame, 0);
	if (const uint32_t r = over(false)) return r;
	if (w.flags() & 2) return restore();
	if (!civ3::call_virtual(c, w.addr, 0x120) || !(w.flags() & 0x1000000) || (w.flags() & 0x100)) return w.addr;
	const uint32_t p = pixel(c, w.addr + civ3::Form::surface_at, x(), y());
	if (p == key(c)) return restore();
	if (!w.routing_args()[0] || p) return w.addr;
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
CIV3_CDECL(window_cursor_update) {
	constexpr uint32_t depth = 0x24;
	uint32_t window = A(0);
	const uint32_t present = A(1);
	const uint32_t lx = c.esp - 0x18, ly = c.esp - 0x14;
	if (A(2) != 0xffffffff && A(3) != 0xffffffff) {
		rc::wr32(c.mem, lx, A(2));
		rc::wr32(c.mem, ly, A(3));
	} else if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) {
		civ3::virtual_at(c, depth, jgl, 0x2c, {lx, ly});
	} else {
		// Without jgl (before the start, after the shutdown) the original
		// reads a point it never set; no input is routed then, and the
		// rewrite takes the screen's corner.
		rc::wr32(c.mem, lx, 0);
		rc::wr32(c.mem, ly, 0);
	}
	const uint32_t xs = c.esp + 12, ys = c.esp + 16;
	rc::wr32(c.mem, xs, rc::rd32(c.mem, lx));
	rc::wr32(c.mem, ys, rc::rd32(c.mem, ly));
	if (!window) window = civ3::call_at(c, depth, civ3_window_at_pointer, {xs, ys});
	else civ3::method_at(c, depth, civ3_window_origin_from_screen, window, {xs, ys});
	auto erase = [&](uint32_t show) { civ3::call_at(c, depth, civ3_window_cursor_erase, {show}); };
	auto system = [&](uint32_t name) {
		rc::wr32(c.mem, civ3::globals::window_cursor_sprite, 0);
		platform::input::set_cursor(c, platform::input::load_cursor(c, 0, name));
	};
	if (!window) {
		erase(1);
		system(0x7f00);
		return c.eax;
	}
	const Window w(c, window);
	if (!state(c, in_frame) && !(w.flags() & 0x4000000)) {
		if (w.cursor_image()) {
			if (!rc::rd32(c.mem, civ3::globals::window_cursor_sprite)) {
				while (platform::input::show_cursor(c, false) >= 0) {
				}
			} else {
				erase(0);
			}
			if (w.cursor_image() != rc::rd32(c.mem, civ3::globals::window_cursor_sprite)) {
				const civ3::Sprite sprite(c, w.cursor_image());
				rc::wr32(c.mem, civ3::globals::window_cursor_width, u(sprite.width()));
				rc::wr32(c.mem, civ3::globals::window_cursor_height, u(sprite.height()));
				rc::wr32(c.mem, civ3::globals::window_cursor_hotspot, u(w.cursor_x()));
				rc::wr32(c.mem, civ3::globals::window_cursor_hotspot + 4, u(w.cursor_y()));
				const uint32_t pending = civ3::globals::window_pending_surface;
				const uint32_t j1 = Surface(c, pending).jgl_surface();
				const uint32_t cw = rc::rd32(c.mem, civ3::globals::window_cursor_width);
				const uint32_t ch = rc::rd32(c.mem, civ3::globals::window_cursor_height);
				bool same = (j1 ? civ3::virtual_at(c, depth, j1, 0xd8) : 0) == cw;
				if (same) {
					const uint32_t j2 = Surface(c, pending).jgl_surface();
					same = (j2 ? civ3::virtual_at(c, depth, j2, 0xdc) : 0) == ch;
				}
				if (!same)
					civ3::method_at(c, depth, civ3_surface_init, pending,
					                {rc::rd32(c.mem, civ3::globals::window_cursor_width),
					                 rc::rd32(c.mem, civ3::globals::window_cursor_height), 0, 1, 0, 0});
			}
			const int32_t cx = sub(s(rc::rd32(c.mem, lx)), s(rc::rd32(c.mem, civ3::globals::window_cursor_hotspot)));
			const int32_t cy = sub(s(rc::rd32(c.mem, ly)), s(rc::rd32(c.mem, civ3::globals::window_cursor_hotspot + 4)));
			rc::wr32(c.mem, civ3::globals::window_cursor_x, u(cx));
			rc::wr32(c.mem, civ3::globals::window_cursor_y, u(cy));
			rc::wr32(c.mem, civ3::globals::window_cursor_sprite, w.cursor_image());
			const uint32_t cw = rc::rd32(c.mem, civ3::globals::window_cursor_width);
			const uint32_t ch = rc::rd32(c.mem, civ3::globals::window_cursor_height);
			civ3::method_at(c, depth, civ3_surface_copy_area, civ3::globals::window_screen_surface,
			                {civ3::globals::window_pending_surface, u(cx), u(cy), 0, 0, cw, ch});
			const UiRect r(c, c.esp - 0x10);
			r.left() = cx;
			r.top() = cy;
			r.right() = s(cw + u(cx));
			r.bottom() = s(ch + u(cy));
			const uint32_t dirty = civ3::globals::window_cursor_dirty;
			civ3::platform_at<platform::rect::unite>(c, depth, dirty, r.addr, dirty);
			if (!present) return c.eax;
			const uint32_t was = state(c, presenting);
			set_state(c, presenting, 1);
			civ3::call_at(c, depth, civ3_window_present_rectangle, {dirty});
			set_state(c, presenting, was);
			rc::wr32(c.mem, dirty, rc::rd32(c.mem, dirty + 8));
			return c.eax;
		}
		if (rc::rd32(c.mem, civ3::globals::window_cursor_sprite)) {
			erase(1);
			while (platform::input::show_cursor(c, true) < 1) {
			}
		}
		rc::wr32(c.mem, civ3::globals::window_cursor_sprite, 0);
		if (const uint32_t cursor = w.cursor_214(); cursor && rc::rd32(c.mem, cursor + 4)) {
			platform::input::set_cursor(c, rc::rd32(c.mem, cursor + 4));
			return c.eax;
		}
		const uint32_t name = w.system_cursor();
		platform::input::set_cursor(c, platform::input::load_cursor(c, 0, name ? name : 0x7f00));
		return c.eax;
	}
	const int32_t part = s(civ3::virtual_at(c, depth, w.addr, 0x144, {rc::rd32(c.mem, xs), rc::rd32(c.mem, ys)}));
	uint32_t name;
	switch (part) {
	case -2:
	case -1:
	case 1:
		return c.eax;
	case 0:
	case 2:
		erase(1);
		rc::wr32(c.mem, civ3::globals::window_resize_cursor, 1);
		system(0x7f00);
		return c.eax;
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
		return c.eax;
	}
	erase(1);
	rc::wr32(c.mem, civ3::globals::window_cursor_sprite, 0);
	rc::wr32(c.mem, civ3::globals::window_resize_cursor, 1);
	platform::input::set_cursor(c, platform::input::load_cursor(c, 0, name));
	return c.eax;
}

// The pointer: the window it is over, found from the windows that hold it,
// the modal window or the roots by a hit test of each window's tree (its
// frame's transparent pixels excluded), and the cursor that window shows: a
// sprite of its own drawn by the engine over the hidden system cursor, a
// system cursor, or a resize cursor over its frame's edges.
#include "civ3/engine/state.h"
#include "civ3/guest/global.h"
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

struct PointerPosition {
	int32_t x, y;
	CIV3_FIELDS(x, y)
};

struct CursorHandle {
	uint32_t unused_0, handle;
	CIV3_FIELDS(handle)
};

static_assert(offsetof(CursorHandle, handle) == 4);

CIV3_GLOBAL(pointer_screen, pointer_screen, PointerPosition);
CIV3_GLOBAL(cursor_hotspot, window_cursor_hotspot, PointerPosition);
CIV3_GLOBAL(resize_cursor, window_resize_cursor, uint32_t);

bool open(Window* w) { return w->style & Window::open_style; }
uint32_t key() { return color_key() & 0x7fffffff; }
uint32_t pixel(Surface* surface, int32_t x, int32_t y) {
	return surface->Surface::get_pixel(static_cast<uint32_t>(x), static_cast<uint32_t>(y));
}

constexpr uint32_t titled = 0x10, untitled = 0x400000;

} // namespace

// The window under the screen point (*x, *y), which it converts to that
// window's coordinates: the windows that hold the pointer first (the
// hovered ones, then those that hold the input; one that has closed is
// forgotten), then the modal window and its companion, or else the roots,
// front first, by Window::hit_test. A window found in its frame is
// answered as itself, one found in its client area as its drawing owner.
Window* window_at_pointer(int32_t* px, int32_t* py) {
	WindowSystemState* state = &window_system();
	PointerPosition* saved = &pointer_screen();
	saved->x = (*px);
	saved->y = (*py);
	Window* held2 = state->secondary_hovered_window, *input1 = state->input_holder, *input2 = state->secondary_input_holder;
	for (;;) {
		if (Window* held = state->hovered_window) {
			if (open(held)) {
				held->Window::from_screen(px, py);
				state->pointer_in_frame = 0;
				if (Window* result = state->hovered_window) return result;
				break;
			}
			state->hovered_window = nullptr;
			continue;
		}
		if (held2) {
			if (open(held2)) {
				held2->Window::origin_from_screen(px, py);
				state->pointer_in_frame = 1;
				if (Window* result = state->secondary_hovered_window) return result;
				break;
			}
			held2 = nullptr;
			state->secondary_hovered_window = nullptr;
			continue;
		}
		if (input1) {
			if (open(input1)) {
				input1->Window::from_screen(px, py);
				state->pointer_in_frame = 0;
				if (Window* result = state->input_holder) return result;
				break;
			}
			input1 = nullptr;
			state->input_holder = nullptr;
			continue;
		}
		if (input2) {
			if (open(input2)) {
				input2->Window::origin_from_screen(px, py);
				state->pointer_in_frame = 1;
				if (Window* result = state->secondary_input_holder) return result;
				break;
			}
			input2 = nullptr;
			state->secondary_input_holder = nullptr;
			continue;
		}
		break;
	}
	Window* found(0);
	if (Window* modal = state->modal_window) {
		modal->Window::origin_from_screen(px, py);
		found = state->modal_window->Window::hit_test(px, py);
		if (!found && state->modal_other) {
			(*px) = saved->x;
			(*py) = saved->y;
			state->modal_other->Window::origin_from_screen(px, py);
			found = state->modal_other->Window::hit_test(px, py);
		}
		if (!found) {
			(*px) = saved->x;
			(*py) = saved->y;
			state->modal_window->Window::from_screen(px, py);
			state->pointer_in_frame = 0;
			found = state->modal_window;
		}
	} else {
		for (int32_t i = 0; i < window_root_count(); ++i) {
			found = window_roots()[i]->Window::hit_test(px, py);
			if (found) break;
		}
	}
	if (found && !state->pointer_in_frame) found = static_cast<Window*>(found->routing_root);
	return found;
}

} // namespace civ3::engine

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
civ3::Window* civ3::Window::hit_test(int32_t* px, int32_t* py) {
	Window* w = this;
	Window* empty(0);
	if (!w->Window::shown()) return empty;
	const int32_t sx = (*px);
	const int32_t sy = (*py);
	auto restore = [&]() -> Window* {
		(*px) = sx;
		(*py) = sy;
		return empty;
	};
	auto x = [&]() -> decltype(auto) { return (*px); };
	auto y = [&]() -> decltype(auto) { return (*py); };
	auto move = [&](int32_t dx, int32_t dy) {
		(*px) = x() - dx;
		(*py) = y() - dy;
	};
	if (!(w->flags & 0x20)) {
		engine::PointerPosition* point = &engine::pointer_screen();
		(*px) = point->x;
		(*py) = point->y;
	}
	for (int32_t i = 0; i < w->descendant_count; ++i) {
		Window* child = w->descendants[i];
		if (child->flags & 0x20) continue;
		if (Window* hit = child->Window::hit_test(px, py)) return hit;
	}
	// The children drawn over the window: those clipped by its frame
	// (flag 0x8000) as its frame is tested, the others after it.
	auto over = [&](bool framed) -> Window* {
		for (int32_t i = 0; i < w->descendant_count; ++i) {
			if (w != w->routing_root) continue;
			Window* child = w->descendants[i];
			const uint32_t f = child->flags;
			if (bool(f & 0x8000) == framed && (f & 0x20))
				if (Window* hit = child->Window::hit_test(px, py)) return hit;
		}
		return empty;
	};
	if (!(w->style & Window::child)) {
		if (!ui::rect_contains(x(), y(), reinterpret_cast<UiRect*>(&w->area_left))) return restore();
		move(w->area_left, w->area_top);
	} else {
		if (!ui::rect_contains(x(), y(), reinterpret_cast<UiRect*>(&w->left))) return restore();
		move(w->left, w->top);
		if (Window* r = over(true)) return r;
		if (!ui::rect_contains(x(), y(), reinterpret_cast<UiRect*>(&w->area_left))) {
			if (w->has_drawing_surface() && (w->flags & 0x10000000)) {
				const int32_t top = (w->flags & engine::titled) && !(w->flags & engine::untitled) ? w->frame_width : w->frame_top;
				const int32_t bottom = w->frame_bottom == -1 ? w->frame_top : w->frame_bottom;
				const int32_t at_y = y();
				uint32_t p;
				if (at_y < top) {
					p = engine::pixel(static_cast<Surface*>(w->frame_surfaces[0]), x(), at_y);
				} else if (at_y > w->bottom - w->top - bottom) {
					p = engine::pixel(static_cast<Surface*>(w->frame_surfaces[3]), x(), w->top - w->bottom + at_y + bottom);
				} else if (x() < w->frame_top) {
					p = engine::pixel(static_cast<Surface*>(w->frame_surfaces[2]), x(), at_y - top);
				} else {
					p = engine::pixel(static_cast<Surface*>(w->frame_surfaces[1]), w->frame_top - w->right + w->left + x(), at_y - top);
				}
				if (p == engine::key()) {
					move(0 - w->left, 0 - w->top);
					return restore();
				}
			}
			engine::window_system().pointer_in_frame = 1;
			return w;
		}
		move(w->area_left, w->area_top);
	}
	engine::window_system().pointer_in_frame = 0;
	if (Window* r = over(false)) return r;
	if (w->flags & 2) return restore();
	if (!w->has_drawing_surface() || !(w->flags & 0x1000000) || (w->flags & 0x100)) return w;
	const uint32_t p = engine::pixel(static_cast<civ3::Surface*>(static_cast<Form*>(w)), x(), y());
	if (p == engine::key()) return restore();
	if (!w->blit_alpha || p) return w;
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
void civ3::engine::window_cursor_update(Window* window, uint32_t present, int32_t x, int32_t y) {
	int32_t x_slot_storage = x;
	int32_t y_slot_storage = y;

	int32_t ly_storage{};
	int32_t lx_storage{};
	int32_t& lx = lx_storage, &ly = ly_storage;
	if (x != -1 && y != -1) {
		lx = x;
		ly = y;
	} else if (engine::WindowGraphics* graphics = engine::window_graphics()) {
		graphics->screen_to_client(&lx, &ly);
	} else {
		// With no graphics object the original leaves the point unset.
		lx = 0;
		ly = 0;
	}
	int32_t& xs = x_slot_storage, &ys = y_slot_storage;
	xs = lx;
	ys = ly;
	if (!window) window = engine::window_at_pointer(&xs, &ys);
	else window->Window::origin_from_screen(&xs, &ys);
	auto erase = [&](uint32_t show) { engine::window_cursor_erase(show); };
	auto system = [&](uint32_t name) {
		engine::window_cursor_sprite() = nullptr;
		platform::input::set_cursor(static_cast<platform::input::SystemCursor>(name));
	};
	if (!window) {
		erase(1);
		system(0x7f00);
		return;
	}
	Window* w = window;
	if (!engine::window_system().pointer_in_frame && !(w->flags & 0x4000000)) {
		if (w->cursor_image) {
			if (!engine::window_cursor_sprite()) {
				while (platform::input::show_cursor(false) >= 0) {
				}
			} else {
				erase(0);
			}
			if (w->cursor_image != engine::window_cursor_sprite()) {
				civ3::Sprite* sprite(w->cursor_image);
				engine::window_cursor_width() = static_cast<uint32_t>(sprite->width);
				engine::window_cursor_height() = static_cast<uint32_t>(sprite->height);
				engine::cursor_hotspot().x = w->cursor_x;
				engine::cursor_hotspot().y = w->cursor_y;
				Surface* pending = &engine::pending_surface();
				JglSurface* before = drawing_surface(pending);
				const uint32_t cw = engine::window_cursor_width(), ch = engine::window_cursor_height();
				bool same = static_cast<uint32_t>(before ? before->get_width() : 0) == cw;
				if (same) {
					JglSurface* again = drawing_surface(pending);
					same = static_cast<uint32_t>(again ? again->get_height() : 0) == ch;
				}
				if (!same)
					pending->Surface::init(engine::window_cursor_width(), engine::window_cursor_height(), 0, 1, 0, 0);
			}
			const int32_t cx = lx - engine::cursor_hotspot().x;
			const int32_t cy = ly - engine::cursor_hotspot().y;
			engine::window_cursor_x() = cx;
			engine::window_cursor_y() = cy;
			engine::window_cursor_sprite() = w->cursor_image;
			const uint32_t cw = engine::window_cursor_width();
			const uint32_t ch = engine::window_cursor_height();
			engine::screen_surface().Surface::copy_area(&engine::pending_surface(), static_cast<uint32_t>(cx), static_cast<uint32_t>(cy), 0, 0, cw, ch);
			UiRect r_storage{};
			UiRect* r = &r_storage;
			r->left = cx;
			r->top = cy;
			r->right = static_cast<int32_t>(cw + static_cast<uint32_t>(cx));
			r->bottom = static_cast<int32_t>(ch + static_cast<uint32_t>(cy));
			UiRect* dirty = &engine::window_cursor_dirty();
			civ3::set_rect(dirty, civ3::get_rect(r).united(civ3::get_rect(dirty)));
			if (!present) return;
			const uint32_t was = engine::window_system().presenting;
			engine::window_system().presenting = 1;
			engine::window_present_rectangle(dirty);
			engine::window_system().presenting = was;
			dirty->left = dirty->right;
			return;
		}
		if (engine::window_cursor_sprite()) {
			erase(1);
			while (platform::input::show_cursor(true) < 1) {
			}
		}
		engine::window_cursor_sprite() = nullptr;
		if (engine::CursorHandle* cursor = static_cast<engine::CursorHandle*>(w->cursor_214); cursor && cursor->handle) {
			platform::input::set_cursor(static_cast<platform::input::SystemCursor>(cursor->handle));
			return;
		}
		const uint32_t name = w->system_cursor;
		platform::input::set_cursor(static_cast<platform::input::SystemCursor>(name ? name : 0x7f00));
		return;
	}
	const int32_t part = w->hit_frame(xs, ys);
	uint32_t name;
	switch (part) {
	case -2:
	case -1:
	case 1:
		return;
	case 0:
	case 2:
		erase(1);
		engine::resize_cursor() = 1;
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
	engine::window_cursor_sprite() = nullptr;
	engine::resize_cursor() = 1;
	platform::input::set_cursor(static_cast<platform::input::SystemCursor>(name));
}


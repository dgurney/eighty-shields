// Making a window (docs/re/engine-windows.md, "Making a window"): its frame's
// four surfaces, its place (negative coordinates count from its parent's or
// the screen's far side), its registration as a root or a child, its frame
// and client rectangles, its title and frame, its scroll bars; a form's
// frame sprites, background surface and its own surface at its client size.
#include "civ3/ui/controls.h"
#include "civ3/crt/runtime.h"

CIV3_HAND_WRITTEN(window_reset);
CIV3_HAND_WRITTEN(window_set_title);
CIV3_HAND_WRITTEN(window_inner_rect);
CIV3_HAND_WRITTEN(window_outer_rect);
CIV3_HAND_WRITTEN(window_register_root);
CIV3_HAND_WRITTEN(window_add_child);
CIV3_HAND_WRITTEN(window_register_control);
CIV3_HAND_WRITTEN(window_clear_caption_buttons);
CIV3_HAND_WRITTEN(window_create_base);
CIV3_HAND_WRITTEN(cursor_refresh);
CIV3_HAND_WRITTEN(form_measure_frame);
CIV3_HAND_WRITTEN(window_inner_size);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_set_palette);
CIV3_RECOMPILED(scroll_bar_construct);
CIV3_RECOMPILED(scroll_bar_create_child_horizontal);
CIV3_RECOMPILED(scroll_bar_create_child_vertical);
CIV3_RECOMPILED(exit);

namespace {

using civ3::Form;
using civ3::Window;

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s(uint32_t v) { return static_cast<int32_t>(v); }

// A new object of `size` bytes made by `construct` (thiscall, no
// arguments), or 0 where the heap has none.
uint32_t make(rc::Cpu& c, uint32_t size, rc::HostFn construct) {
	const civ3::gaddr<void> memory = civ3::direct<civ3::crt::operator_new>(c, size);
	return memory.addr ? civ3::call_method(c, construct, memory.addr) : 0;
}

constexpr int32_t out_of_memory = 4, not_a_form = 3;
// The roots' array's size (MAX_PARENTS).
constexpr int32_t max_roots = 0x80;

} // namespace

// A window made (x, y, width, height, title, flags, parent, refreshed_with,
// frame): the result 0, or 4 without memory, 3 for a form's flags
// (0xf0000000) on a plain window, or refreshed_with's slot 0x170's error.
// Its four frame surfaces first; then its place, where a negative x or y
// counts from the far side of its parent's area or of the screen, and a
// window without a parent takes the host window (window_host) as its
// parent; its registration in its parent, or as a root (the program ends
// with a message where there are already 0x80); its style's frame bit 2
// (flags 0x1d, not 0x80); its outer and client rectangles; its title and
// frame (slot 0x134); refreshed_with told (slot 0x170); its caption's and
// resize edge's heights; its scroll bars (flags 4 and 8), its own (slot
// 0x18) for flag 0x40; its caption buttons released; it becomes the
// dispatch's window, a control of its parent for flag 0x100000, and made.
CIV3_THISCALL(window_create_base, 9) {
	const Window w(c, c.ecx);
	int32_t x = s(A(0)), y = s(A(1));
	const int32_t width = s(A(2)), height = s(A(3));
	const uint32_t title = A(4), refreshed = A(7), frame = A(8);
	uint32_t flags = A(5), parent = A(6);
	civ3::call_method(c, civ3_window_reset, w.addr);
	if (frame) {
		w.frame_width() = s(rc::rd32(c.mem, frame));
		w.frame_top() = s(rc::rd32(c.mem, frame + 4));
		w.frame_bottom() = s(rc::rd32(c.mem, frame + 8));
	}
	w.state() |= Window::opened;
	for (uint32_t i = 0; i < 4; ++i) {
		const uint32_t surface = make(c, civ3::Surface::size, civ3_surface_construct);
		w.frame_surfaces()[i] = surface;
		if (!surface) return out_of_memory;
	}
	if ((flags & 0xf0000000) && !civ3::call_virtual(c, w.addr, 0x120)) return not_a_form;
	if (flags & 0x80000) flags |= 0x20;
	const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl);
	if (x < 0) {
		if (parent) {
			const Window p(c, parent);
			x = s(u(x) + (u(p.area_right()) - u(p.area_left()) - u(width)));
		} else if (jgl) {
			x = s(u(x) + (civ3::call_virtual(c, jgl, 0xa8) - u(width)));
		} else {
			x = s(u(x) - u(width));
		}
	}
	if (y < 0) {
		if (parent) {
			const Window p(c, parent);
			y = s(u(y) + (u(p.area_bottom()) - u(p.area_top()) - u(height)));
		} else if (const uint32_t j = rc::rd32(c.mem, civ3::globals::jgl)) {
			y = s(u(y) + (civ3::call_virtual(c, j, 0xac) - u(height)));
		} else {
			y = s(u(y) - u(height));
		}
	}
	if (!parent) {
		if (const uint32_t host = rc::rd32(c.mem, civ3::globals::window_host)) parent = host;
	}
	w.flags() = flags;
	w.parent() = parent;
	w.refreshed_with() = refreshed;
	if (title && rc::rd8(c.mem, title) && !(flags & 0x400080)) w.flags() = flags | 0x10;
	if (parent) {
		civ3::call_method(c, civ3_window_add_child, parent, {w.addr});
	} else {
		if (s(rc::rd32(c.mem, civ3::globals::window_root_count)) == max_roots) {
			civ3::call_method(c, civ3_window_reset, w.addr);
			civ3::call_import(c, civ3::imports::MessageBoxA,
			                  {0, civ3::globals::str_too_many_parents, civ3::globals::str_increase_max_parents, 0});
			civ3::call(c, civ3_exit, {4});
		}
		civ3::call(c, civ3_window_register_root, {w.addr});
	}
	if (const uint32_t f = w.flags(); (f & 0x80) || !(f & 0x1d)) {
		w.style() &= ~Window::child;
		w.flags() = f & 0xfffffbee;
	} else {
		w.style() |= Window::child;
	}
	const uint32_t area = w.addr + 0x1ac, outer = w.addr + 0x1bc;
	auto put = [&](uint32_t at, int32_t l, int32_t t, int32_t r, int32_t b) {
		rc::wr32(c.mem, at, u(l));
		rc::wr32(c.mem, at + 4, u(t));
		rc::wr32(c.mem, at + 8, u(r));
		rc::wr32(c.mem, at + 12, u(b));
	};
	const int32_t right = s(u(x) + u(width)), bottom = s(u(y) + u(height));
	if (!(w.flags() & 0x800) && (w.style() & Window::child)) {
		put(outer, x, y, right, bottom);
		put(area, x, y, right, bottom);
		civ3::call_method(c, civ3_window_inner_rect, w.addr, {area});
	} else {
		put(area, x, y, right, bottom);
		if (w.style() & Window::child) {
			put(outer, x, y, right, bottom);
			civ3::call_method(c, civ3_window_outer_rect, w.addr, {outer});
		}
	}
	if (w.style() & Window::child) {
		const int32_t ol = w.left(), ot = w.top();
		w.area_left() = s(u(w.area_left()) - u(ol));
		w.area_right() = s(u(w.area_right()) - u(ol));
		w.area_top() = s(u(w.area_top()) - u(ot));
		w.area_bottom() = s(u(w.area_bottom()) - u(ot));
	}
	w.initial_area().left() = w.area_left();
	w.initial_area().top() = w.area_top();
	w.initial_area().right() = w.area_right();
	w.initial_area().bottom() = w.area_bottom();
	civ3::call_method(c, civ3_window_set_title, w.addr, {title});
	civ3::call_virtual(c, w.addr, 0x134);
	if (refreshed) {
		if (const uint32_t error = civ3::call_virtual(c, refreshed, 0x170, {w.addr})) {
			civ3::call_method(c, civ3_window_reset, w.addr);
			return error;
		}
	}
	flags = w.flags();
	if (flags & 0x10) w.caption_hit_height() = w.frame_width();
	else if (!(flags & 0x20)) w.caption_hit_height() = w.frame_top();
	w.resize_hit_width() = (flags & 0x400) ? w.frame_top() : 0;
	const uint32_t bar = rc::rd32(c.mem, civ3::globals::scroll_bar_width);
	if (flags & 4) {
		if (flags & 0x40) w.scroll_h() = civ3::call_virtual(c, w.addr, 0x18);
		if (!w.scroll_h()) {
			const uint32_t scroll = make(c, 0x13c0, civ3_scroll_bar_construct);
			w.scroll_h() = scroll;
			if (!scroll) return out_of_memory;
			const uint32_t span = (w.flags() & 8) ? u(w.area_right()) - u(w.area_left()) - bar
			                                       : u(w.area_right()) - u(w.area_left());
			civ3::call_method(c, civ3_scroll_bar_create_child_horizontal, scroll,
			                  {0, u(w.area_bottom()) - bar, span, w.addr, 0xfffffffe});
			civ3::call_virtual(c, w.scroll_h(), Window::open, {0});
		}
	}
	if (w.flags() & 8) {
		if (w.flags() & 0x40) w.scroll_v() = civ3::call_virtual(c, w.addr, 0x18);
		if (!w.scroll_v()) {
			const uint32_t scroll = make(c, 0x13c0, civ3_scroll_bar_construct);
			w.scroll_v() = scroll;
			if (!scroll) return out_of_memory;
			const uint32_t span = (w.flags() & 4) ? u(w.area_bottom()) - u(w.area_top()) - bar
			                                       : u(w.area_bottom()) - u(w.area_top());
			civ3::call_method(c, civ3_scroll_bar_create_child_vertical, scroll,
			                  {u(w.area_right()) - bar, 0, span, w.addr, 0xffffffff});
			civ3::call_virtual(c, w.scroll_v(), Window::open, {0});
		}
	}
	civ3::call_method(c, civ3_window_clear_caption_buttons, w.addr);
	rc::wr32(c.mem, civ3::globals::engine_dispatch_window, w.addr);
	if (w.flags() & 0x100000) civ3::call_method(c, civ3_window_register_control, w.addr, {parent});
	w.style() |= Window::made;
	return 0;
}

// A form made (window_create_base's arguments): its frame sprites from
// the defaults (flags 0x30000000), its background surface (0x40000000),
// the window, then its surface at its client size (with its scroll bars'
// room, or its outer size less its frame for flag 0x800), of 16 bits for
// flag 0x80000000, in the windows' palette. The original keeps the
// sizes in its arguments' slots.
CIV3_THISCALL(window_create, 9) {
	const Form form(c, c.ecx);
	const uint32_t flags = A(5);
	civ3::call_method(c, civ3_cursor_refresh, form.addr);
	if (flags & 0x30000000) {
		// The defaults' order: the title's corners and edge, the bottom's,
		// the sides', the top's.
		constexpr uint32_t from[] = {0, 1, 2, 3, 6, 7, 5, 4, 9, 8, 10};
		for (uint32_t i = 0; i < 11; ++i)
			form.frame_sprites()[i] = rc::rd32(c.mem, civ3::globals::window_frame_defaults + 4 * from[i]);
	}
	if (flags & 0x40000000) form.background_surface() = make(c, civ3::Surface::size, civ3_surface_construct);
	if (const uint32_t error = civ3::call_method(c, civ3_window_create_base, form.addr,
	                                             {A(0), A(1), A(2), A(3), A(4), flags, A(6), A(7), A(8)}))
		return error;
	civ3::call_method(c, civ3_form_measure_frame, form.addr);
	const uint32_t ws = c.esp + 12, hs = c.esp + 16;
	if (!(flags & 0x800)) {
		civ3::call_method(c, civ3_window_inner_size, form.addr, {ws, hs});
	} else {
		const uint32_t bar = rc::rd32(c.mem, civ3::globals::scroll_bar_width);
		if (form.window().flags() & 8) rc::wr32(c.mem, ws, rc::rd32(c.mem, ws) + bar);
		if (form.window().flags() & 4) rc::wr32(c.mem, hs, rc::rd32(c.mem, hs) + bar);
	}
	const uint32_t surface = form.surface().addr;
	if (const uint32_t error = civ3::call_method(c, civ3_surface_init, surface,
	                                             {rc::rd32(c.mem, ws), rc::rd32(c.mem, hs), flags >> 28 & 8, 1, 0, 0}))
		return error;
	civ3::call_method(c, civ3_surface_set_palette, surface, {rc::rd32(c.mem, civ3::globals::window_palette)});
	return 0;
}

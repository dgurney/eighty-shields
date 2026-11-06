// The window's drawing (docs/re/engine-windows.md, "Drawing a window"): its
// frame's four surfaces made at its size and drawn (bevelled edges, a
// background and the title), its background drawn into the screen, and its
// frame's surfaces copied into the screen around it.
#include "civ3/ui/controls.h"
#include "platform/rect.h"

CIV3_HAND_WRITTEN(debug_trace);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_origin_to_screen);
CIV3_HAND_WRITTEN(window_invalidate);
CIV3_HAND_WRITTEN(window_invalidate_child);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_set_palette);
CIV3_HAND_WRITTEN(surface_clear);
CIV3_HAND_WRITTEN(surface_tile);
CIV3_HAND_WRITTEN(surface_draw_frame_rect);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(surface_draw_text_right_in_rect);
CIV3_RECOMPILED(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_fill);
CIV3_HAND_WRITTEN(surface_fill_rect);
CIV3_HAND_WRITTEN(surface_copy_at);
CIV3_HAND_WRITTEN(surface_copy_area);

namespace {

using civ3::Surface;
using civ3::UiRect;
using civ3::Window;

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s(uint32_t v) { return static_cast<int32_t>(v); }
int32_t add(int32_t a, int32_t b) { return s(u(a) + u(b)); }
int32_t sub(int32_t a, int32_t b) { return s(u(a) - u(b)); }

platform::Rect read(UiRect r) { return {r.left(), r.top(), r.right(), r.bottom()}; }
void write(UiRect r, const platform::Rect& v) {
	r.left() = v.left;
	r.top() = v.top;
	r.right() = v.right;
	r.bottom() = v.bottom;
}

constexpr uint32_t titled = 0x10, untitled = 0x400000;
int32_t frame_top(Window w) { return (w.flags() & titled) && !(w.flags() & untitled) ? w.frame_width() : w.frame_top(); }
int32_t frame_bottom(Window w) { return w.frame_bottom() == -1 ? w.frame_top() : w.frame_bottom(); }
bool part(int32_t which, int32_t n) { return which == -1 || which == n; }

uint32_t jgl_of(rc::Cpu& c, uint32_t surface) { return Surface(c, surface).jgl_surface(); }

} // namespace

// The window's slot 0x134: a framed window's four frame surfaces made again
// at its outer size (the top's and bottom's its width by the frame's
// heights, at least 1, the sides' the border's width by what is between),
// each in the default palette and cleared to the colour key, then drawn
// (slot 0x138 with -1).
CIV3_THISCALL(window_draw_frame, 0) {
	const Window w(c, c.ecx);
	civ3::call(c, civ3_debug_trace);
	if (!(w.style() & Window::child)) return c.eax;
	const int32_t top = std::max(frame_top(w), 1), bottom = std::max(frame_bottom(w), 1);
	auto make = [&](uint32_t surface, int32_t width, int32_t height) {
		civ3::call_method(c, civ3_surface_init, surface, {u(width), u(height), 0, 1, 0, 0});
		civ3::call_method(c, civ3_surface_set_palette, surface, {rc::rd32(c.mem, civ3::globals::window_palette)});
		civ3::call_method(c, civ3_surface_clear, surface, {rc::rd32(c.mem, civ3::globals::color_key)});
	};
	make(w.frame_surfaces()[0], sub(w.right(), w.left()), top);
	if (w.frame_bottom()) make(w.frame_surfaces()[3], sub(w.right(), w.left()), bottom);
	if (w.frame_top()) {
		const int32_t side = sub(sub(sub(w.bottom(), w.top()), bottom), top);
		make(w.frame_surfaces()[2], w.frame_top(), side);
		make(w.frame_surfaces()[1], w.frame_top(), side);
	}
	civ3::call_virtual(c, w.addr, 0x138, {0xffffffff});
	return c.eax;
}

// The window's slot 0x138 (which: -1 for all, or 0 top, 1 right, 2 bottom,
// 3 left): a framed window of a title or of flag 1 draws each of its frame
// surfaces as the part of its outer rectangle that the surface covers: the
// background sprite tiled, or the background colour; the outer bevel
// (light over dark) and the inner one around the client area, `margin`
// lines each; on the top the title, within the border, in the title's
// style and font, left, right or centred; each then given to slot 0x11c.
// The surfaces' clips are fetched into a local nothing reads.
CIV3_THISCALL(window_draw_frame_parts, 1) {
	const Window w(c, c.ecx);
	constexpr uint32_t depth = 0x58;
	if (!(w.style() & Window::child) || !(w.flags() & 0x11)) return c.eax;
	const int32_t top = frame_top(w), bottom = frame_bottom(w);
	const int32_t width = sub(w.right(), w.left()), height = sub(w.bottom(), w.top());
	const int32_t inner_left = sub(w.frame_top(), 1), inner_top = sub(top, 1);
	const int32_t inner_right = add(add(sub(w.area_right(), w.area_left()), 2), inner_left);
	const int32_t inner_bottom = add(add(sub(sub(height, bottom), top), 2), inner_top);
	const int32_t which = s(A(0));
	const UiRect r(c, c.esp - 0x30);
	const uint32_t unread_clip = c.esp - 0x10;
	auto fetch_clip = [&](uint32_t f) {
		if (const uint32_t j = jgl_of(c, f)) civ3::virtual_at(c, depth, j, 0xd0, {unread_clip});
	};
	auto end = [&](uint32_t f) {
		if (const uint32_t j = jgl_of(c, f)) civ3::virtual_at(c, depth, j, 0xc4);
	};
	auto background = [&](uint32_t f, int32_t x, int32_t y) {
		if (const uint32_t sprite = w.background_sprite())
			civ3::method_at(c, depth, civ3_surface_tile, f, {sprite, u(x), u(y), 0, 0, u(width), u(height)});
		else civ3::method_at(c, depth, civ3_surface_clear, f, {w.background_color()});
	};
	// The bevels: `margin` rectangles from the outer one inwards in light
	// over dark, then from the inner one outwards in dark over light.
	auto bevels = [&](uint32_t f, int32_t dx, int32_t dy) {
		platform::Rect b{dx, dy, add(width, dx), add(height, dy)};
		for (int32_t i = 0; i < w.frame_margin(); ++i) {
			write(r, b);
			civ3::method_at(c, depth, civ3_surface_draw_frame_rect, f, {r.addr, w.frame_light(), w.frame_dark()});
			b = {add(b.left, 1), add(b.top, 1), sub(b.right, 1), sub(b.bottom, 1)};
		}
		write(r, b);
		b = {add(inner_left, dx), add(inner_top, dy), add(inner_right, dx), add(inner_bottom, dy)};
		write(r, b);
		for (int32_t i = 0; i < w.frame_margin(); ++i) {
			civ3::method_at(c, depth, civ3_surface_draw_frame_rect, f, {r.addr, w.frame_dark(), w.frame_light()});
			b = {sub(b.left, 1), sub(b.top, 1), add(b.right, 1), add(b.bottom, 1)};
			write(r, b);
		}
	};
	if (const uint32_t f = w.frame_surfaces()[0]; f && part(which, 0)) {
		fetch_clip(f);
		background(f, 0, 0);
		bevels(f, 0, 0);
		if (w.title().get()) {
			if (const uint32_t j = jgl_of(c, f)) civ3::virtual_at(c, depth, j, 0xd0, {r.addr});
			const int32_t m = w.frame_margin();
			write(r, {add(r.left(), m), add(r.top(), m), sub(r.right(), m), sub(r.bottom(), m)});
			civ3::method_at(c, depth, civ3_surface_set_style0, f,
			                {u(w.title_colors()[0]), u(w.title_colors()[1]), u(w.title_colors()[2]), u(w.title_colors()[3])});
			civ3::method_at(c, depth, civ3_surface_set_font, f, {w.title_font(), 0, 0, 0});
			civ3::method_at(c, depth, civ3_surface_set_clip, f, {r.addr});
			r.left() = add(r.left(), w.title_indent());
			const uint32_t title_now = w.title().get();
			if (title_now) {
				uint32_t length = 0;
				while (rc::rd8(c.mem, title_now + length)) ++length;
				const rc::HostFn draw = (w.flags() & 0x10000) ? civ3_surface_draw_text_left_in_rect
				                      : (w.flags() & 0x40000)  ? civ3_surface_draw_text_right_in_rect
				                                               : civ3_surface_draw_text_in_rect;
				civ3::method_at(c, depth, draw, f, {title_now, r.addr, length});
			}
		}
		end(f);
		civ3::virtual_at(c, depth, w.addr, 0x11c, {f, 0});
	}
	if (const uint32_t f = w.frame_surfaces()[3]; f && part(which, 2)) {
		fetch_clip(f);
		background(f, 0, sub(height, bottom));
		bevels(f, 0, sub(bottom, height));
		end(f);
		civ3::virtual_at(c, depth, w.addr, 0x11c, {f, 2});
	}
	if (const uint32_t f = w.frame_surfaces()[2]; f && part(which, 3)) {
		fetch_clip(f);
		end(f);
		background(f, 0, top);
		bevels(f, 0, sub(0, top));
		end(f);
		civ3::virtual_at(c, depth, w.addr, 0x11c, {f, 3});
	}
	if (const uint32_t f = w.frame_surfaces()[1]; f && part(which, 1)) {
		fetch_clip(f);
		background(f, sub(width, w.frame_top()), top);
		bevels(f, add(sub(w.left(), w.right()), w.frame_top()), sub(0, top));
		end(f);
		civ3::virtual_at(c, depth, w.addr, 0x11c, {f, 1});
	}
	return c.eax;
}

// The window's slot 0x13c: its client area drawn into the screen, within
// `rect` where one is given: the background colour, or the background
// surface (+0x19c) tiled from its centred place or, with +0x1a0, centred
// with the colour around it. The original's fills around a centred surface
// take its place as their sizes, which is right only at the screen's
// corner; the rewrite keeps them.
CIV3_THISCALL(window_draw_background, 1) {
	const Window w(c, c.ecx);
	constexpr uint32_t depth = 0x48;
	const uint32_t screen = civ3::globals::window_screen_surface;
	const uint32_t image = w.unknown_19c();
	const UiRect area(c, c.esp - 0x30), cut(c, c.esp - 0x20);
	const uint32_t saved_clip = c.esp - 0x10;
	const platform::Rect a{add(w.area_left(), w.left()), add(w.area_top(), w.top()), add(w.area_right(), w.left()),
	                       add(w.area_bottom(), w.top())};
	write(area, a);
	const uint32_t rect = A(0);
	if (!image) {
		if (rect) write(area, a.intersect(read(UiRect(c, rect))));
		civ3::method_at(c, depth, civ3_surface_fill_rect, screen, {area.addr, w.unknown_160()});
		return c.eax;
	}
	if (const uint32_t j = jgl_of(c, screen)) civ3::virtual_at(c, depth, j, 0xc8, {saved_clip});
	if (rect) {
		write(cut, a.intersect(read(UiRect(c, rect))));
		civ3::method_at(c, depth, civ3_surface_set_clip, screen, {cut.addr});
	} else {
		civ3::method_at(c, depth, civ3_surface_set_clip, screen, {area.addr});
	}
	const uint32_t ij = jgl_of(c, image);
	const int32_t iw = ij ? s(civ3::virtual_at(c, depth, ij, 0xd8)) : 0;
	// The original keeps the image's width in its argument's slot.
	rc::wr32(c.mem, c.esp + 4, u(iw));
	const uint32_t ij2 = jgl_of(c, image);
	const int32_t ih = ij2 ? s(civ3::virtual_at(c, depth, ij2, 0xdc)) : 0;
	const int32_t aw = sub(a.right, a.left), ah = sub(a.bottom, a.top);
	auto half = [](int32_t v) { return v / 2; };
	int32_t x = add(half(sub(aw, iw)), a.left);
	int32_t y = add(half(sub(ah, ih)), a.top);
	if (!w.unknown_1a0()) {
		// The tiling's offset, so that a tile lies at the centred place.
		auto offset = [&](int32_t at, int32_t size) {
			if (at <= 0) return sub(0, at);
			const int32_t magnitude = at < 0 ? sub(0, at) : at;
			if (size == 0 || (magnitude == INT32_MIN && size == -1)) civ3::divide_error(c, "window_draw_background");
			return sub(size, magnitude % size);
		};
		x = offset(x, iw);
		y = offset(y, ih);
		civ3::method_at(c, depth, civ3_surface_tile, screen, {image, u(x), u(y), u(a.left), u(a.top), u(aw), u(ah)});
	} else {
		const uint32_t color = w.unknown_160();
		civ3::method_at(c, depth, civ3_surface_fill, screen, {u(a.left), u(a.top), u(aw), u(y), color});
		civ3::method_at(c, depth, civ3_surface_fill, screen, {u(a.left), u(add(a.top, y)), u(x), u(ih), color});
		civ3::method_at(c, depth, civ3_surface_fill, screen,
		                {u(add(add(a.left, x), iw)), u(add(a.top, y)), u(sub(sub(aw, x), iw)), u(ih), color});
		civ3::method_at(c, depth, civ3_surface_fill, screen,
		                {u(a.left), u(add(add(a.top, y), ih)), u(aw), u(sub(sub(a.bottom, y), ih)), color});
		const uint32_t j1 = jgl_of(c, image);
		const int32_t h = j1 ? s(civ3::virtual_at(c, depth, j1, 0xdc)) : 0;
		const uint32_t j2 = jgl_of(c, image);
		const int32_t wd = j2 ? s(civ3::virtual_at(c, depth, j2, 0xd8)) : 0;
		civ3::method_at(c, depth, civ3_surface_copy_area, image,
		                {screen, 0, 0, u(add(a.left, x)), u(add(a.top, y)), u(wd), u(h)});
	}
	civ3::method_at(c, depth, civ3_surface_set_clip, screen, {saved_clip});
	return c.eax;
}

// The window's slot 0x140 (rect, which): a shown framed window's frame
// surfaces copied into the screen around it, within `rect` (then all four
// of them) or the screen's clip; a child drawn over its parent (flag 0x20)
// within its parent's area, or outer rectangle (flag 0x8000), on the
// screen. The original would draw into the surface at ui_defaults+0x14
// instead where one is set, which nothing sets.
CIV3_THISCALL(window_draw_frame_to_screen, 2) {
	const Window w(c, c.ecx);
	constexpr uint32_t depth = 0x28;
	if (!(w.flags() & 0x11)) return c.eax;
	if (!civ3::call_method(c, civ3_window_shown, w.addr)) return c.eax;
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::virtual_at(c, depth, jgl, 0x9c, {1, 1, 1});
	const uint32_t px = c.esp - 0x14, py = c.esp - 0x18;
	rc::wr32(c.mem, px, 0);
	rc::wr32(c.mem, py, 0);
	civ3::method_at(c, depth, civ3_window_origin_to_screen, w.addr, {px, py});
	const UiRect r(c, c.esp - 0x10);
	const uint32_t rect = A(0);
	int32_t which = s(A(1));
	const uint32_t screen = civ3::globals::window_screen_surface;
	if (const Window parent(c, w.parent()); parent && (w.flags() & 0x20)) {
		if (w.flags() & 0x8000) {
			write(r, {0, 0, sub(parent.right(), parent.left()), sub(parent.bottom(), parent.top())});
			civ3::method_at(c, depth, civ3_window_invalidate_child, parent.addr, {r.addr});
		} else {
			write(r, {0, 0, sub(parent.area_right(), parent.area_left()), sub(parent.area_bottom(), parent.area_top())});
			civ3::method_at(c, depth, civ3_window_invalidate, parent.addr, {r.addr});
		}
		if (rect) {
			const platform::Rect cut = read(r).intersect(read(UiRect(c, rect)));
			write(r, cut);
			if (cut.empty()) return c.eax;
			which = -1;
		}
	} else if (rect) {
		write(r, read(UiRect(c, rect)));
		which = -1;
	} else if (const uint32_t j = jgl_of(c, screen)) {
		civ3::virtual_at(c, depth, j, 0xd0, {r.addr});
	} else {
		// Without the screen's jgl surface the original leaves the
		// rectangle unset, and the clip and the copies then do nothing.
		write(r, {});
	}
	civ3::method_at(c, depth, civ3_surface_set_clip, screen, {r.addr});
	const int32_t top = frame_top(w);
	const uint32_t x = rc::rd32(c.mem, px), y = rc::rd32(c.mem, py);
	if (const uint32_t f = w.frame_surfaces()[0]; f && part(which, 0))
		civ3::method_at(c, depth, civ3_surface_copy_at, f, {screen, x, y});
	if (const uint32_t f = w.frame_surfaces()[3]; f && part(which, 2))
		civ3::method_at(c, depth, civ3_surface_copy_at, f,
		                {screen, x, u(sub(sub(w.bottom(), w.top()), frame_bottom(w))) + y});
	if (const uint32_t f = w.frame_surfaces()[2]; f && part(which, 3))
		civ3::method_at(c, depth, civ3_surface_copy_at, f, {screen, x, y + u(top)});
	if (const uint32_t f = w.frame_surfaces()[1]; f && part(which, 1))
		civ3::method_at(c, depth, civ3_surface_copy_at, f,
		                {screen, u(sub(sub(w.right(), w.left()), w.frame_top())) + x, y + u(top)});
	if (const uint32_t j = jgl_of(c, screen)) civ3::virtual_at(c, depth, j, 0xc4);
	return c.eax;
}

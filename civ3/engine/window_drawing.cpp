// The window's drawing: its frame's four surfaces made at its size and drawn
// (bevelled edges, a background and the title), its background drawn into
// the screen, and its frame's surfaces copied into the screen around it.
#include "civ3/guest/bytes.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/window_drawing.h"
#include "civ3/ui/controls.h"
#include "platform/rect.h"

#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/surface_tiles.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/window_graphics.h"

#include <algorithm>

namespace civ3::engine {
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

CIV3_GLOBAL(frame_palette, window_palette, gaddr<Palette>);
CIV3_GLOBAL(frame_colour_key, color_key, uint32_t);

WindowSurface surface_bounds(rc::Cpu&, Surface surface) {
	return surface.jgl_surface()->as<WindowSurface>();
}

} // namespace

// The window's slot 0x134: a framed window's four frame surfaces made again
// at its outer size (the top's and bottom's its width by the frame's
// heights, at least 1, the sides' the border's width by what is between),
// each in the default palette and cleared to the colour key, then drawn
// (slot 0x138 with -1).
void window_draw_frame(rc::Cpu& c, Window w) {
	direct<debug_trace>(c);
	if (!(w.style() & Window::child)) return;
	const int32_t top = std::max(frame_top(w), 1), bottom = std::max(frame_bottom(w), 1);
	auto make = [&](Surface address, int32_t width, int32_t height) {
		const Surface surface = address;
		direct<surface_init>(c, surface, u(width), u(height), 0, 1, 0, 0);
		direct<surface_set_palette>(c, surface, *frame_palette(c));
		direct<surface_clear>(c, surface, frame_colour_key(c));
	};
	make(*w.frame_surfaces()[0], sub(w.right(), w.left()), top);
	if (w.frame_bottom()) make(*w.frame_surfaces()[3], sub(w.right(), w.left()), bottom);
	if (w.frame_top()) {
		const int32_t side = sub(sub(sub(w.bottom(), w.top()), bottom), top);
		make(*w.frame_surfaces()[2], w.frame_top(), side);
		make(*w.frame_surfaces()[1], w.frame_top(), side);
	}
	w.draw_frame_surfaces(c, -1);
}

// The window's slot 0x138 (which: -1 for all, or 0 top, 1 right, 2 bottom,
// 3 left): a framed window of a title or of flag 1 draws each of its frame
// surfaces as the part of its outer rectangle that the surface covers: the
// background sprite tiled, or the background colour; the outer bevel
// (light over dark) and the inner one around the client area, `margin`
// lines each; on the top the title, within the border, in the title's
// style and font, left, right or centred; each then given to slot 0x11c.
// The surfaces' clips are fetched into a local nothing reads.
void window_draw_frame_parts(rc::Cpu& c, Window w, int32_t which) {
	constexpr uint32_t depth = 0x58;
	if (!(w.style() & Window::child) || !(w.flags() & 0x11)) return;
	const int32_t top = frame_top(w), bottom = frame_bottom(w);
	const int32_t width = sub(w.right(), w.left()), height = sub(w.bottom(), w.top());
	const int32_t inner_left = sub(w.frame_top(), 1), inner_top = sub(top, 1);
	const int32_t inner_right = add(add(sub(w.area_right(), w.area_left()), 2), inner_left);
	const int32_t inner_bottom = add(add(sub(sub(height, bottom), top), 2), inner_top);

	civ3::storage_t<UiRect> unread_clip_storage{};
	civ3::storage_t<UiRect> r_storage{};
	const UiRect r = civ3::local_view<UiRect>(r_storage), unread_clip = civ3::local_view<UiRect>(unread_clip_storage);
	auto fetch_clip = [&](Surface f) {
		if (const WindowSurface jgl = surface_bounds(c, f)) jgl.get_bounds_at(c, depth, unread_clip);
	};
	auto end = [&](Surface f) {
		if (const JglSurface jgl = drawing_surface(c, f)) jgl.reset_clip_at(c, depth);
	};
	auto background = [&](Surface f, int32_t x, int32_t y) {
		if (const Sprite sprite = *w.background_sprite())
			direct_at<surface_tile>(c, depth, f, sprite.as<Surface>(), u(x), u(y), 0, 0, u(width), u(height));
		else direct_at<surface_clear>(c, depth, f, w.background_color());
	};
	// The bevels: `margin` rectangles from the outer one inwards in light
	// over dark, then from the inner one outwards in dark over light.
	auto bevels = [&](Surface f, int32_t dx, int32_t dy) {
		platform::Rect b{dx, dy, add(width, dx), add(height, dy)};
		for (int32_t i = 0; i < w.frame_margin(); ++i) {
			write(r, b);
			direct_at<surface_draw_frame_rect>(c, depth, f, r.as<Clip>(), w.frame_light(), w.frame_dark());
			b = {add(b.left, 1), add(b.top, 1), sub(b.right, 1), sub(b.bottom, 1)};
		}
		write(r, b);
		b = {add(inner_left, dx), add(inner_top, dy), add(inner_right, dx), add(inner_bottom, dy)};
		write(r, b);
		for (int32_t i = 0; i < w.frame_margin(); ++i) {
			direct_at<surface_draw_frame_rect>(c, depth, f, r.as<Clip>(), w.frame_dark(), w.frame_light());
			b = {sub(b.left, 1), sub(b.top, 1), add(b.right, 1), add(b.bottom, 1)};
			write(r, b);
		}
	};
	if (const Surface f{c, w.frame_surfaces()[0]}; f && part(which, 0)) {
		fetch_clip(f);
		background(f, 0, 0);
		bevels(f, 0, 0);
		if (w.title().get()) {
			if (const WindowSurface jgl = surface_bounds(c, f)) jgl.get_bounds_at(c, depth, r);
			const int32_t m = w.frame_margin();
			write(r, {add(r.left(), m), add(r.top(), m), sub(r.right(), m), sub(r.bottom(), m)});
			direct_at<surface_set_style0>(c, depth, f, u(w.title_colors()[0]), u(w.title_colors()[1]),
			                             u(w.title_colors()[2]), u(w.title_colors()[3]));
			const DrawingFont no_font(c, 0);
			direct_at<surface_set_font>(c, depth, f, DrawingFont(c, w.title_font()), no_font, no_font, no_font);
			const Clip clip = r.as<Clip>();
			direct_at<surface_set_clip>(c, depth, f, clip);
			r.left() = add(r.left(), w.title_indent());
			if (const Bytes title(w.title()); title) {
				const int32_t length = static_cast<int32_t>(title.str().size());
				const gaddr<const char> text = title.ptr<const char>();
				if (w.flags() & 0x10000) direct_at<surface_draw_text_left_in_rect>(c, depth, f, text, clip, length);
				else if (w.flags() & 0x40000) direct_at<surface_draw_text_right_in_rect>(c, depth, f, text, clip, length);
				else direct_at<surface_draw_text_in_rect>(c, depth, f, text, clip, length);
			}
		}
		end(f);
		w.present_frame_part_at(c, depth, f, 0);
	}
	if (const Surface f{c, w.frame_surfaces()[3]}; f && part(which, 2)) {
		fetch_clip(f);
		background(f, 0, sub(height, bottom));
		bevels(f, 0, sub(bottom, height));
		end(f);
		w.present_frame_part_at(c, depth, f, 2);
	}
	if (const Surface f{c, w.frame_surfaces()[2]}; f && part(which, 3)) {
		fetch_clip(f);
		end(f);
		background(f, 0, top);
		bevels(f, 0, sub(0, top));
		end(f);
		w.present_frame_part_at(c, depth, f, 3);
	}
	if (const Surface f{c, w.frame_surfaces()[1]}; f && part(which, 1)) {
		fetch_clip(f);
		background(f, sub(width, w.frame_top()), top);
		bevels(f, add(sub(w.left(), w.right()), w.frame_top()), sub(0, top));
		end(f);
		w.present_frame_part_at(c, depth, f, 1);
	}
}

// The window's slot 0x13c: its client area drawn into the screen, within
// `rect` where one is given: the background colour, or the background
// surface (+0x19c) tiled from its centred place or, with +0x1a0, centred
// with the colour around it. The original's fills around a centred surface
// take its place as their sizes, which is right only at the screen's
// corner; the rewrite keeps them.
void window_draw_background(rc::Cpu& c, Window w, UiRect rect) {
	constexpr uint32_t depth = 0x48;
	const Surface screen = screen_surface(c), image = *w.client_background_surface();

	civ3::storage_t<UiRect> saved_clip_storage{};
	civ3::storage_t<UiRect> cut_storage{};
	civ3::storage_t<UiRect> area_storage{};
	const UiRect area = civ3::local_view<UiRect>(area_storage), cut = civ3::local_view<UiRect>(cut_storage), saved_clip = civ3::local_view<UiRect>(saved_clip_storage);
	const platform::Rect a{add(w.area_left(), w.left()), add(w.area_top(), w.top()), add(w.area_right(), w.left()),
	                       add(w.area_bottom(), w.top())};
	write(area, a);
	if (!image) {
		if (rect) write(area, a.intersect(read(rect)));
		direct_at<surface_fill_rect>(c, depth, screen, area.as<Clip>(), w.client_background_color());
		return;
	}
	if (const WindowSurface jgl = surface_bounds(c, screen)) jgl.get_clip_at(c, depth, saved_clip);
	if (rect) {
		write(cut, a.intersect(read(rect)));
		direct_at<surface_set_clip>(c, depth, screen, cut.as<Clip>());
	} else {
		direct_at<surface_set_clip>(c, depth, screen, area.as<Clip>());
	}
	const WindowSurface iw_surface = surface_bounds(c, image);
	const int32_t iw = iw_surface ? s(iw_surface.width_at(c, depth)) : 0;
	const WindowSurface ih_surface = surface_bounds(c, image);
	const int32_t ih = ih_surface ? s(ih_surface.height_at(c, depth)) : 0;
	const int32_t aw = sub(a.right, a.left), ah = sub(a.bottom, a.top);
	auto half = [](int32_t v) { return v / 2; };
	int32_t x = add(half(sub(aw, iw)), a.left);
	int32_t y = add(half(sub(ah, ih)), a.top);
	if (!w.center_client_background()) {
		// The tiling's offset, so that a tile lies at the centred place.
		auto offset = [&](int32_t at, int32_t size) {
			if (at <= 0) return sub(0, at);
			const int32_t magnitude = at < 0 ? sub(0, at) : at;
			if (size == 0 || (magnitude == INT32_MIN && size == -1)) civ3::divide_error(c, "window_draw_background");
			return sub(size, magnitude % size);
		};
		x = offset(x, iw);
		y = offset(y, ih);
		direct_at<surface_tile>(c, depth, screen, image, u(x), u(y), u(a.left), u(a.top), u(aw), u(ah));
	} else {
		const uint32_t color = w.client_background_color();
		direct_at<surface_fill>(c, depth, screen, u(a.left), u(a.top), u(aw), u(y), color);
		direct_at<surface_fill>(c, depth, screen, u(a.left), u(add(a.top, y)), u(x), u(ih), color);
		direct_at<surface_fill>(c, depth, screen, u(add(add(a.left, x), iw)), u(add(a.top, y)), u(sub(sub(aw, x), iw)), u(ih), color);
		direct_at<surface_fill>(c, depth, screen, u(a.left), u(add(add(a.top, y), ih)), u(aw), u(sub(sub(a.bottom, y), ih)), color);
		const WindowSurface h_surface = surface_bounds(c, image);
		const int32_t h = h_surface ? s(h_surface.height_at(c, depth)) : 0;
		const WindowSurface w_surface = surface_bounds(c, image);
		const int32_t wd = w_surface ? s(w_surface.width_at(c, depth)) : 0;
		direct_at<surface_copy_area>(c, depth, image, screen, 0, 0, u(add(a.left, x)), u(add(a.top, y)), u(wd), u(h));
	}
	direct_at<surface_set_clip>(c, depth, screen, saved_clip.as<Clip>());
}

// The window's slot 0x140 (rect, which): a shown framed window's frame
// surfaces copied into the screen around it, within `rect` (then all four
// of them) or the screen's clip; a child drawn over its parent (flag 0x20)
// within its parent's area, or outer rectangle (flag 0x8000), on the
// screen. The original would draw into the surface at ui_defaults+0x14
// instead where one is set, which nothing sets.
void window_draw_frame_to_screen(rc::Cpu& c, Window w, UiRect rect, int32_t which) {
	constexpr uint32_t depth = 0x28;
	if (!(w.flags() & 0x11)) return;
	if (!civ3::direct<civ3::engine::window_shown>(c, w)) return;
	if (const Ptr<JglObject> jgl = jgl_object_ptr(c)) jgl->set_sprite_scale_at(c, depth, 1, 1, 1);

	civ3::storage_t<int32_t> py_storage{};
	civ3::storage_t<int32_t> px_storage{};
	Local<int32_t> px = civ3::local_view<int32_t>(px_storage), py = civ3::local_view<int32_t>(py_storage);
	px = 0;
	py = 0;
	direct_at<window_origin_to_screen>(c, depth, w, px.ptr(), py.ptr());
	civ3::storage_t<UiRect> r_storage{};
	const UiRect r = civ3::local_view<UiRect>(r_storage);
	const Surface screen = screen_surface(c);
	if (const Window parent = w.parent()->as<Window>(); parent && (w.flags() & 0x20)) {
		if (w.flags() & 0x8000) {
			write(r, {0, 0, sub(parent.right(), parent.left()), sub(parent.bottom(), parent.top())});
			civ3::direct_at<civ3::engine::window_invalidate_child>(c, depth, parent,
				r);
		} else {
			write(r, {0, 0, sub(parent.area_right(), parent.area_left()), sub(parent.area_bottom(), parent.area_top())});
			civ3::direct_at<civ3::engine::window_invalidate>(c, depth, parent,
				r);
		}
		if (rect) {
			const platform::Rect cut = read(r).intersect(read(rect));
			write(r, cut);
			if (cut.empty()) return;
			which = -1;
		}
	} else if (rect) {
		write(r, read(rect));
		which = -1;
	} else if (const WindowSurface jgl = surface_bounds(c, screen)) {
		jgl.get_bounds_at(c, depth, r);
	} else {
		// Without the screen's jgl surface the original leaves the
		// rectangle unset, and the clip and the copies then do nothing.
		write(r, {});
	}
	direct_at<surface_set_clip>(c, depth, screen, r.as<Clip>());
	const int32_t top = frame_top(w);
	const uint32_t x = u(px), y = u(py);
	if (const Surface f{c, w.frame_surfaces()[0]}; f && part(which, 0))
		direct_at<surface_copy_at>(c, depth, f, screen, x, y);
	if (const Surface f{c, w.frame_surfaces()[3]}; f && part(which, 2))
		direct_at<surface_copy_at>(c, depth, f, screen, x, u(sub(sub(w.bottom(), w.top()), frame_bottom(w))) + y);
	if (const Surface f{c, w.frame_surfaces()[2]}; f && part(which, 3))
		direct_at<surface_copy_at>(c, depth, f, screen, x, y + u(top));
	if (const Surface f{c, w.frame_surfaces()[1]}; f && part(which, 1))
		direct_at<surface_copy_at>(c, depth, f, screen, u(sub(sub(w.right(), w.left()), w.frame_top())) + x, y + u(top));
	if (const JglSurface jgl = drawing_surface(c, screen)) jgl.reset_clip_at(c, depth);
}

} // namespace civ3::engine

CIV3_ADAPTER(window_draw_frame, civ3::engine::window_draw_frame);
CIV3_ADAPTER(window_draw_frame_parts, civ3::engine::window_draw_frame_parts);
CIV3_ADAPTER(window_draw_background, civ3::engine::window_draw_background);
CIV3_ADAPTER(window_draw_frame_to_screen, civ3::engine::window_draw_frame_to_screen);

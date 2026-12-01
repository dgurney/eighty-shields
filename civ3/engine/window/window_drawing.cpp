// The window's drawing: its frame's four surfaces made at its size and drawn
// (bevelled edges, a background and the title), its background drawn into
// the screen, and its frame's surfaces copied into the screen around it.
#include "civ3/engine/state.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/ui/controls.h"
#include "platform/log.h"
#include "platform/rect.h"

#include "civ3/engine/text.h"
#include "civ3/engine/window_graphics.h"

#include <algorithm>
#include <cstring>

namespace civ3::engine {
namespace {

using civ3::Surface;
using civ3::UiRect;
using civ3::Window;

platform::Rect read(UiRect* r) { return {r->left, r->top, r->right, r->bottom}; }
void write(UiRect* r, const platform::Rect& v) {
	r->left = v.left;
	r->top = v.top;
	r->right = v.right;
	r->bottom = v.bottom;
}

constexpr uint32_t titled = 0x10, untitled = 0x400000;
int32_t frame_top(Window* w) { return (w->flags & titled) && !(w->flags & untitled) ? w->frame_width : w->frame_top; }
int32_t frame_bottom(Window* w) { return w->frame_bottom == -1 ? w->frame_top : w->frame_bottom; }
bool part(int32_t which, int32_t n) { return which == -1 || which == n; }

WindowSurface* surface_bounds(Surface* surface) {
	return static_cast<WindowSurface*>(surface->jgl_surface);
}

} // namespace

} // namespace civ3::engine

// The window's slot 0x134: a framed window's four frame surfaces made again
// at its outer size (the top's and bottom's its width by the frame's
// heights, at least 1, the sides' the border's width by what is between),
// each in the default palette and cleared to the colour key, then drawn
// (slot 0x138 with -1).
void civ3::Window::draw_frame() {
	Window* w = this;
	engine::debug_trace();
	if (!(w->style & Window::child)) return;
	const int32_t top = std::max(engine::frame_top(w), 1), bottom = std::max(engine::frame_bottom(w), 1);
	auto make = [&](Surface* address, int32_t width, int32_t height) {
		Surface* surface = address;
		surface->Surface::init(static_cast<uint32_t>(width), static_cast<uint32_t>(height), 0, 1, 0, 0);
		surface->Surface::set_palette(engine::window_palette());
		surface->Surface::clear(color_key());
	};
	make(w->frame_surfaces[0], w->right - w->left, top);
	if (w->frame_bottom) make(w->frame_surfaces[3], w->right - w->left, bottom);
	if (w->frame_top) {
		const int32_t side = w->bottom - w->top - bottom - top;
		make(w->frame_surfaces[2], w->frame_top, side);
		make(w->frame_surfaces[1], w->frame_top, side);
	}
	w->draw_frame_surfaces(-1);
}

// The window's slot 0x138 (which: -1 for all, or 0 top, 1 right, 2 bottom,
// 3 left): a framed window of a title or of flag 1 draws each of its frame
// surfaces as the part of its outer rectangle that the surface covers: the
// background sprite tiled, or the background colour; the outer bevel
// (light over dark) and the inner one around the client area, `margin`
// lines each; on the top the title, within the border, in the title's
// style and font, left, right or centred; each then given to slot 0x11c.
// The surfaces' clips are fetched into a local nothing reads.
void civ3::Window::draw_frame_surfaces(int32_t which) {
	Window* w = this;
	if (!(w->style & Window::child) || !(w->flags & 0x11)) return;
	const int32_t top = engine::frame_top(w), bottom = engine::frame_bottom(w);
	const int32_t width = w->right - w->left, height = w->bottom - w->top;
	const int32_t inner_left = w->frame_top - 1, inner_top = top - 1;
	const int32_t inner_right = w->area_right - w->area_left + 2 + inner_left;
	const int32_t inner_bottom = height - bottom - top + 2 + inner_top;

	UiRect unread_clip_storage{};
	UiRect r_storage{};
	UiRect* r = &r_storage, *unread_clip = &unread_clip_storage;
	auto fetch_clip = [&](Surface* f) {
		if (engine::WindowSurface* jgl = engine::surface_bounds(f)) jgl->get_bounds(unread_clip);
	};
	auto end = [&](Surface* f) {
		if (JglSurface* jgl = drawing_surface(f)) jgl->reset_clip();
	};
	// No window has a background sprite: each takes the windows' defaults'
	// one, which nothing sets. The original gives one to the surface tiler,
	// which would read the sprite as a surface; the port stops there.
	auto background = [&](Surface* f, int32_t, int32_t) {
		if (w->background_sprite) platform::fatal("a window's background sprite given to the surface tiler");
		f->Surface::clear(w->background_color);
	};
	// The bevels: `margin` rectangles from the outer one inwards in light
	// over dark, then from the inner one outwards in dark over light.
	auto bevels = [&](Surface* f, int32_t dx, int32_t dy) {
		platform::Rect b{dx, dy, width + dx, height + dy};
		for (int32_t i = 0; i < w->frame_margin; ++i) {
			engine::write(r, b);
			f->Surface::draw_frame_rect(static_cast<Clip*>(r), w->frame_light, w->frame_dark);
			b = {b.left + 1, b.top + 1, b.right - 1, b.bottom - 1};
		}
		engine::write(r, b);
		b = {inner_left + dx, inner_top + dy, inner_right + dx, inner_bottom + dy};
		engine::write(r, b);
		for (int32_t i = 0; i < w->frame_margin; ++i) {
			f->Surface::draw_frame_rect(static_cast<Clip*>(r), w->frame_dark, w->frame_light);
			b = {b.left - 1, b.top - 1, b.right + 1, b.bottom + 1};
			engine::write(r, b);
		}
	};
	if (Surface* f{w->frame_surfaces[0]}; f && engine::part(which, 0)) {
		fetch_clip(f);
		background(f, 0, 0);
		bevels(f, 0, 0);
		if (w->title) {
			if (engine::WindowSurface* jgl = engine::surface_bounds(f)) jgl->get_bounds(r);
			const int32_t m = w->frame_margin;
			engine::write(r, {r->left + m, r->top + m, r->right - m, r->bottom - m});
			f->Surface::set_style0(static_cast<uint32_t>(w->title_colors[0]), static_cast<uint32_t>(w->title_colors[1]), static_cast<uint32_t>(w->title_colors[2]), static_cast<uint32_t>(w->title_colors[3]));
			DrawingFont* no_font(0);
			f->Surface::set_font(static_cast<DrawingFont*>(w->title_font), no_font, no_font, no_font);
			Clip* clip = static_cast<Clip*>(r);
			f->Surface::set_clip(clip);
			r->left = r->left + w->title_indent;
			if (const char* const text = w->title; text) {
				const auto length = static_cast<int32_t>(std::strlen(text));
				if (w->flags & 0x10000) f->Surface::draw_text_left_in_rect(text, clip, length);
				else if (w->flags & 0x40000) f->Surface::draw_text_right_in_rect(text, clip, length);
				else f->Surface::draw_text_in_rect(text, clip, length);
			}
		}
		end(f);
		w->present_frame_part(f, 0);
	}
	if (Surface* f{w->frame_surfaces[3]}; f && engine::part(which, 2)) {
		fetch_clip(f);
		background(f, 0, height - bottom);
		bevels(f, 0, bottom - height);
		end(f);
		w->present_frame_part(f, 2);
	}
	if (Surface* f{w->frame_surfaces[2]}; f && engine::part(which, 3)) {
		fetch_clip(f);
		end(f);
		background(f, 0, top);
		bevels(f, 0, 0 - top);
		end(f);
		w->present_frame_part(f, 3);
	}
	if (Surface* f{w->frame_surfaces[1]}; f && engine::part(which, 1)) {
		fetch_clip(f);
		background(f, width - w->frame_top, top);
		bevels(f, w->left - w->right + w->frame_top, 0 - top);
		end(f);
		w->present_frame_part(f, 1);
	}
}

// The window's slot 0x13c: its client area drawn into the screen, within
// `rect` where one is given: the background colour, or the background
// surface (+0x19c) tiled from its centred place or, with +0x1a0, centred
// with the colour around it. The original's fills around a centred surface
// take its place as their sizes, which is right only at the screen's
// corner; the rewrite keeps them.
void civ3::Window::paint_surface(UiRect* rect) {
	Window* w = this;
	Surface* screen = &engine::screen_surface(), *image = w->client_background_surface;

	UiRect saved_clip_storage{};
	UiRect cut_storage{};
	UiRect area_storage{};
	UiRect* area = &area_storage, *cut = &cut_storage, *saved_clip = &saved_clip_storage;
	const platform::Rect a{w->area_left + w->left, w->area_top + w->top, w->area_right + w->left,
	                       w->area_bottom + w->top};
	engine::write(area, a);
	if (!image) {
		if (rect) engine::write(area, a.intersect(engine::read(rect)));
		screen->Surface::fill_rect(static_cast<Clip*>(area), w->client_background_color);
		return;
	}
	if (engine::WindowSurface* jgl = engine::surface_bounds(screen)) jgl->get_clip(saved_clip);
	if (rect) {
		engine::write(cut, a.intersect(engine::read(rect)));
		screen->Surface::set_clip(static_cast<Clip*>(cut));
	} else {
		screen->Surface::set_clip(static_cast<Clip*>(area));
	}
	engine::WindowSurface* iw_surface = engine::surface_bounds(image);
	const int32_t iw = iw_surface ? static_cast<int32_t>(iw_surface->get_width()) : 0;
	engine::WindowSurface* ih_surface = engine::surface_bounds(image);
	const int32_t ih = ih_surface ? static_cast<int32_t>(ih_surface->get_height()) : 0;
	const int32_t aw = a.right - a.left, ah = a.bottom - a.top;
	auto half = [](int32_t v) { return v / 2; };
	int32_t x = half(aw - iw) + a.left;
	int32_t y = half(ah - ih) + a.top;
	if (!w->center_client_background) {
		// The tiling's offset, so that a tile lies at the centred place.
		auto offset = [&](int32_t at, int32_t size) {
			if (at <= 0) return 0 - at;
			const int32_t magnitude = at < 0 ? 0 - at : at;
			if (size == 0 || (magnitude == INT32_MIN && size == -1)) civ3::divide_error("Window::paint_surface");
			return size - magnitude % size;
		};
		x = offset(x, iw);
		y = offset(y, ih);
		screen->Surface::tile(image, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(a.left), static_cast<uint32_t>(a.top), static_cast<uint32_t>(aw), static_cast<uint32_t>(ah));
	} else {
		const uint32_t color = w->client_background_color;
		screen->Surface::fill(static_cast<uint32_t>(a.left), static_cast<uint32_t>(a.top), static_cast<uint32_t>(aw), static_cast<uint32_t>(y), color);
		screen->Surface::fill(static_cast<uint32_t>(a.left), static_cast<uint32_t>(a.top + y), static_cast<uint32_t>(x), static_cast<uint32_t>(ih), color);
		screen->Surface::fill(static_cast<uint32_t>(a.left + x + iw), static_cast<uint32_t>(a.top + y), static_cast<uint32_t>(aw - x - iw), static_cast<uint32_t>(ih), color);
		screen->Surface::fill(static_cast<uint32_t>(a.left), static_cast<uint32_t>(a.top + y + ih), static_cast<uint32_t>(aw), static_cast<uint32_t>(a.bottom - y - ih), color);
		engine::WindowSurface* h_surface = engine::surface_bounds(image);
		const int32_t h = h_surface ? static_cast<int32_t>(h_surface->get_height()) : 0;
		engine::WindowSurface* w_surface = engine::surface_bounds(image);
		const int32_t wd = w_surface ? static_cast<int32_t>(w_surface->get_width()) : 0;
		image->Surface::copy_area(screen, 0, 0, static_cast<uint32_t>(a.left + x), static_cast<uint32_t>(a.top + y), static_cast<uint32_t>(wd), static_cast<uint32_t>(h));
	}
	screen->Surface::set_clip(static_cast<Clip*>(saved_clip));
}

// The window's slot 0x140 (rect, which): a shown framed window's frame
// surfaces copied into the screen around it, within `rect` (then all four
// of them) or the screen's clip; a child drawn over its parent (flag 0x20)
// within its parent's area, or outer rectangle (flag 0x8000), on the
// screen. The original would draw into the surface at ui_defaults+0x14
// instead where one is set, which nothing sets.
void civ3::Window::paint_frame(UiRect* rect, int32_t which) {
	Window* w = this;
	if (!(w->flags & 0x11)) return;
	if (!w->Window::shown()) return;
	if (JglObject*& jgl = the_jgl()) jgl->set_sprite_scale(1, 1, 1);

	int32_t py_storage{};
	int32_t px_storage{};
	int32_t& px = px_storage, &py = py_storage;
	px = 0;
	py = 0;
	w->Window::origin_to_screen(&px, &py);
	UiRect r_storage{};
	UiRect* r = &r_storage;
	Surface* screen = &engine::screen_surface();
	if (Window* parent = static_cast<Window*>(w->parent); parent && (w->flags & 0x20)) {
		if (w->flags & 0x8000) {
			engine::write(r, {0, 0, parent->right - parent->left, parent->bottom - parent->top});
			parent->Window::invalidate_child(r);
		} else {
			engine::write(r, {0, 0, parent->area_right - parent->area_left, parent->area_bottom - parent->area_top});
			parent->Window::invalidate(r);
		}
		if (rect) {
			const platform::Rect cut = engine::read(r).intersect(engine::read(rect));
			engine::write(r, cut);
			if (cut.empty()) return;
			which = -1;
		}
	} else if (rect) {
		engine::write(r, engine::read(rect));
		which = -1;
	} else if (engine::WindowSurface* jgl = engine::surface_bounds(screen)) {
		jgl->get_bounds(r);
	} else {
		// Without the screen's jgl surface the original leaves the
		// rectangle unset, and the clip and the copies then do nothing.
		engine::write(r, {});
	}
	screen->Surface::set_clip(static_cast<Clip*>(r));
	const int32_t top = engine::frame_top(w);
	const uint32_t x = static_cast<uint32_t>(px), y = static_cast<uint32_t>(py);
	if (Surface* f{w->frame_surfaces[0]}; f && engine::part(which, 0))
		f->Surface::copy_at(screen, x, y);
	if (Surface* f{w->frame_surfaces[3]}; f && engine::part(which, 2))
		f->Surface::copy_at(screen, x, static_cast<uint32_t>(w->bottom - w->top - engine::frame_bottom(w)) + y);
	if (Surface* f{w->frame_surfaces[2]}; f && engine::part(which, 3))
		f->Surface::copy_at(screen, x, y + static_cast<uint32_t>(top));
	if (Surface* f{w->frame_surfaces[1]}; f && engine::part(which, 1))
		f->Surface::copy_at(screen, static_cast<uint32_t>(w->right - w->left - w->frame_top) + x, y + static_cast<uint32_t>(top));
	if (JglSurface* jgl = drawing_surface(screen)) jgl->reset_clip();
}


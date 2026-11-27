#include "civ3/engine/native/form.h"
// The form's drawing: a rectangle of it shown, its surface made again at a
// new size, its frame's four surfaces drawn from its sprites, and its
// surface copied into the screen as the drawing order reaches it.
#include "civ3/guest/frame.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/ui/controls.h"
#include "platform/rect.h"

#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/surface_tiles.h"
#include "civ3/engine/native/window_drawing.h"
#include "civ3/engine/native/window_layout.h"
#include "civ3/engine/native/window_redraw.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/guest/code.h"
#include "civ3/ui/scroll_bar.h"

namespace civ3::engine {
namespace {

using civ3::Form;
using civ3::Sprite;
using civ3::Surface;
using civ3::UiRect;
using civ3::Window;

uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }
int32_t s(uint32_t v) { return static_cast<int32_t>(v); }

platform::Rect read(UiRect r) { return {r.left(), r.top(), r.right(), r.bottom()}; }
void write(UiRect r, const platform::Rect& v) {
	r.left() = v.left;
	r.top() = v.top;
	r.right() = v.right;
	r.bottom() = v.bottom;
}

CIV3_GLOBAL(form_palette, window_palette, gaddr<Palette>);

int32_t width(rc::Cpu& c, Surface surface) {
	const JglSurface drawing = drawing_surface(c, surface);
	return drawing ? s(drawing.width(c)) : 0;
}
int32_t height(rc::Cpu& c, Surface surface) {
	const JglSurface drawing = drawing_surface(c, surface);
	return drawing ? s(drawing.height(c)) : 0;
}

UiRect clip(rc::Cpu& c, Surface surface) {
	const WindowSurface drawing = surface.jgl_surface()->as<WindowSurface>();
	return drawing ? drawing.bounds(c) : UiRect(c, 0);
}

void lock_screen(rc::Cpu& c, uint32_t depth = 0) {
	if (const Ptr<JglObject> drawing = jgl_object_ptr(c)) drawing->set_sprite_scale_at(c, depth, 1, 1, 1);
}

// The frame's height above its client area: the title's for a window of a
// title (flag 0x10, unless 0x400000), else the border's; and below it, the
// bottom border's unless it is -1.
constexpr uint32_t titled = 0x10, untitled = 0x400000;
int32_t frame_top(Window w) { return (w.flags() & titled) && !(w.flags() & untitled) ? w.frame_width() : w.frame_top(); }
int32_t frame_bottom(Window w) { return w.frame_bottom() == -1 ? w.frame_top() : w.frame_bottom(); }

// The form's frame sprites (Form::frame_sprites) by their index.
enum FrameSprite : uint32_t {
	title_left = 0, bottom_left = 1, title_right = 2, bottom_right = 3, left_edge = 4, right_edge = 5,
	bottom_edge = 6, title_edge = 7, top_left = 8, top_right = 9, top_edge = 10,
};

void draw(rc::Cpu& c, Sprite sprite, Surface surface, int32_t x, int32_t y) {
	direct<sprite_draw>(c, sprite, surface, u(x), u(y), Palette(c, 0));
}
void tile(rc::Cpu& c, Surface surface, Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
	direct<surface_tile_sprite>(c, surface, sprite, 0, 0, u(x), u(y), u(w), u(h));
}
void clear(rc::Cpu& c, Surface surface) {
	const WindowSurface drawing = surface.jgl_surface()->as<WindowSurface>();
	direct<surface_clear>(c, surface, drawing ? drawing.clear_colour(c) : 0xff);
}
bool part(int32_t which, int32_t n) { return which == -1 || which == n; }

} // namespace

// A rectangle of a shown form (none: all of it), cut to its surface's clip,
// given to jgl (slot 0x30) at its place on the screen. A shown form has
// its surface (window_create fails without it), whose clip the original
// passes to IntersectRect unchecked.
void form_blit_rect(rc::Cpu& c, Form form, UiRect rectangle) {
	if (!direct<window_shown>(c, form.window())) return;
	if (!rectangle) {
		direct<window_blit>(c, form);
		return;
	}

	civ3::storage_t<UiRect> r_storage{};
	const UiRect r = civ3::local_view<UiRect>(r_storage);
	const WindowSurface drawing = form.surface().jgl_surface()->as<WindowSurface>();
	if (!drawing) return;
	const platform::Rect cut = read(rectangle).intersect(read(drawing.bounds(c)));
	write(r, cut);
	if (cut.empty()) return;
	civ3::storage_t<int32_t> y_storage{};
	civ3::storage_t<int32_t> x_storage{};
	Local<int32_t> x = civ3::local_view<int32_t>(x_storage), y = civ3::local_view<int32_t>(y_storage);
	x = 0;
	y = 0;
	direct_at<window_to_screen>(c, 28, form.window(), x.ptr(), y.ptr());
	const int32_t dx = x, dy = y;
	write(r, {s(u(cut.left) + u(dx)), s(u(cut.top) + u(dy)), s(u(cut.right) + u(dx)), s(u(cut.bottom) + u(dy))});
	window_graphics(c)->invalidate_window_at(c, 28, r);
}

// A form's slot 0x13c: its surface copied into the screen at its place,
// within its clip, blended, shaded or filtered where its blit fields
// say so (flag 0x1000000), else its area's size from its corner. The
// rectangle it is given is unused. The original would draw into the
// surface at ui_defaults+0x14 instead where one is set, which nothing sets.
void form_draw_to_screen(rc::Cpu& c, Form form, UiRect) {
	constexpr uint32_t depth = 36;
	const Window w = form.window();
	lock_screen(c, depth);

	civ3::storage_t<UiRect> r_storage{};
	const UiRect r = civ3::local_view<UiRect>(r_storage);
	write(r, read(w.clip_area()));
	const Surface screen = screen_surface(c);
	direct_at<surface_set_clip>(c, depth, screen, r.as<Clip>());
	civ3::storage_t<int32_t> py_storage{};
	civ3::storage_t<int32_t> px_storage{};
	Local<int32_t> px = civ3::local_view<int32_t>(px_storage), py = civ3::local_view<int32_t>(py_storage);
	px = 0;
	py = 0;
	direct_at<window_to_screen>(c, depth, w, px.ptr(), py.ptr());
	const uint32_t x = u(px), y = u(py);
	const Surface surface = form.surface();
	if (w.flags() & 0x1000000) {
		const uint32_t alpha = w.blit_alpha(), filter = w.blit_filter(), shade = w.blit_shade();
		if (alpha) direct_at<surface_copy_blended>(c, depth, surface, screen, x, y, alpha);
		else if (shade) direct_at<surface_copy_shaded>(c, depth, surface, screen, x, y, shade);
		else if (filter) direct_at<surface_copy_filtered>(c, depth, surface, screen, x, y, filter);
		else direct_at<surface_copy_at>(c, depth, surface, screen, x, y);
	} else {
		direct_at<surface_copy_area>(c, depth, surface, screen, 0, 0, x, y,
		                             u(w.area_right()) - u(w.area_left()), u(w.area_bottom()) - u(w.area_top()));
	}
	if (const JglSurface drawing = drawing_surface(c, screen)) drawing.reset_clip_at(c, depth);
}

// A form's slot 0x16c (how, width, height): unless `how` is 1, its surface
// made again at the size (none: the surface's own) less its scroll bars,
// in the default palette, its background surface too (flag 0x40000000),
// then its frame made (slot 0x134) and drawn (0x140), the window fitted to
// the surface's clip and refreshed where shown (0x124).
uint32_t form_resize_surface(rc::Cpu& c, Form form, uint32_t how, uint32_t wd, uint32_t ht) {
	if (how == 1) return 1;
	const Window w = form.window();
	const Surface surface = form.surface();
	if (!wd || !ht) {
		wd = u(width(c, surface));
		ht = u(height(c, surface));
	}
	const uint32_t bar = scroll_bar_width(c);
	if (w.flags() & 8) wd -= bar;
	if (w.flags() & 4) ht -= bar;
	direct<surface_init>(c, surface, wd, ht, u(surface.kind()), 1, 0, 0);
	direct<surface_set_palette>(c, surface, *form_palette(c));
	const Surface background(c, form.background_surface());
	if ((w.flags() & 0x40000000) && background) {
		direct<surface_create>(c, background, wd, ht, 0);
		direct<surface_set_palette>(c, background, *form_palette(c));
	}
	w.draw_frame(c);
	w.paint_frame(c, UiRect::none(c), -1);
	const UiRect first = clip(c, surface);
	const UiRect second = clip(c, surface);
	direct<window_fit>(c, w, u(second.right()) - u(second.left()), u(first.bottom()) - u(first.top()));
	if (direct<window_shown>(c, w)) w.refresh(c);
	return 0u;
}

// A form's slot 0x138 (which: -1 for all, or 0 top, 1 right, 2 bottom, 3
// left): a framed form of flag 0x10000000 draws its frame's surfaces from
// its sprites (corners drawn, edges tiled between them), the top's with
// its title through the background hook and slot 0x168, each given to slot
// 0x11c; any other draws the window's frame (window_draw_frame_parts).
uint32_t form_draw_frame_parts(rc::Cpu& c, Form form, int32_t which) {
	const Window w = form.window();
	if (!(w.style() & Window::child)) return 0u;
	lock_screen(c);
	const bool title = (w.flags() & titled) && !(w.flags() & untitled);
	const int32_t top = frame_top(w);
	const auto sprite = [&](FrameSprite i) { return Sprite(c, form.frame_sprites()[i]); };
	const Sprite edge = sprite(title ? title_edge : top_edge);
	const Sprite left = sprite(title ? title_left : top_left);
	const Sprite right = sprite(title ? title_right : top_right);
	const int32_t bottom = frame_bottom(w);
	if (!(w.flags() & 0x10000000)) {
		direct<window_draw_frame_parts>(c, w, which);
		return 0u;
	}
	const auto sw = [](Sprite art) { return art.width().get(); };
	const auto sh = [](Sprite art) { return art.height().get(); };
	if (const Surface f{c, w.frame_surfaces()[0]}; f && part(which, 0)) {
		clear(c, f);
		if (left) draw(c, left, f, 0, 0);
		if (right) draw(c, right, f, s(u(width(c, f)) - u(sw(right))), 0);
		if (edge && right && left) {
			const int32_t span = s(u(w.right()) - u(w.left()) - u(sw(right)) - u(sw(left)));
			tile(c, f, edge, sw(left), 0, span, height(c, f));
		}
		if (w.title() && (w.flags() & titled)) {
			if (const Code<void(gaddr<Form>, gaddr<const char>, Surface)> hook = form.background_hook())
				hook(c, form.ptr(), w.title().get().as<const char>(), f);
			form.draw_caption(c, w.title().get().as<const char>(), f);
		}
		w.present_frame_part(c, f, 0);
	}
	if (const Surface f{c, w.frame_surfaces()[3]}; f && part(which, 2)) {
		clear(c, f);
		if (const Sprite bl = sprite(bottom_left)) draw(c, bl, f, 0, s(u(height(c, f)) - u(sh(bl))));
		if (const Sprite br = sprite(bottom_right)) {
			const int32_t h = height(c, f);
			draw(c, br, f, s(u(width(c, f)) - u(sw(br))), s(u(h) - u(sh(br))));
		}
		if (const Sprite be = sprite(bottom_edge); be && sprite(bottom_left) && sprite(bottom_right)) {
			const int32_t x = sw(sprite(bottom_left));
			const int32_t h = height(c, f);
			const int32_t y = s(u(h) - u(sh(be)));
			const int32_t span = s(u(width(c, f)) - u(sw(sprite(bottom_right))) - u(sw(sprite(bottom_left))));
			tile(c, f, be, x, y, span, sh(be));
		}
		w.present_frame_part(c, f, 2);
	}
	if (const Surface f{c, w.frame_surfaces()[2]}; f && part(which, 3)) {
		clear(c, f);
		if (left) draw(c, left, f, 0, s(0u - u(top)));
		if (const Sprite bl = sprite(bottom_left)) draw(c, bl, f, 0, s(u(height(c, f)) - u(sh(bl)) + u(bottom)));
		if (const Sprite le = sprite(left_edge); le && left && sprite(bottom_left)) {
			const int32_t y = s(u(sh(left)) - u(top));
			const int32_t h = height(c, f);
			const int32_t span = s(u(h) - u(sh(sprite(bottom_left))) - u(sh(left)) + u(bottom) + u(top));
			tile(c, f, le, 0, y, w.frame_top(), span);
		}
		w.present_frame_part(c, f, 3);
	}
	if (const Surface f{c, w.frame_surfaces()[1]}; f && part(which, 1)) {
		clear(c, f);
		if (right) draw(c, right, f, s(u(width(c, f)) - u(sw(right))), s(0u - u(top)));
		if (const Sprite br = sprite(bottom_right)) {
			const int32_t x = s(u(width(c, f)) - u(sw(br)));
			const int32_t h = height(c, f);
			draw(c, br, f, x, s(u(h) - u(sh(br)) + u(bottom)));
		}
		if (const Sprite re = sprite(right_edge); re && right && sprite(bottom_right)) {
			const int32_t x = s(u(width(c, f)) - u(sw(re)));
			const int32_t y = s(u(sh(right)) - u(top));
			const int32_t h = height(c, f);
			const int32_t span = s(u(h) - u(sh(sprite(bottom_right))) - u(sh(right)) + u(bottom) + u(top));
			tile(c, f, re, x, y, sw(re), span);
		}
		w.present_frame_part(c, f, 1);
	}
	return 0u;
}
} // namespace civ3::engine

CIV3_ADAPTER(form_blit_rect, civ3::engine::form_blit_rect);
CIV3_ADAPTER(form_draw_to_screen, civ3::engine::form_draw_to_screen);
CIV3_ADAPTER(form_resize_surface, civ3::engine::form_resize_surface);
CIV3_ADAPTER(form_draw_frame_parts, civ3::engine::form_draw_frame_parts);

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

int32_t width(Surface surface) {
	const JglSurface drawing = drawing_surface(surface);
	return drawing ? s(drawing.width()) : 0;
}
int32_t height(Surface surface) {
	const JglSurface drawing = drawing_surface(surface);
	return drawing ? s(drawing.height()) : 0;
}

UiRect clip(Surface surface) {
	const WindowSurface drawing = surface.jgl_surface()->as<WindowSurface>();
	return drawing ? drawing.bounds() : UiRect(0);
}

void lock_screen() {
	if (const Ptr<JglObject> drawing = jgl_object_ptr()) drawing->set_sprite_scale(1, 1, 1);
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

void draw(Sprite sprite, Surface surface, int32_t x, int32_t y) {
	sprite_draw(sprite, surface, u(x), u(y), Palette(0));
}
void tile(Surface surface, Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
	surface_tile_sprite(surface, sprite, 0, 0, u(x), u(y), u(w), u(h));
}
void clear(Surface surface) {
	const WindowSurface drawing = surface.jgl_surface()->as<WindowSurface>();
	surface_clear(surface, drawing ? drawing.clear_colour() : 0xff);
}
bool part(int32_t which, int32_t n) { return which == -1 || which == n; }

} // namespace

// A rectangle of a shown form (none: all of it), cut to its surface's clip,
// given to jgl (slot 0x30) at its place on the screen. A shown form has
// its surface (window_create fails without it), whose clip the original
// passes to IntersectRect unchecked.
void form_blit_rect(Form form, UiRect rectangle) {
	if (!window_shown(form.window())) return;
	if (!rectangle) {
		window_blit(form);
		return;
	}

	civ3::storage_t<UiRect> r_storage{};
	const UiRect r = civ3::local_view<UiRect>(r_storage);
	const WindowSurface drawing = form.surface().jgl_surface()->as<WindowSurface>();
	if (!drawing) return;
	const platform::Rect cut = read(rectangle).intersect(read(drawing.bounds()));
	write(r, cut);
	if (cut.empty()) return;
	civ3::storage_t<int32_t> y_storage{};
	civ3::storage_t<int32_t> x_storage{};
	Local<int32_t> x = civ3::local_view<int32_t>(x_storage), y = civ3::local_view<int32_t>(y_storage);
	x = 0;
	y = 0;
	window_to_screen(form.window(), x.ptr(), y.ptr());
	const int32_t dx = x, dy = y;
	write(r, {s(u(cut.left) + u(dx)), s(u(cut.top) + u(dy)), s(u(cut.right) + u(dx)), s(u(cut.bottom) + u(dy))});
	window_graphics()->invalidate_window(r);
}

// A form's slot 0x13c: its surface copied into the screen at its place,
// within its clip, blended, shaded or filtered where its blit fields
// say so (flag 0x1000000), else its area's size from its corner. The
// rectangle it is given is unused. The original would draw into the
// surface at ui_defaults+0x14 instead where one is set, which nothing sets.
void form_draw_to_screen(Form form, UiRect) {
	const Window w = form.window();
	lock_screen();

	civ3::storage_t<UiRect> r_storage{};
	const UiRect r = civ3::local_view<UiRect>(r_storage);
	write(r, read(w.clip_area()));
	const Surface screen = screen_surface();
	surface_set_clip(screen, r.as<Clip>());
	civ3::storage_t<int32_t> py_storage{};
	civ3::storage_t<int32_t> px_storage{};
	Local<int32_t> px = civ3::local_view<int32_t>(px_storage), py = civ3::local_view<int32_t>(py_storage);
	px = 0;
	py = 0;
	window_to_screen(w, px.ptr(), py.ptr());
	const uint32_t x = u(px), y = u(py);
	const Surface surface = form.surface();
	if (w.flags() & 0x1000000) {
		const uint32_t alpha = w.blit_alpha(), filter = w.blit_filter(), shade = w.blit_shade();
		if (alpha) surface_copy_blended(surface, screen, x, y, alpha);
		else if (shade) surface_copy_shaded(surface, screen, x, y, shade);
		else if (filter) surface_copy_filtered(surface, screen, x, y, filter);
		else surface_copy_at(surface, screen, x, y);
	} else {
		surface_copy_area(surface, screen, 0, 0, x, y, u(w.area_right()) - u(w.area_left()), u(w.area_bottom()) - u(w.area_top()));
	}
	if (const JglSurface drawing = drawing_surface(screen)) drawing.reset_clip();
}

// A form's slot 0x16c (how, width, height): unless `how` is 1, its surface
// made again at the size (none: the surface's own) less its scroll bars,
// in the default palette, its background surface too (flag 0x40000000),
// then its frame made (slot 0x134) and drawn (0x140), the window fitted to
// the surface's clip and refreshed where shown (0x124).
uint32_t form_resize_surface(Form form, uint32_t how, uint32_t wd, uint32_t ht) {
	if (how == 1) return 1;
	const Window w = form.window();
	const Surface surface = form.surface();
	if (!wd || !ht) {
		wd = u(width(surface));
		ht = u(height(surface));
	}
	const uint32_t bar = scroll_bar_width();
	if (w.flags() & 8) wd -= bar;
	if (w.flags() & 4) ht -= bar;
	surface_init(surface, wd, ht, u(surface.kind()), 1, 0, 0);
	surface_set_palette(surface, *form_palette());
	const Surface background(form.background_surface());
	if ((w.flags() & 0x40000000) && background) {
		surface_create(background, wd, ht, 0);
		surface_set_palette(background, *form_palette());
	}
	w.draw_frame();
	w.paint_frame(UiRect::none(), -1);
	const UiRect first = clip(surface);
	const UiRect second = clip(surface);
	window_fit(w, u(second.right()) - u(second.left()), u(first.bottom()) - u(first.top()));
	if (window_shown(w)) w.refresh();
	return 0u;
}

// A form's slot 0x138 (which: -1 for all, or 0 top, 1 right, 2 bottom, 3
// left): a framed form of flag 0x10000000 draws its frame's surfaces from
// its sprites (corners drawn, edges tiled between them), the top's with
// its title through the background hook and slot 0x168, each given to slot
// 0x11c; any other draws the window's frame (window_draw_frame_parts).
uint32_t form_draw_frame_parts(Form form, int32_t which) {
	const Window w = form.window();
	if (!(w.style() & Window::child)) return 0u;
	lock_screen();
	const bool title = (w.flags() & titled) && !(w.flags() & untitled);
	const int32_t top = frame_top(w);
	const auto sprite = [&](FrameSprite i) { return Sprite(form.frame_sprites()[i]); };
	const Sprite edge = sprite(title ? title_edge : top_edge);
	const Sprite left = sprite(title ? title_left : top_left);
	const Sprite right = sprite(title ? title_right : top_right);
	const int32_t bottom = frame_bottom(w);
	if (!(w.flags() & 0x10000000)) {
		window_draw_frame_parts(w, which);
		return 0u;
	}
	const auto sw = [](Sprite art) { return art.width().get(); };
	const auto sh = [](Sprite art) { return art.height().get(); };
	if (const Surface f{w.frame_surfaces()[0]}; f && part(which, 0)) {
		clear(f);
		if (left) draw(left, f, 0, 0);
		if (right) draw(right, f, s(u(width(f)) - u(sw(right))), 0);
		if (edge && right && left) {
			const int32_t span = s(u(w.right()) - u(w.left()) - u(sw(right)) - u(sw(left)));
			tile(f, edge, sw(left), 0, span, height(f));
		}
		if (w.title() && (w.flags() & titled)) {
			if (const Code<void(gaddr<Form>, gaddr<const char>, Surface)> hook = form.background_hook())
				hook(form.ptr(), w.title().get().as<const char>(), f);
			form.draw_caption(w.title().get().as<const char>(), f);
		}
		w.present_frame_part(f, 0);
	}
	if (const Surface f{w.frame_surfaces()[3]}; f && part(which, 2)) {
		clear(f);
		if (const Sprite bl = sprite(bottom_left)) draw(bl, f, 0, s(u(height(f)) - u(sh(bl))));
		if (const Sprite br = sprite(bottom_right)) {
			const int32_t h = height(f);
			draw(br, f, s(u(width(f)) - u(sw(br))), s(u(h) - u(sh(br))));
		}
		if (const Sprite be = sprite(bottom_edge); be && sprite(bottom_left) && sprite(bottom_right)) {
			const int32_t x = sw(sprite(bottom_left));
			const int32_t h = height(f);
			const int32_t y = s(u(h) - u(sh(be)));
			const int32_t span = s(u(width(f)) - u(sw(sprite(bottom_right))) - u(sw(sprite(bottom_left))));
			tile(f, be, x, y, span, sh(be));
		}
		w.present_frame_part(f, 2);
	}
	if (const Surface f{w.frame_surfaces()[2]}; f && part(which, 3)) {
		clear(f);
		if (left) draw(left, f, 0, s(0u - u(top)));
		if (const Sprite bl = sprite(bottom_left)) draw(bl, f, 0, s(u(height(f)) - u(sh(bl)) + u(bottom)));
		if (const Sprite le = sprite(left_edge); le && left && sprite(bottom_left)) {
			const int32_t y = s(u(sh(left)) - u(top));
			const int32_t h = height(f);
			const int32_t span = s(u(h) - u(sh(sprite(bottom_left))) - u(sh(left)) + u(bottom) + u(top));
			tile(f, le, 0, y, w.frame_top(), span);
		}
		w.present_frame_part(f, 3);
	}
	if (const Surface f{w.frame_surfaces()[1]}; f && part(which, 1)) {
		clear(f);
		if (right) draw(right, f, s(u(width(f)) - u(sw(right))), s(0u - u(top)));
		if (const Sprite br = sprite(bottom_right)) {
			const int32_t x = s(u(width(f)) - u(sw(br)));
			const int32_t h = height(f);
			draw(br, f, x, s(u(h) - u(sh(br)) + u(bottom)));
		}
		if (const Sprite re = sprite(right_edge); re && right && sprite(bottom_right)) {
			const int32_t x = s(u(width(f)) - u(sw(re)));
			const int32_t y = s(u(sh(right)) - u(top));
			const int32_t h = height(f);
			const int32_t span = s(u(h) - u(sh(sprite(bottom_right))) - u(sh(right)) + u(bottom) + u(top));
			tile(f, re, x, y, sw(re), span);
		}
		w.present_frame_part(f, 1);
	}
	return 0u;
}
} // namespace civ3::engine


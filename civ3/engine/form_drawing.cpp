// The form's drawing (docs/re/engine-windows.md, "Drawing a window"): a
// rectangle of it shown, its surface made again at a new size, its frame's
// four surfaces drawn from its sprites, and its surface copied into the
// screen as the drawing order reaches it.
#include "civ3/ui/controls.h"
#include "platform/rect.h"

CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_blit);
CIV3_HAND_WRITTEN(window_to_screen);
CIV3_HAND_WRITTEN(window_fit);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_copy_at);
CIV3_HAND_WRITTEN(surface_copy_blended);
CIV3_HAND_WRITTEN(surface_copy_filtered);
CIV3_HAND_WRITTEN(surface_copy_shaded);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_create);
CIV3_HAND_WRITTEN(surface_set_palette);
CIV3_HAND_WRITTEN(surface_clear);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(surface_tile_sprite);
CIV3_HAND_WRITTEN(window_draw_frame_parts);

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

bool shown(rc::Cpu& c, uint32_t window) { return civ3::call_method(c, civ3_window_shown, window) != 0; }

// A surface's size (its jgl surface's slots 0xd8 and 0xdc), 0 without one.
int32_t width(rc::Cpu& c, uint32_t surface) {
	const uint32_t j = Surface(c, surface).jgl_surface();
	return j ? s(civ3::call_virtual(c, j, 0xd8)) : 0;
}
int32_t height(rc::Cpu& c, uint32_t surface) {
	const uint32_t j = Surface(c, surface).jgl_surface();
	return j ? s(civ3::call_virtual(c, j, 0xdc)) : 0;
}
// Its clip (slot 0xd4), which the original reads through without a test.
UiRect clip(rc::Cpu& c, uint32_t surface) {
	const uint32_t j = Surface(c, surface).jgl_surface();
	return UiRect(c, j ? civ3::call_virtual(c, j, 0xd4) : 0);
}

// jgl's slot 0x9c (1, 1, 1) before a drawing into the screen [guess: it
// waits for the screen].
void lock_screen(rc::Cpu& c) {
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x9c, {1, 1, 1});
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

void draw(rc::Cpu& c, uint32_t sprite, uint32_t surface, int32_t x, int32_t y) {
	civ3::call_method(c, civ3_sprite_draw, sprite, {surface, u(x), u(y), 0});
}
void tile(rc::Cpu& c, uint32_t surface, uint32_t sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
	civ3::call_method(c, civ3_surface_tile_sprite, surface, {sprite, 0, 0, u(x), u(y), u(w), u(h)});
}
// A frame surface cleared to its colour key (its jgl surface's slot 0xc0),
// or to 0xff without one.
void clear(rc::Cpu& c, uint32_t surface) {
	const uint32_t j = Surface(c, surface).jgl_surface();
	civ3::call_method(c, civ3_surface_clear, surface, {j ? civ3::call_virtual(c, j, 0xc0) : 0xff});
}
bool part(int32_t which, int32_t n) { return which == -1 || which == n; }

} // namespace

// A rectangle of a shown form (none: all of it), cut to its surface's clip,
// given to jgl (slot 0x30) at its place on the screen. A shown form has
// its surface (window_create fails without it), whose clip the original
// passes to IntersectRect unchecked.
CIV3_THISCALL(form_blit_rect, 1) {
	const Form form(c, c.ecx);
	if (!shown(c, form.addr)) return c.eax;
	if (!A(0)) {
		civ3::call_method(c, civ3_window_blit, form.addr);
		return c.eax;
	}
	const UiRect r(c, c.esp - 16);
	const uint32_t j = form.surface().jgl_surface();
	if (!j) return c.eax;
	const platform::Rect cut = read(UiRect(c, A(0))).intersect(read(UiRect(c, civ3::call_virtual(c, j, 0xd4))));
	write(r, cut);
	if (cut.empty()) return c.eax;
	const uint32_t x = c.esp - 24, y = c.esp - 20;
	rc::wr32(c.mem, x, 0);
	rc::wr32(c.mem, y, 0);
	civ3::method_at(c, 28, civ3_window_to_screen, form.addr, {x, y});
	const int32_t dx = s(rc::rd32(c.mem, x)), dy = s(rc::rd32(c.mem, y));
	write(r, {s(u(cut.left) + u(dx)), s(u(cut.top) + u(dy)), s(u(cut.right) + u(dx)), s(u(cut.bottom) + u(dy))});
	civ3::virtual_at(c, 28, rc::rd32(c.mem, civ3::globals::jgl), 0x30, {r.addr});
	return c.eax;
}

// A form's slot 0x13c: its surface copied into the screen at its place,
// within its clip, blended, shaded or filtered where its routing arguments
// say so (flag 0x1000000), else its area's size from its corner. The
// rectangle it is given is unused. The original would draw into the
// surface at ui_defaults+0x14 instead where one is set, which nothing sets
// (docs/re/engine-windows.md, "Drawing a window").
CIV3_THISCALL(form_draw_to_screen, 1) {
	const Form form(c, c.ecx);
	const Window w = form.window();
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::virtual_at(c, 36, jgl, 0x9c, {1, 1, 1});
	const UiRect r(c, c.esp - 16);
	write(r, read(w.clip_area()));
	const uint32_t screen = civ3::globals::window_screen_surface;
	civ3::method_at(c, 36, civ3_surface_set_clip, screen, {r.addr});
	const uint32_t px = c.esp - 24, py = c.esp - 20;
	rc::wr32(c.mem, px, 0);
	rc::wr32(c.mem, py, 0);
	civ3::method_at(c, 36, civ3_window_to_screen, form.addr, {px, py});
	const uint32_t x = rc::rd32(c.mem, px), y = rc::rd32(c.mem, py);
	const uint32_t surface = form.surface().addr;
	if (w.flags() & 0x1000000) {
		const uint32_t blend = w.routing_args()[0], filter = w.routing_args()[1], shade = w.routing_args()[2];
		if (blend) civ3::method_at(c, 36, civ3_surface_copy_blended, surface, {screen, x, y, blend});
		else if (shade) civ3::method_at(c, 36, civ3_surface_copy_shaded, surface, {screen, x, y, shade});
		else if (filter) civ3::method_at(c, 36, civ3_surface_copy_filtered, surface, {screen, x, y, filter});
		else civ3::method_at(c, 36, civ3_surface_copy_at, surface, {screen, x, y});
	} else {
		civ3::method_at(c, 36, civ3_surface_copy_area, surface,
		                  {screen, 0, 0, x, y, u(w.area_right()) - u(w.area_left()), u(w.area_bottom()) - u(w.area_top())});
	}
	if (const uint32_t j = Surface(c, screen).jgl_surface()) civ3::virtual_at(c, 36, j, 0xc4);
	return c.eax;
}

// A form's slot 0x16c (how, width, height): unless `how` is 1, its surface
// made again at the size (none: the surface's own) less its scroll bars,
// in the default palette, its background surface too (flag 0x40000000),
// then its frame made (slot 0x134) and drawn (0x140), the window fitted to
// the surface's clip and refreshed where shown (0x124).
CIV3_THISCALL(form_resize_surface, 3) {
	const Form form(c, c.ecx);
	const Window w = form.window();
	if (A(0) == 1) return 1;
	const uint32_t surface = form.surface().addr;
	uint32_t wd = A(1), ht = A(2);
	if (!wd || !ht) {
		wd = u(width(c, surface));
		ht = u(height(c, surface));
	}
	const uint32_t bar = rc::rd32(c.mem, civ3::globals::scroll_bar_width);
	if (w.flags() & 8) wd -= bar;
	if (w.flags() & 4) ht -= bar;
	civ3::call_method(c, civ3_surface_init, surface, {wd, ht, u(form.surface().kind()), 1, 0, 0});
	civ3::call_method(c, civ3_surface_set_palette, surface, {rc::rd32(c.mem, civ3::globals::window_palette)});
	if ((w.flags() & 0x40000000) && form.background_surface()) {
		civ3::call_method(c, civ3_surface_create, form.background_surface(), {wd, ht, 0});
		civ3::call_method(c, civ3_surface_set_palette, form.background_surface(),
		                  {rc::rd32(c.mem, civ3::globals::window_palette)});
	}
	civ3::call_virtual(c, form.addr, 0x134);
	civ3::call_virtual(c, form.addr, 0x140, {0, 0xffffffff});
	const UiRect first = clip(c, surface);
	const UiRect second = clip(c, surface);
	civ3::call_method(c, civ3_window_fit, form.addr,
	                  {u(second.right()) - u(second.left()), u(first.bottom()) - u(first.top())});
	if (shown(c, form.addr)) civ3::call_virtual(c, form.addr, Window::refresh);
	return c.eax;
}

// A form's slot 0x138 (which: -1 for all, or 0 top, 1 right, 2 bottom, 3
// left): a framed form of flag 0x10000000 draws its frame's surfaces from
// its sprites (corners drawn, edges tiled between them), the top's with
// its title through the background hook and slot 0x168, each given to slot
// 0x11c; any other draws the window's frame (window_draw_frame_parts).
CIV3_THISCALL(form_draw_frame_parts, 1) {
	const Form form(c, c.ecx);
	const Window w = form.window();
	if (!(w.style() & Window::child)) return c.eax;
	lock_screen(c);
	const bool title = (w.flags() & titled) && !(w.flags() & untitled);
	const int32_t top = frame_top(w);
	const uint32_t edge = form.frame_sprites()[title ? title_edge : top_edge];
	const uint32_t left = form.frame_sprites()[title ? title_left : top_left];
	const uint32_t right = form.frame_sprites()[title ? title_right : top_right];
	const int32_t bottom = frame_bottom(w);
	const int32_t which = s(A(0));
	if (!(w.flags() & 0x10000000)) {
		civ3::call_method(c, civ3_window_draw_frame_parts, form.addr, {u(which)});
		return c.eax;
	}
	auto sprite = [&](FrameSprite i) { return form.frame_sprites()[i]; };
	auto sw = [&](uint32_t sp) { return Sprite(c, sp).width().get(); };
	auto sh = [&](uint32_t sp) { return Sprite(c, sp).height().get(); };
	if (const uint32_t f = w.frame_surfaces()[0]; f && part(which, 0)) {
		clear(c, f);
		if (left) draw(c, left, f, 0, 0);
		if (right) draw(c, right, f, s(u(width(c, f)) - u(sw(right))), 0);
		if (edge && right && left) {
			const int32_t span = s(u(w.right()) - u(w.left()) - u(sw(right)) - u(sw(left)));
			tile(c, f, edge, sw(left), 0, span, height(c, f));
		}
		if (w.title() && (w.flags() & titled)) {
			if (const uint32_t hook = form.background_hook()) civ3::call_indirect(c, hook, {form.addr, w.title().get(), f});
			civ3::call_virtual(c, form.addr, 0x168, {w.title().get(), f});
		}
		civ3::call_virtual(c, form.addr, 0x11c, {f, 0});
	}
	if (const uint32_t f = w.frame_surfaces()[3]; f && part(which, 2)) {
		clear(c, f);
		if (const uint32_t bl = sprite(bottom_left)) draw(c, bl, f, 0, s(u(height(c, f)) - u(sh(bl))));
		if (const uint32_t br = sprite(bottom_right)) {
			const int32_t h = height(c, f);
			draw(c, br, f, s(u(width(c, f)) - u(sw(br))), s(u(h) - u(sh(br))));
		}
		if (const uint32_t be = sprite(bottom_edge); be && sprite(bottom_left) && sprite(bottom_right)) {
			const int32_t x = sw(sprite(bottom_left));
			const int32_t h = height(c, f);
			const int32_t y = s(u(h) - u(sh(be)));
			const int32_t span = s(u(width(c, f)) - u(sw(sprite(bottom_right))) - u(sw(sprite(bottom_left))));
			tile(c, f, be, x, y, span, sh(be));
		}
		civ3::call_virtual(c, form.addr, 0x11c, {f, 2});
	}
	if (const uint32_t f = w.frame_surfaces()[2]; f && part(which, 3)) {
		clear(c, f);
		if (left) draw(c, left, f, 0, s(0u - u(top)));
		if (const uint32_t bl = sprite(bottom_left)) draw(c, bl, f, 0, s(u(height(c, f)) - u(sh(bl)) + u(bottom)));
		if (const uint32_t le = sprite(left_edge); le && left && sprite(bottom_left)) {
			const int32_t y = s(u(sh(left)) - u(top));
			const int32_t h = height(c, f);
			const int32_t span = s(u(h) - u(sh(sprite(bottom_left))) - u(sh(left)) + u(bottom) + u(top));
			tile(c, f, le, 0, y, w.frame_top(), span);
		}
		civ3::call_virtual(c, form.addr, 0x11c, {f, 3});
	}
	if (const uint32_t f = w.frame_surfaces()[1]; f && part(which, 1)) {
		clear(c, f);
		if (right) draw(c, right, f, s(u(width(c, f)) - u(sw(right))), s(0u - u(top)));
		if (const uint32_t br = sprite(bottom_right)) {
			const int32_t x = s(u(width(c, f)) - u(sw(br)));
			const int32_t h = height(c, f);
			draw(c, br, f, x, s(u(h) - u(sh(br)) + u(bottom)));
		}
		if (const uint32_t re = sprite(right_edge); re && right && sprite(bottom_right)) {
			const int32_t x = s(u(width(c, f)) - u(sw(re)));
			const int32_t y = s(u(sh(right)) - u(top));
			const int32_t h = height(c, f);
			const int32_t span = s(u(h) - u(sh(sprite(bottom_right))) - u(sh(right)) + u(bottom) + u(top));
			tile(c, f, re, x, y, sw(re), span);
		}
		civ3::call_virtual(c, form.addr, 0x11c, {f, 1});
	}
	return c.eax;
}

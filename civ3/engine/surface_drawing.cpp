// Surface copying and geometry.
#include "civ3/engine/drawing.h"
#include "civ3/guest/override.h"

namespace {
using civ3::Surface;
using civ3::call_method;
using civ3::call_virtual;
using civ3::method_at;
using civ3::virtual_at;

void rect(rc::Cpu& c, uint32_t p, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
	const civ3::Clip r(c, p);
	r.left() = x; r.top() = y; r.right() = x + w; r.bottom() = y + h;
}

// The copies draw the surface onto another, `onto` (jgl's slots 0x40 and
// 0x84 to 0xa4 draw their this onto their first argument: jgl/surface.h).
uint32_t copy(rc::Cpu& c, Surface from, Surface onto, uint32_t slot,
              std::initializer_list<uint32_t> coordinates) {
	if (!from.jgl_surface()) return 7;
	if (!onto) return 0x10;
	uint32_t args[5] = {onto.jgl_surface()};
	uint32_t n = 1;
	for (const uint32_t value : coordinates) args[n++] = value;
	if (n == 3) return call_virtual(c, from.jgl_surface(), slot, {args[0], args[1], args[2]});
	return call_virtual(c, from.jgl_surface(), slot, {args[0], args[1], args[2], args[3]});
}
}

CIV3_HAND_WRITTEN(surface_copy_scaled);
CIV3_HAND_WRITTEN(surface_copy_rects);
CIV3_HAND_WRITTEN(surface_hline);
CIV3_HAND_WRITTEN(surface_vline);
CIV3_HAND_WRITTEN(surface_dotted_hline);
CIV3_HAND_WRITTEN(surface_dotted_vline);
CIV3_HAND_WRITTEN(surface_draw_frame);
CIV3_HAND_WRITTEN(surface_draw_dotted_frame);
CIV3_HAND_WRITTEN(surface_pixel_address);
CIV3_HAND_WRITTEN(region_map_reset);

CIV3_THISCALL(surface_copy_at, 3) {
	return copy(c, Surface(c, c.ecx), Surface(c, A(0)), 0x84, {A(1), A(2)});
}
CIV3_THISCALL(surface_copy_keyed, 4) {
	return copy(c, Surface(c, c.ecx), Surface(c, A(0)), 0x88, {A(1), A(2), A(3)});
}
CIV3_THISCALL(surface_copy_blended, 4) {
	return copy(c, Surface(c, c.ecx), Surface(c, A(0)), 0x90, {A(1), A(2), A(3)});
}
CIV3_THISCALL(surface_copy_filtered, 4) {
	return copy(c, Surface(c, c.ecx), Surface(c, A(0)), 0xa4, {A(1), A(2), A(3)});
}
CIV3_THISCALL(surface_copy_shaded, 4) {
	return copy(c, Surface(c, c.ecx), Surface(c, A(0)), 0xa0, {A(1), A(2), A(3)});
}
// The area at (x, y) of its own drawn onto `onto` at (to_x, to_y).
CIV3_THISCALL(surface_copy_area, 7) {
	const uint32_t self = c.ecx, onto = A(0), x = A(1), y = A(2), to_x = A(3), to_y = A(4), w = A(5), h = A(6);
	return call_method(c, civ3_surface_copy_scaled, self, {onto, x, y, w, h, to_x, to_y, w, h});
}
CIV3_THISCALL(surface_copy_same_area, 5) {
	const Surface s(c, c.ecx), onto(c, A(0));
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;
	const uint32_t r = c.esp - 0x10;
	rect(c, r, A(1), A(2), A(3), A(4));
	return virtual_at(c, 0x14, s.jgl_surface(), 0x40, {onto.jgl_surface(), r, r});
}
CIV3_THISCALL(surface_copy_same_rect, 2) {
	const Surface s(c, c.ecx), onto(c, A(0));
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;
	return call_virtual(c, s.jgl_surface(), 0x40, {onto.jgl_surface(), A(1), A(1)});
}
// Its rectangle `from` stretched onto `onto`'s rectangle `to`.
CIV3_THISCALL(surface_copy_scaled, 9) {
	const Surface s(c, c.ecx), onto(c, A(0));
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;
	const uint32_t from = c.esp - 0x10, to = c.esp - 0x20;
	rect(c, from, A(1), A(2), A(3), A(4));
	rect(c, to, A(5), A(6), A(7), A(8));
	return virtual_at(c, 0x24, s.jgl_surface(), 0x40, {onto.jgl_surface(), from, to});
}
CIV3_THISCALL(surface_copy_rects, 3) {
	const Surface s(c, c.ecx), onto(c, A(0));
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;
	return call_virtual(c, s.jgl_surface(), 0x40, {onto.jgl_surface(), A(1), A(2)});
}
CIV3_THISCALL(surface_outline, 5) {
	const Surface s(c, c.ecx);
	if (!s.jgl_surface()) return 7;
	const uint32_t r = c.esp - 0x10;
	const civ3::Clip rectangle(c, r);
	rectangle.left() = A(0); rectangle.top() = A(1); rectangle.right() = A(2);
	// The original passes y1 as both edges, even though its caller supplies y2.
	rectangle.bottom() = A(1);
	return virtual_at(c, 0x14, s.jgl_surface(), 0x5c, {r, A(4)});
}
// The pixels of its area (x, y, width, height) that are `from` made `to`
// (jgl's slot 0x58, the replace).
CIV3_THISCALL(surface_replace_colour, 6) {
	const Surface s(c, c.ecx);
	if (!s.jgl_surface()) return 7;
	const uint32_t r = c.esp - 0x10;
	rect(c, r, A(0), A(1), A(2), A(3));
	return virtual_at(c, 0x14, s.jgl_surface(), 0x58, {r, A(4), A(5)});
}
CIV3_THISCALL(surface_reset_links, 0) {
	const Surface s(c, c.ecx);
	call_method(c, civ3_region_map_reset, s.addr + Surface::link_spots_at, {0x50});
	s.link_count() = 0;
	for (uint32_t i = 0; i < 0x28; ++i) {
		s.link_names()[i] = 0;
		s.link_targets()[i] = -2;
	}
	return c.eax;
}
CIV3_THISCALL(surface_reset_dropdowns, 0) {
	const Surface s(c, c.ecx);
	call_method(c, civ3_region_map_reset, s.addr + Surface::dropdown_spots_at, {10});
	s.dropdown_count() = 0;
	return c.eax;
}
CIV3_THISCALL(surface_draw_frame, 6) {
	const uint32_t self = c.ecx, x = A(0), y = A(1), right = A(2), bottom = A(3), light = A(4), dark = A(5);
	call_method(c, civ3_surface_hline, self, {x + 1, right, y, light});
	call_method(c, civ3_surface_hline, self, {x, right - 1, bottom, dark});
	call_method(c, civ3_surface_vline, self, {x, y, bottom - 1, light});
	return call_method(c, civ3_surface_vline, self, {right, y + 1, bottom, dark});
}
CIV3_THISCALL(surface_draw_frame_rect, 3) {
	const civ3::Clip r(c, A(0));
	if (!r) return 3;
	call_method(c, civ3_surface_draw_frame, c.ecx,
	            {static_cast<uint32_t>(r.left()), static_cast<uint32_t>(r.top()),
	             static_cast<uint32_t>(r.right()) - 1, static_cast<uint32_t>(r.bottom()) - 1, A(1), A(2)});
	return 0;
}
CIV3_THISCALL(surface_draw_dotted_frame, 5) {
	const uint32_t self = c.ecx, x = A(0), y = A(1), right = A(2), bottom = A(3), color = A(4);
	call_method(c, civ3_surface_dotted_hline, self, {x + 1, right, y, color});
	call_method(c, civ3_surface_dotted_hline, self, {x, right - 1, bottom, color});
	call_method(c, civ3_surface_dotted_vline, self, {x, y, bottom, color});
	return call_method(c, civ3_surface_dotted_vline, self, {right, y + 1, bottom, color});
}
CIV3_THISCALL(surface_draw_dotted_frame_rect, 2) {
	const civ3::Clip r(c, A(0));
	if (!r) return 0x10;
	call_method(c, civ3_surface_draw_dotted_frame, c.ecx,
	            {static_cast<uint32_t>(r.left()), static_cast<uint32_t>(r.top()),
	             static_cast<uint32_t>(r.right()) - 1, static_cast<uint32_t>(r.bottom()) - 1, A(1)});
	return 0;
}
CIV3_THISCALL(surface_pixel_address, 2) {
	const Surface s(c, c.ecx);
	const uint32_t x = A(0), y = A(1);
	if (static_cast<int32_t>(x) >= static_cast<int32_t>(s.jgl_surface() ? call_virtual(c, s.jgl_surface(), 0xd8) : 0)) return 0;
	if (static_cast<int32_t>(y) >= static_cast<int32_t>(s.jgl_surface() ? call_virtual(c, s.jgl_surface(), 0xdc) : 0)) return 0;
	const uint32_t pixels = call_virtual(c, s.jgl_surface(), 0x10);
	if (!pixels) return 0;
	const civ3::PixelFormat format(c, s.jgl_surface() ? call_virtual(c, s.jgl_surface(), 0xe4) : 0);
	const uint32_t bits = format.bits();
	if (bits != 8 && bits != 16 && bits != 24 && bits != 32) return 0;
	const uint32_t pitch = s.jgl_surface() ? call_virtual(c, s.jgl_surface(), 0xe0) : 0;
	return pixels + (pitch * y + x) * (bits / 8);
}
CIV3_THISCALL(surface_get_pixel, 2) {
	const Surface s(c, c.ecx);
	const uint32_t x = A(0), y = A(1);
	if (!s.jgl_surface() || static_cast<int32_t>(x) < 0 || static_cast<int32_t>(y) < 0) return 0;
	if (static_cast<int32_t>(x) >= static_cast<int32_t>(s.jgl_surface() ? call_virtual(c, s.jgl_surface(), 0xd8) : 0)) return 0;
	if (static_cast<int32_t>(y) >= static_cast<int32_t>(s.jgl_surface() ? call_virtual(c, s.jgl_surface(), 0xdc) : 0)) return 0;
	const uint32_t p = call_method(c, civ3_surface_pixel_address, s.addr, {x, y});
	if (s.jgl_surface()) call_virtual(c, s.jgl_surface(), 0x24, {1});
	if (!p) return 0;
	const civ3::PixelFormat format(c, s.jgl_surface() ? call_virtual(c, s.jgl_surface(), 0xe4) : 0);
	if (format.bits() == 8) return rc::rd8(c.mem, p);
	if (format.bits() == 16) return rc::rd16(c.mem, p);
	return rc::rd32(c.mem, p);
}

// Surface copying and geometry.
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/ui/regions.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/override.h"

namespace {
using civ3::Surface;
using civ3::call_method;
using civ3::method_at;

void rect(civ3::Clip r, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
	r.left() = x; r.top() = y; r.right() = x + w; r.bottom() = y + h;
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

uint32_t civ3::engine::surface_copy_at(rc::Cpu& c, civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y) {
	const JglSurface graphics = drawing_surface(c, source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics.copy_at(c, drawing_surface(c, onto), x, y);
}
CIV3_ADAPTER(surface_copy_at, civ3::engine::surface_copy_at);
uint32_t civ3::engine::surface_copy_keyed(rc::Cpu& c, civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t key) {
	const JglSurface graphics = drawing_surface(c, source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics.copy_keyed(c, drawing_surface(c, onto), x, y, key);
}
CIV3_ADAPTER(surface_copy_keyed, civ3::engine::surface_copy_keyed);
uint32_t civ3::engine::surface_copy_blended(rc::Cpu& c, civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t alpha) {
	const JglSurface graphics = drawing_surface(c, source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics.copy_blended(c, drawing_surface(c, onto), x, y, alpha);
}
CIV3_ADAPTER(surface_copy_blended, civ3::engine::surface_copy_blended);
uint32_t civ3::engine::surface_copy_filtered(rc::Cpu& c, civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t filter) {
	const JglSurface graphics = drawing_surface(c, source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics.copy_filtered(c, drawing_surface(c, onto), x, y, filter);
}
CIV3_ADAPTER(surface_copy_filtered, civ3::engine::surface_copy_filtered);
uint32_t civ3::engine::surface_copy_shaded(rc::Cpu& c, civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t shade) {
	const JglSurface graphics = drawing_surface(c, source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics.copy_shaded(c, drawing_surface(c, onto), x, y, shade);
}
CIV3_ADAPTER(surface_copy_shaded, civ3::engine::surface_copy_shaded);
// The area at (x, y) of its own drawn onto `onto` at (to_x, to_y).
uint32_t civ3::engine::surface_copy_area(rc::Cpu& c, uint32_t self, uint32_t onto, uint32_t x, uint32_t y, uint32_t to_x, uint32_t to_y, uint32_t w, uint32_t h) {
	return civ3::direct<civ3::engine::surface_copy_scaled>(c, civ3::Surface(c, self), civ3::Surface(c, onto), x, y,
		w, h, to_x, to_y, w, h);
}
CIV3_ADAPTER(surface_copy_area, civ3::engine::surface_copy_area);
uint32_t civ3::engine::surface_copy_same_area(rc::Cpu& c, civ3::Surface s, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;
	const civ3::Clip r = civ3::Frame(c).local<civ3::Clip>(0x10);
	rect(r, x, y, width, height);
	return drawing_surface(c, s).copy_rects_at(c, 0x14, drawing_surface(c, onto), r, r);
}
CIV3_ADAPTER(surface_copy_same_area, civ3::engine::surface_copy_same_area);
uint32_t civ3::engine::surface_copy_same_rect(rc::Cpu& c, civ3::Surface s, civ3::Surface onto, civ3::Clip rectangle) {
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;
	return drawing_surface(c, s).copy_rects(c, drawing_surface(c, onto), rectangle, rectangle);
}
CIV3_ADAPTER(surface_copy_same_rect, civ3::engine::surface_copy_same_rect);
// Its rectangle `from` stretched onto `onto`'s rectangle `to`.
uint32_t civ3::engine::surface_copy_scaled(rc::Cpu& c, civ3::Surface s, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t to_x, uint32_t to_y, uint32_t to_width, uint32_t to_height) {
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;
	const civ3::Frame frame(c);
	const civ3::Clip from = frame.local<civ3::Clip>(0x10), to = frame.local<civ3::Clip>(0x20);
	rect(from, x, y, width, height);
	rect(to, to_x, to_y, to_width, to_height);
	return drawing_surface(c, s).copy_rects_at(c, 0x24, drawing_surface(c, onto), from, to);
}
CIV3_ADAPTER(surface_copy_scaled, civ3::engine::surface_copy_scaled);
uint32_t civ3::engine::surface_copy_rects(rc::Cpu& c, civ3::Surface s, civ3::Surface onto, civ3::Clip from, civ3::Clip to) {
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;
	return drawing_surface(c, s).copy_rects(c, drawing_surface(c, onto), from, to);
}
CIV3_ADAPTER(surface_copy_rects, civ3::engine::surface_copy_rects);
uint32_t civ3::engine::surface_outline(rc::Cpu& c, civ3::Surface s, uint32_t left, uint32_t top, uint32_t right, uint32_t, uint32_t colour) {
	if (!s.jgl_surface()) return 7;
	const civ3::Clip r = civ3::Frame(c).local<civ3::Clip>(0x10);
	const civ3::Clip rectangle = r;
	rectangle.left() = left; rectangle.top() = top; rectangle.right() = right;
	// The original passes y1 as both edges, even though its caller supplies y2.
	rectangle.bottom() = top;
	return drawing_surface(c, s).outline_at(c, 0x14, r, colour);
}
CIV3_ADAPTER(surface_outline, civ3::engine::surface_outline);
// The pixels of its area (x, y, width, height) that are `from` made `to`
// (jgl's slot 0x58, the replace).
uint32_t civ3::engine::surface_replace_colour(rc::Cpu& c, civ3::Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t from, uint32_t to) {
	if (!s.jgl_surface()) return 7;
	const civ3::Clip r = civ3::Frame(c).local<civ3::Clip>(0x10);
	rect(r, x, y, width, height);
	return drawing_surface(c, s).replace_colour_at(c, 0x14, r, from, to);
}
CIV3_ADAPTER(surface_replace_colour, civ3::engine::surface_replace_colour);
void civ3::engine::surface_reset_links(rc::Cpu& c, const civ3::Surface s) {
	civ3::direct<civ3::ui::region_map_reset>(c, civ3::RegionMap(c, s.addr + Surface::link_spots_at), 0x50);
	s.link_count() = 0;
	for (uint32_t i = 0; i < 0x28; ++i) {
		s.link_names()[i] = 0;
		s.link_targets()[i] = -2;
	}
	return;
}
CIV3_ADAPTER(surface_reset_links, civ3::engine::surface_reset_links);
void civ3::engine::surface_reset_dropdowns(rc::Cpu& c, const civ3::Surface s) {
	civ3::direct<civ3::ui::region_map_reset>(c, civ3::RegionMap(c, s.addr + Surface::dropdown_spots_at), 10);
	s.dropdown_count() = 0;
	return;
}
CIV3_ADAPTER(surface_reset_dropdowns, civ3::engine::surface_reset_dropdowns);
uint32_t civ3::engine::surface_draw_frame(rc::Cpu& c, uint32_t self, uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t light, uint32_t dark) {
	call_method(c, civ3_surface_hline, self, {x + 1, right, y, light});
	call_method(c, civ3_surface_hline, self, {x, right - 1, bottom, dark});
	call_method(c, civ3_surface_vline, self, {x, y, bottom - 1, light});
	return call_method(c, civ3_surface_vline, self, {right, y + 1, bottom, dark});
}
CIV3_ADAPTER(surface_draw_frame, civ3::engine::surface_draw_frame);
uint32_t civ3::engine::surface_draw_frame_rect(rc::Cpu& c, uint32_t self, civ3::Clip r, uint32_t light, uint32_t dark) {
	if (!r) return 3;
	civ3::direct<civ3::engine::surface_draw_frame>(c, self, static_cast<uint32_t>(r.left()),
		static_cast<uint32_t>(r.top()), static_cast<uint32_t>(r.right()) - 1, static_cast<uint32_t>(r.bottom()) - 1,
		light, dark);
	return 0;
}
CIV3_ADAPTER(surface_draw_frame_rect, civ3::engine::surface_draw_frame_rect);
uint32_t civ3::engine::surface_draw_dotted_frame(rc::Cpu& c, uint32_t self, uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t color) {
	call_method(c, civ3_surface_dotted_hline, self, {x + 1, right, y, color});
	call_method(c, civ3_surface_dotted_hline, self, {x, right - 1, bottom, color});
	call_method(c, civ3_surface_dotted_vline, self, {x, y, bottom, color});
	return call_method(c, civ3_surface_dotted_vline, self, {right, y + 1, bottom, color});
}
CIV3_ADAPTER(surface_draw_dotted_frame, civ3::engine::surface_draw_dotted_frame);
uint32_t civ3::engine::surface_draw_dotted_frame_rect(rc::Cpu& c, uint32_t self, civ3::Clip r, uint32_t colour) {
	if (!r) return 0x10;
	civ3::direct<civ3::engine::surface_draw_dotted_frame>(c, self, static_cast<uint32_t>(r.left()),
		static_cast<uint32_t>(r.top()), static_cast<uint32_t>(r.right()) - 1, static_cast<uint32_t>(r.bottom()) - 1,
		colour);
	return 0;
}
CIV3_ADAPTER(surface_draw_dotted_frame_rect, civ3::engine::surface_draw_dotted_frame_rect);
uint32_t civ3::engine::surface_pixel_address(rc::Cpu& c, civ3::Surface s, uint32_t x, uint32_t y) {
	if (static_cast<int32_t>(x) >= static_cast<int32_t>(s.jgl_surface() ? drawing_surface(c, s).width(c) : 0)) return 0;
	if (static_cast<int32_t>(y) >= static_cast<int32_t>(s.jgl_surface() ? drawing_surface(c, s).height(c) : 0)) return 0;
	const uint32_t pixels = drawing_surface(c, s).lock(c);
	if (!pixels) return 0;
	const PixelFormat format = s.jgl_surface() ? drawing_surface(c, s).format(c) : PixelFormat(c, 0);
	const uint32_t bits = format.bits();
	if (bits != 8 && bits != 16 && bits != 24 && bits != 32) return 0;
	const uint32_t pitch = s.jgl_surface() ? drawing_surface(c, s).pitch(c) : 0;
	return pixels + (pitch * y + x) * (bits / 8);
}
CIV3_ADAPTER(surface_pixel_address, civ3::engine::surface_pixel_address);
uint32_t civ3::engine::surface_get_pixel(rc::Cpu& c, civ3::Surface s, uint32_t x, uint32_t y) {
	if (!s.jgl_surface() || static_cast<int32_t>(x) < 0 || static_cast<int32_t>(y) < 0) return 0;
	if (static_cast<int32_t>(x) >= static_cast<int32_t>(s.jgl_surface() ? drawing_surface(c, s).width(c) : 0)) return 0;
	if (static_cast<int32_t>(y) >= static_cast<int32_t>(s.jgl_surface() ? drawing_surface(c, s).height(c) : 0)) return 0;
	const uint32_t p = civ3::direct<civ3::engine::surface_pixel_address>(c, civ3::Surface(c, s.addr), x, y);
	if (s.jgl_surface()) drawing_surface(c, s).unlock(c, 1);
	if (!p) return 0;
	const PixelFormat format = s.jgl_surface() ? drawing_surface(c, s).format(c) : PixelFormat(c, 0);
	if (format.bits() == 8) return civ3::Bytes(c, p).at<uint8_t>(0).get();
	if (format.bits() == 16) return civ3::Bytes(c, p).at<uint16_t>(0).get();
	return civ3::Bytes(c, p).at<uint32_t>(0).get();
}
CIV3_ADAPTER(surface_get_pixel, civ3::engine::surface_get_pixel);

// Surface copying and geometry.
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/ui/regions.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/override.h"

namespace {
using civ3::Surface;

void rect(civ3::Clip r, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
	r.left() = x; r.top() = y; r.right() = x + w; r.bottom() = y + h;
}

}

uint32_t civ3::engine::surface_copy_at(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y) {
	const JglSurface graphics = drawing_surface(source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics.copy_at(drawing_surface(onto), x, y);
}
uint32_t civ3::engine::surface_copy_keyed(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t key) {
	const JglSurface graphics = drawing_surface(source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics.copy_keyed(drawing_surface(onto), x, y, key);
}
uint32_t civ3::engine::surface_copy_blended(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t alpha) {
	const JglSurface graphics = drawing_surface(source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics.copy_blended(drawing_surface(onto), x, y, alpha);
}
uint32_t civ3::engine::surface_copy_filtered(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t filter) {
	const JglSurface graphics = drawing_surface(source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics.copy_filtered(drawing_surface(onto), x, y, filter);
}
uint32_t civ3::engine::surface_copy_shaded(civ3::Surface source, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t shade) {
	const JglSurface graphics = drawing_surface(source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics.copy_shaded(drawing_surface(onto), x, y, shade);
}
// The area at (x, y) of its own drawn onto `onto` at (to_x, to_y).
uint32_t civ3::engine::surface_copy_area(Surface self, Surface onto, uint32_t x, uint32_t y, uint32_t to_x, uint32_t to_y, uint32_t w, uint32_t h) {
	return civ3::engine::surface_copy_scaled(self, onto, x, y, w, h, to_x, to_y, w, h);
}
uint32_t civ3::engine::surface_copy_same_area(civ3::Surface s, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;
	civ3::storage_t<civ3::Clip> r_storage{};
	const civ3::Clip r = civ3::local_view<civ3::Clip>(r_storage);
	rect(r, x, y, width, height);
	return drawing_surface(s).copy_rects(drawing_surface(onto), r, r);
}
uint32_t civ3::engine::surface_copy_same_rect(civ3::Surface s, civ3::Surface onto, civ3::Clip rectangle) {
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;
	return drawing_surface(s).copy_rects(drawing_surface(onto), rectangle, rectangle);
}
// Its rectangle `from` stretched onto `onto`'s rectangle `to`.
uint32_t civ3::engine::surface_copy_scaled(civ3::Surface s, civ3::Surface onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t to_x, uint32_t to_y, uint32_t to_width, uint32_t to_height) {
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;

	civ3::storage_t<civ3::Clip> to_storage{};
	civ3::storage_t<civ3::Clip> from_storage{};
	const civ3::Clip from = civ3::local_view<civ3::Clip>(from_storage), to = civ3::local_view<civ3::Clip>(to_storage);
	rect(from, x, y, width, height);
	rect(to, to_x, to_y, to_width, to_height);
	return drawing_surface(s).copy_rects(drawing_surface(onto), from, to);
}
uint32_t civ3::engine::surface_copy_rects(civ3::Surface s, civ3::Surface onto, civ3::Clip from, civ3::Clip to) {
	if (!onto) return 0x10;
	if (!s.jgl_surface() || !onto.jgl_surface()) return 7;
	return drawing_surface(s).copy_rects(drawing_surface(onto), from, to);
}
uint32_t civ3::engine::surface_outline(civ3::Surface s, uint32_t left, uint32_t top, uint32_t right, uint32_t, uint32_t colour) {
	if (!s.jgl_surface()) return 7;
	civ3::storage_t<civ3::Clip> r_storage{};
	const civ3::Clip r = civ3::local_view<civ3::Clip>(r_storage);
	const civ3::Clip rectangle = r;
	rectangle.left() = left; rectangle.top() = top; rectangle.right() = right;
	// The original passes y1 as both edges, even though its caller supplies y2.
	rectangle.bottom() = top;
	return drawing_surface(s).outline(r, colour);
}
// The pixels of its area (x, y, width, height) that are `from` made `to`
// (jgl's slot 0x58, the replace).
uint32_t civ3::engine::surface_replace_colour(civ3::Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t from, uint32_t to) {
	if (!s.jgl_surface()) return 7;
	civ3::storage_t<civ3::Clip> r_storage{};
	const civ3::Clip r = civ3::local_view<civ3::Clip>(r_storage);
	rect(r, x, y, width, height);
	return drawing_surface(s).replace_colour(r, from, to);
}
void civ3::engine::surface_reset_links(const civ3::Surface s) {
	civ3::ui::region_map_reset(s.link_spots(), 0x50);
	s.link_count() = 0;
	for (uint32_t i = 0; i < 0x28; ++i) {
		s.link_names()[i] = 0;
		s.link_targets()[i] = -2;
	}
	return;
}
void civ3::engine::surface_reset_dropdowns(const civ3::Surface s) {
	civ3::ui::region_map_reset(s.dropdown_spots(), 10);
	s.dropdown_count() = 0;
	return;
}
void civ3::engine::surface_draw_frame(Surface self, uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t light, uint32_t dark) {
	civ3::engine::surface_hline(self, x + 1, right, y, light);
	civ3::engine::surface_hline(self, x, right - 1, bottom, dark);
	civ3::engine::surface_vline(self, x, y, bottom - 1, light);
	civ3::engine::surface_vline(self, right, y + 1, bottom, dark);
}
uint32_t civ3::engine::surface_draw_frame_rect(Surface self, civ3::Clip r, uint32_t light, uint32_t dark) {
	if (!r) return 3;
	civ3::engine::surface_draw_frame(self, static_cast<uint32_t>(r.left()), static_cast<uint32_t>(r.top()), static_cast<uint32_t>(r.right()) - 1, static_cast<uint32_t>(r.bottom()) - 1, light, dark);
	return 0;
}
void civ3::engine::surface_draw_dotted_frame(Surface self, uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t color) {
	civ3::engine::surface_dotted_hline(self, x + 1, right, y, color);
	civ3::engine::surface_dotted_hline(self, x, right - 1, bottom, color);
	civ3::engine::surface_dotted_vline(self, x, y, bottom, color);
	civ3::engine::surface_dotted_vline(self, right, y + 1, bottom, color);
}
uint32_t civ3::engine::surface_draw_dotted_frame_rect(Surface self, civ3::Clip r, uint32_t colour) {
	if (!r) return 0x10;
	civ3::engine::surface_draw_dotted_frame(self, static_cast<uint32_t>(r.left()), static_cast<uint32_t>(r.top()), static_cast<uint32_t>(r.right()) - 1, static_cast<uint32_t>(r.bottom()) - 1, colour);
	return 0;
}
civ3::gaddr<uint8_t> civ3::engine::surface_pixel_address(civ3::Surface s, uint32_t x, uint32_t y) {
	if (static_cast<int32_t>(x) >= static_cast<int32_t>(s.jgl_surface() ? drawing_surface(s).width() : 0)) return 0;
	if (static_cast<int32_t>(y) >= static_cast<int32_t>(s.jgl_surface() ? drawing_surface(s).height() : 0)) return 0;
	const civ3::gaddr<uint8_t> pixels = drawing_surface(s).lock();
	if (!pixels) return 0;
	const PixelFormat format = s.jgl_surface() ? drawing_surface(s).format() : PixelFormat(0);
	const uint32_t bits = format.bits();
	if (bits != 8 && bits != 16 && bits != 24 && bits != 32) return 0;
	const uint32_t pitch = s.jgl_surface() ? drawing_surface(s).pitch() : 0;
	return pixels + static_cast<int32_t>((pitch * y + x) * (bits / 8));
}
uint32_t civ3::engine::surface_get_pixel(civ3::Surface s, uint32_t x, uint32_t y) {
	if (!s.jgl_surface() || static_cast<int32_t>(x) < 0 || static_cast<int32_t>(y) < 0) return 0;
	if (static_cast<int32_t>(x) >= static_cast<int32_t>(s.jgl_surface() ? drawing_surface(s).width() : 0)) return 0;
	if (static_cast<int32_t>(y) >= static_cast<int32_t>(s.jgl_surface() ? drawing_surface(s).height() : 0)) return 0;
	const gaddr<uint8_t> p = surface_pixel_address(s, x, y);
	if (s.jgl_surface()) drawing_surface(s).unlock(1);
	if (!p) return 0;
	const PixelFormat format = s.jgl_surface() ? drawing_surface(s).format() : PixelFormat(0);
	if (format.bits() == 8) return civ3::Bytes(p).at<uint8_t>(0).get();
	if (format.bits() == 16) return civ3::Bytes(p).at<uint16_t>(0).get();
	return civ3::Bytes(p).at<uint32_t>(0).get();
}

// Surface copying and geometry.
#include "civ3/raw.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/global.h"
#include "civ3/ui/regions.h"
#include "civ3/guest/override.h"

namespace {
using civ3::Surface;

void rect(civ3::Clip* r, uint32_t x, uint32_t y, uint32_t w, uint32_t h) {
	r->left = x; r->top = y; r->right = x + w; r->bottom = y + h;
}

}

uint32_t civ3::Surface::copy_at(civ3::Surface* onto, uint32_t x, uint32_t y) {
	Surface* source = this;
	JglSurface* graphics = drawing_surface(source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics->copy_at(drawing_surface(onto), x, y);
}
uint32_t civ3::Surface::copy_keyed(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t key) {
	Surface* source = this;
	JglSurface* graphics = drawing_surface(source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics->copy_keyed(drawing_surface(onto), x, y, key);
}
uint32_t civ3::Surface::copy_blended(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t alpha) {
	Surface* source = this;
	JglSurface* graphics = drawing_surface(source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics->copy_blended(drawing_surface(onto), x, y, alpha);
}
uint32_t civ3::Surface::copy_filtered(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t filter) {
	Surface* source = this;
	JglSurface* graphics = drawing_surface(source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics->copy_filtered(drawing_surface(onto), x, y, filter);
}
uint32_t civ3::Surface::copy_shaded(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t shade) {
	Surface* source = this;
	JglSurface* graphics = drawing_surface(source);
	if (!graphics) return 7;
	if (!onto) return 0x10;
	return graphics->copy_shaded(drawing_surface(onto), x, y, shade);
}
// The area at (x, y) of its own drawn onto `onto` at (to_x, to_y).
uint32_t civ3::Surface::copy_area(Surface* onto, uint32_t x, uint32_t y, uint32_t to_x, uint32_t to_y, uint32_t w, uint32_t h) {
	Surface* self = this;
	return self->Surface::copy_scaled(onto, x, y, w, h, to_x, to_y, w, h);
}
uint32_t civ3::Surface::copy_same_area(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	Surface* s = this;
	if (!onto) return 0x10;
	if (!s->jgl_surface || !onto->jgl_surface) return 7;
	civ3::Clip r_storage{};
	civ3::Clip* r = &r_storage;
	rect(r, x, y, width, height);
	return drawing_surface(s)->copy_rects(drawing_surface(onto), r, r);
}
uint32_t civ3::Surface::copy_same_rect(civ3::Surface* onto, civ3::Clip* rectangle) {
	Surface* s = this;
	if (!onto) return 0x10;
	if (!s->jgl_surface || !onto->jgl_surface) return 7;
	return drawing_surface(s)->copy_rects(drawing_surface(onto), rectangle, rectangle);
}
// Its rectangle `from` stretched onto `onto`'s rectangle `to`.
uint32_t civ3::Surface::copy_scaled(civ3::Surface* onto, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t to_x, uint32_t to_y, uint32_t to_width, uint32_t to_height) {
	Surface* s = this;
	if (!onto) return 0x10;
	if (!s->jgl_surface || !onto->jgl_surface) return 7;

	civ3::Clip to_storage{};
	civ3::Clip from_storage{};
	civ3::Clip* from = &from_storage, *to = &to_storage;
	rect(from, x, y, width, height);
	rect(to, to_x, to_y, to_width, to_height);
	return drawing_surface(s)->copy_rects(drawing_surface(onto), from, to);
}
uint32_t civ3::Surface::copy_rects(civ3::Surface* onto, civ3::Clip* from, civ3::Clip* to) {
	Surface* s = this;
	if (!onto) return 0x10;
	if (!s->jgl_surface || !onto->jgl_surface) return 7;
	return drawing_surface(s)->copy_rects(drawing_surface(onto), from, to);
}
uint32_t civ3::Surface::outline(uint32_t left, uint32_t top, uint32_t right, uint32_t, uint32_t colour) {
	Surface* s = this;
	if (!s->jgl_surface) return 7;
	civ3::Clip r_storage{};
	civ3::Clip* r = &r_storage;
	civ3::Clip* rectangle = r;
	rectangle->left = left; rectangle->top = top; rectangle->right = right;
	// The original passes y1 as both edges, even though its caller supplies y2.
	rectangle->bottom = top;
	// The original passes the colour where jgl's remap takes its table of
	// palette indices.
	return drawing_surface(s)->remap(r, reinterpret_cast<const uint8_t*>(static_cast<uintptr_t>(colour)));
}
// The pixels of its area (x, y, width, height) that are `from` made `to`
// (jgl's slot 0x58, the replace).
uint32_t civ3::Surface::replace_colour(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t from, uint32_t to) {
	Surface* s = this;
	if (!s->jgl_surface) return 7;
	civ3::Clip r_storage{};
	civ3::Clip* r = &r_storage;
	rect(r, x, y, width, height);
	return drawing_surface(s)->replace_colour(r, from, to);
}
void civ3::Surface::reset_links() {
	Surface* s = this;
	civ3::ui::region_map_reset(&s->link_spots, 0x50);
	s->link_count = 0;
	for (uint32_t i = 0; i < 0x28; ++i) {
		s->link_names[i] = 0;
		s->link_targets[i] = -2;
	}
	return;
}
void civ3::Surface::reset_dropdowns() {
	Surface* s = this;
	civ3::ui::region_map_reset(&s->dropdown_spots, 10);
	s->dropdown_count = 0;
	return;
}
void civ3::Surface::draw_frame_at(uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t light, uint32_t dark) {
	Surface* self = this;
	self->Surface::hline(x + 1, right, y, light);
	self->Surface::hline(x, right - 1, bottom, dark);
	self->Surface::vline(x, y, bottom - 1, light);
	self->Surface::vline(right, y + 1, bottom, dark);
}
uint32_t civ3::Surface::draw_frame_rect(civ3::Clip* r, uint32_t light, uint32_t dark) {
	Surface* self = this;
	if (!r) return 3;
	self->Surface::draw_frame_at(static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top), static_cast<uint32_t>(r->right) - 1, static_cast<uint32_t>(r->bottom) - 1, light, dark);
	return 0;
}
void civ3::Surface::draw_dotted_frame(uint32_t x, uint32_t y, uint32_t right, uint32_t bottom, uint32_t color) {
	Surface* self = this;
	self->Surface::dotted_hline(x + 1, right, y, color);
	self->Surface::dotted_hline(x, right - 1, bottom, color);
	self->Surface::dotted_vline(x, y, bottom, color);
	self->Surface::dotted_vline(right, y + 1, bottom, color);
}
uint32_t civ3::Surface::draw_dotted_frame_rect(civ3::Clip* r, uint32_t colour) {
	Surface* self = this;
	if (!r) return 0x10;
	self->Surface::draw_dotted_frame(static_cast<uint32_t>(r->left), static_cast<uint32_t>(r->top), static_cast<uint32_t>(r->right) - 1, static_cast<uint32_t>(r->bottom) - 1, colour);
	return 0;
}
uint8_t* civ3::Surface::pixel_address(uint32_t x, uint32_t y) {
	Surface* s = this;
	if (static_cast<int32_t>(x) >= static_cast<int32_t>(s->jgl_surface ? drawing_surface(s)->get_width() : 0)) return 0;
	if (static_cast<int32_t>(y) >= static_cast<int32_t>(s->jgl_surface ? drawing_surface(s)->get_height() : 0)) return 0;
	uint8_t* const pixels = drawing_surface(s)->lock_pixels();
	if (!pixels) return 0;
	PixelFormat* format = s->jgl_surface ? drawing_surface(s)->format() : nullptr;
	const uint32_t bits = format->bits;
	if (bits != 8 && bits != 16 && bits != 24 && bits != 32) return 0;
	const uint32_t pitch = s->jgl_surface ? drawing_surface(s)->get_pitch() : 0;
	return pixels + static_cast<int32_t>((pitch * y + x) * (bits / 8));
}
uint32_t civ3::Surface::get_pixel(uint32_t x, uint32_t y) {
	Surface* s = this;
	if (!s->jgl_surface || static_cast<int32_t>(x) < 0 || static_cast<int32_t>(y) < 0) return 0;
	if (static_cast<int32_t>(x) >= static_cast<int32_t>(s->jgl_surface ? drawing_surface(s)->get_width() : 0)) return 0;
	if (static_cast<int32_t>(y) >= static_cast<int32_t>(s->jgl_surface ? drawing_surface(s)->get_height() : 0)) return 0;
	uint8_t* const p = s->Surface::pixel_address(x, y);
	if (s->jgl_surface) drawing_surface(s)->unlock(1);
	if (!p) return 0;
	PixelFormat* format = s->jgl_surface ? drawing_surface(s)->format() : nullptr;
	const uint8_t* const pixel = civ3::raw_bytes(p);
	if (format->bits == 8) return pixel[0];
	if (format->bits == 16) return civ3::load<uint16_t>(pixel);
	return civ3::load<uint32_t>(pixel);
}

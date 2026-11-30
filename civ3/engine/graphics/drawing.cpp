// Drawing state and the engine's adapters on jgl.
#include "civ3/engine/drawing.h"
#include "civ3/engine/state.h"
#include "civ3/engine/pcx.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/global.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Clip;
using civ3::Surface;

void rectangle(Clip* r, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	r->left = x;
	r->top = y;
	r->right = x + width;
	r->bottom = y + height;
}

void style(Surface* s, uint32_t index, uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy) {
	s->text_colors[static_cast<int32_t>(index)] = color;
	s->shadow_colors[static_cast<int32_t>(index)] = shadow;
	s->shadow_dx[static_cast<int32_t>(index)] = dx;
	s->shadow_dy[static_cast<int32_t>(index)] = dy;
}

} // namespace

civ3::Palette* civ3::engine::palette_construct(civ3::Palette* p) {
	new (p) civ3::Palette;
	p->jgl_palette = 0;
	for (uint32_t k = 0; k < 5; ++k) {
		civ3::PaletteEffect* effect = &p->effects[k];
		effect->index = -1;
		effect->object = 0;
		effect->active = 0;
		effect->running = 0;
		effect->buffer = 0;
	}
	return p;
}
void civ3::Palette::destruct() {
	Palette* p = this;
	p->release();
}
// Assignment is empty in the original, including between two live palettes.
void civ3::Palette::assign(Palette*) {
	return;
}
void civ3::Palette::release() {
	Palette* p = this;
	if (p->jgl_palette && the_jgl()) {
		the_jgl()->destroy_palette(p->jgl_palette);
		p->jgl_palette = 0;
	}
	for (uint32_t k = 0; k < 5; ++k) {
		civ3::PaletteEffect* effect = &p->effects[k];
		effect->index = -1;
		if (FlcAttachment* object = effect->object) {
			object->delete_owned_object(1);
			effect->object = nullptr;
		}
		if (void* const buffer = effect->buffer) {
			civ3::crt::free(buffer);
			effect->buffer = nullptr;
		}
		effect->active = 0;
		effect->running = 0;
	}
	return;
}
uint32_t civ3::Palette::make_palette() {
	Palette* p = this;
	p->release();
	p->jgl_palette = the_jgl()->make_palette(p);
	drawing_palette(p)->reset();
	return 0;
}
uint32_t civ3::Palette::present() {
	Palette* p = this;
	if (p->jgl_palette) drawing_palette(p)->animate();
	return 0;
}
uint32_t civ3::Palette::set_quads(BitmapInfo* info, uint32_t first, uint32_t count) {
	Palette* p = this;
	if (!info) return 3;
	if (!p->jgl_palette) p->make_palette();
	uint8_t entries[256 * 3]{};
	// BITMAPINFO's BGR quads become jgl's packed RGB triples.
	if (static_cast<int32_t>(first) < static_cast<int32_t>(first + count)) {
		for (uint32_t k = 0; k < count; ++k) {
			BitmapQuad* quad = &info->colors[static_cast<int32_t>(first + k)];
			entries[k * 3] = quad->red;
			entries[k * 3 + 1] = quad->green;
			entries[k * 3 + 2] = quad->blue;
		}
	}
	return drawing_palette(p)->set_entries(entries, first, count);
}
uint32_t civ3::Surface::set_font(DrawingFont* font, DrawingFont* braces, DrawingFont* brackets, DrawingFont* link) {
	Surface* s = this;
	if (!font) return 3;
	if (font->jgl_font) s->fonts[0] = font;
	s->fonts[1] = braces;
	s->fonts[2] = brackets;
	s->fonts[3] = link;
	return 0;
}
void civ3::Surface::set_style0(uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy) {
	Surface* s = this;
	style(s, 0, colour, shadow, dx, dy);
}
void civ3::Surface::set_style_braces(uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy) {
	Surface* s = this;
	style(s, 1, colour, shadow, dx, dy);
}
void civ3::Surface::set_style_brackets(uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy) {
	Surface* s = this;
	style(s, 2, colour, shadow, dx, dy);
}
void civ3::Surface::set_style1(uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy) {
	Surface* s = this;
	style(s, 3, colour, shadow, dx, dy);
}
uint32_t civ3::Surface::set_clip(Clip* clip) {
	Surface* s = this;
	return s->jgl_surface ? drawing_surface(s)->set_clip(clip) : 0x18;
}
uint32_t civ3::Surface::set_clip_size(uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	Surface* s = this;
	Clip clip_storage{};
	Clip* clip = &clip_storage;
	rectangle(clip, x, y, width, height);
	return s->Surface::set_clip(clip);
}
uint32_t civ3::Surface::set_palette(civ3::Palette* p) {
	Surface* s = this;
	if (!s->jgl_surface) return 7;
	if (!p) return 3;
	drawing_surface(s)->set_palette(p->jgl_palette);
	return 0;
}
uint32_t civ3::Surface::set_transparent(uint32_t colour, uint32_t mode) {
	Surface* s = this;
	if (!s->jgl_surface) return 7;
	Clip* bounds = drawing_surface(s)->bounds_rect();
	return drawing_surface(s)->replace_colour(bounds, colour, mode);
}
uint32_t civ3::Surface::fill_rect(Clip* rect, uint32_t colour) {
	Surface* s = this;
	return s->jgl_surface ? drawing_surface(s)->fill(rect, colour) : 7;
}
uint32_t civ3::Surface::fill(uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t colour) {
	Surface* s = this;
	Clip rect_storage{};
	Clip* rect = &rect_storage;
	rectangle(rect, x, y, width, height);
	return s->Surface::fill_rect(rect, colour);
}
void civ3::Surface::clear(uint32_t colour) {
	Surface* s = this;
	if (s->jgl_surface) drawing_surface(s)->fill(nullptr, colour);
}
uint32_t civ3::Surface::fill_pattern(Clip* rect, Surface* pattern, uint32_t percent, const uint8_t* lookup) {
	Surface* s = this;
	if (!s->jgl_surface || !pattern->jgl_surface) return 7;
	return drawing_surface(s)->shade(rect, pattern->jgl_surface, percent, reinterpret_cast<const uint16_t*>(lookup));
}
void civ3::Surface::draw_line(uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t colour) {
	Surface* s = this;
	if (s->jgl_surface) drawing_surface(s)->line(x1, y1, x2, y2, colour, 1);
}
void civ3::Surface::hline(uint32_t left, uint32_t right, uint32_t y, uint32_t colour) {
	Surface* s = this;
	if (s->jgl_surface) drawing_surface(s)->line(left, y, right, y, colour, 1);
}
void civ3::Surface::vline(uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour) {
	Surface* s = this;
	if (s->jgl_surface) drawing_surface(s)->line(x, top, x, bottom, colour, 1);
}
void civ3::Surface::dotted_hline(uint32_t left, uint32_t right, uint32_t y, uint32_t colour) {
	Surface* s = this;
	PixelFormat* format = s->jgl_surface ? drawing_surface(s)->format() : nullptr;
	if (format->bits == 8) s->Surface::dotted_hline8(left, right, y, colour);
	else if (format->bits == 16) s->Surface::dotted_hline16(left, right, y, colour);
}
void civ3::Surface::dotted_vline(uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour) {
	Surface* s = this;
	PixelFormat* format = s->jgl_surface ? drawing_surface(s)->format() : nullptr;
	if (format->bits == 8) s->Surface::dotted_vline8(x, top, bottom, colour);
	else if (format->bits == 16) s->Surface::dotted_vline16(x, top, bottom, colour);
}
// The accessors write AL only (0x00600cb0 and 0x00600cc0).
uint8_t civ3::Surface::format_set() {
	Surface* s = this;
	return s->pixel_format_set;
}

uint8_t civ3::Surface::set_pixel_format_set(uint8_t format_set) {
	Surface* s = this;
	s->pixel_format_set = format_set;
	return format_set;
}

// Drawing state and the engine's adapters on jgl.
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/pcx.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/pcx.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Clip;
using civ3::Surface;

void rectangle(Clip r, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	r.left() = x;
	r.top() = y;
	r.right() = x + width;
	r.bottom() = y + height;
}

void style(Surface s, uint32_t index, uint32_t color, uint32_t shadow, uint32_t dx, uint32_t dy) {
	s.text_colors()[index] = color;
	s.shadow_colors()[index] = shadow;
	s.shadow_dx()[index] = dx;
	s.shadow_dy()[index] = dy;
}

} // namespace

civ3::Palette civ3::engine::palette_construct(const civ3::Palette p) {
	p.vtable() = CIV3_VTABLE(palette_vtable);
	p.jgl_palette() = 0;
	for (uint32_t k = 0; k < 5; ++k) {
		const civ3::PaletteEffect effect = p.effects()[k];
		effect.index() = -1;
		effect.object() = 0;
		effect.active() = 0;
		effect.running() = 0;
		effect.buffer() = 0;
	}
	return p;
}
void civ3::engine::palette_destruct(Palette p) {
	p.vtable() = CIV3_VTABLE(palette_vtable);
	civ3::engine::palette_release(p);
}
// Assignment is empty in the original, including between two live palettes.
void civ3::engine::palette_assign(Palette, Palette) { return; }
void civ3::engine::palette_release(const civ3::Palette p) {
	if (p.jgl_palette() && jgl_object_ptr()) {
		jgl_object_ptr()->destroy_palette(p.jgl_palette());
		p.jgl_palette() = 0;
	}
	for (uint32_t k = 0; k < 5; ++k) {
		const civ3::PaletteEffect effect = p.effects()[k];
		effect.index() = -1;
		if (const FlcAttachment object = *effect.object()) {
			object.delete_owned_object(1);
			effect.object() = nullptr;
		}
		if (const civ3::gaddr<void> buffer = effect.buffer()) {
			civ3::crt::free(buffer);
			effect.buffer() = nullptr;
		}
		effect.active() = 0;
		effect.running() = 0;
	}
	return;
}
uint32_t civ3::engine::palette_make(const civ3::Palette p) {
	palette_release(p);
	p.jgl_palette() = jgl_object_ptr()->make_palette(p);
	drawing_palette(p).initialize();
	return 0;
}
uint32_t civ3::engine::palette_present(const civ3::Palette p) {
	if (p.jgl_palette()) drawing_palette(p).present();
	return 0;
}
uint32_t civ3::engine::palette_set_quads(Palette p, BitmapInfo info, uint32_t first, uint32_t count) {
	if (!info) return 3;
	if (!p.jgl_palette()) p.make_palette();
	uint8_t entries[256 * 3]{};
	const Bytes colors(local_view<uint8_t[256 * 3]>(entries).ptr());
	// BITMAPINFO's BGR quads become jgl's packed RGB triples.
	if (static_cast<int32_t>(first) < static_cast<int32_t>(first + count)) {
		for (uint32_t k = 0; k < count; ++k) {
			const BitmapQuad quad = info.colors()[first + k];
			colors.at<uint8_t>(k * 3) = quad.red();
			colors.at<uint8_t>(k * 3 + 1) = quad.green();
			colors.at<uint8_t>(k * 3 + 2) = quad.blue();
		}
	}
	return drawing_palette(p).set_entries(colors.ptr<const uint8_t>(), first, count);
}
uint32_t civ3::engine::surface_set_font(Surface s, DrawingFont font, DrawingFont braces, DrawingFont brackets, DrawingFont link) {
	if (!font) return 3;
	if (font.jgl_font()) s.fonts()[0] = font;
	s.fonts()[1] = braces;
	s.fonts()[2] = brackets;
	s.fonts()[3] = link;
	return 0;
}
void civ3::engine::surface_set_style0(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy) {
	style(s, 0, colour, shadow, dx, dy);
}
void civ3::engine::surface_set_style_braces(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy) {
	style(s, 1, colour, shadow, dx, dy);
}
void civ3::engine::surface_set_style_brackets(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy) {
	style(s, 2, colour, shadow, dx, dy);
}
void civ3::engine::surface_set_style1(Surface s, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy) {
	style(s, 3, colour, shadow, dx, dy);
}
uint32_t civ3::engine::surface_set_clip(Surface s, Clip clip) {
	return s.jgl_surface() ? drawing_surface(s).set_clip(clip) : 0x18;
}
uint32_t civ3::engine::surface_set_clip_size(Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	civ3::storage_t<Clip> clip_storage{};
	const Clip clip = civ3::local_view<Clip>(clip_storage);
	rectangle(clip, x, y, width, height);
	return surface_set_clip(s, clip);
}
uint32_t civ3::engine::surface_set_palette(const civ3::Surface s, const civ3::Palette p) {
	if (!s.jgl_surface()) return 7;
	if (!p) return 3;
	drawing_surface(s).set_palette(p.jgl_palette());
	return 0;
}
uint32_t civ3::engine::surface_set_transparent(Surface s, uint32_t colour, uint32_t mode) {
	if (!s.jgl_surface()) return 7;
	const Clip bounds = drawing_surface(s).bounds();
	return drawing_surface(s).replace_colour(bounds, colour, mode);
}
uint32_t civ3::engine::surface_fill_rect(Surface s, Clip rect, uint32_t colour) {
	return s.jgl_surface() ? drawing_surface(s).fill(rect, colour) : 7;
}
uint32_t civ3::engine::surface_fill(Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t colour) {
	civ3::storage_t<Clip> rect_storage{};
	const Clip rect = civ3::local_view<Clip>(rect_storage);
	rectangle(rect, x, y, width, height);
	return surface_fill_rect(s, rect, colour);
}
void civ3::engine::surface_clear(Surface s, uint32_t colour) {
	if (s.jgl_surface()) drawing_surface(s).fill(Clip::none(), colour);
}
uint32_t civ3::engine::surface_fill_pattern(Surface s, Clip rect, Surface pattern, uint32_t percent, gaddr<const uint8_t> lookup) {
	if (!s.jgl_surface() || !pattern.jgl_surface()) return 7;
	return drawing_surface(s).shade(rect, pattern.jgl_surface().get(), percent, lookup.as<const uint16_t>());
}
void civ3::engine::surface_draw_line(Surface s, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t colour) {
	if (s.jgl_surface()) drawing_surface(s).line(x1, y1, x2, y2, colour, 1);
}
void civ3::engine::surface_hline(Surface s, uint32_t left, uint32_t right, uint32_t y, uint32_t colour) {
	if (s.jgl_surface()) drawing_surface(s).line(left, y, right, y, colour, 1);
}
void civ3::engine::surface_vline(Surface s, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour) {
	if (s.jgl_surface()) drawing_surface(s).line(x, top, x, bottom, colour, 1);
}
void civ3::engine::surface_dotted_hline(Surface s, uint32_t left, uint32_t right, uint32_t y, uint32_t colour) {
	const PixelFormat format = s.jgl_surface() ? drawing_surface(s).format() : PixelFormat(0);
	if (format.bits() == 8) dotted_hline8(s, left, right, y, colour);
	else if (format.bits() == 16) dotted_hline16(s, left, right, y, colour);
}
void civ3::engine::surface_dotted_vline(Surface s, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour) {
	const PixelFormat format = s.jgl_surface() ? drawing_surface(s).format() : PixelFormat(0);
	if (format.bits() == 8) dotted_vline8(s, x, top, bottom, colour);
	else if (format.bits() == 16) dotted_vline16(s, x, top, bottom, colour);
}
// The accessors write AL only (0x00600cb0 and 0x00600cc0).
uint8_t civ3::engine::surface_pixel_format_set(Surface s) {
	return s.pixel_format_set();
}

uint8_t civ3::engine::surface_set_pixel_format_set(Surface s, uint8_t format_set) {
	s.pixel_format_set() = format_set;
	return format_set;
}

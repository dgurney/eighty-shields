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

civ3::Palette civ3::engine::palette_construct(rc::Cpu&, const civ3::Palette p) {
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
CIV3_ADAPTER(palette_construct, civ3::engine::palette_construct);

void civ3::engine::palette_destruct(rc::Cpu& c, Palette p) {
	p.vtable() = CIV3_VTABLE(palette_vtable);
	civ3::direct<civ3::engine::palette_release>(c, p);
}
CIV3_ADAPTER(palette_destruct, civ3::engine::palette_destruct);

// Assignment is empty in the original, including between two live palettes.
void civ3::engine::palette_assign(rc::Cpu&, Palette, Palette) { return; }
CIV3_ADAPTER(palette_assign, civ3::engine::palette_assign);

void civ3::engine::palette_release(rc::Cpu& c, const civ3::Palette p) {
	if (p.jgl_palette() && jgl_object_ptr(c)) {
		jgl_object_ptr(c)->destroy_palette(c, p.jgl_palette());
		p.jgl_palette() = 0;
	}
	for (uint32_t k = 0; k < 5; ++k) {
		const civ3::PaletteEffect effect = p.effects()[k];
		effect.index() = -1;
		if (const FlcAttachment object = *effect.object()) {
			object.delete_owned_object(c, 1);
			effect.object() = nullptr;
		}
		if (const civ3::gaddr<void> buffer = effect.buffer()) {
			civ3::direct<civ3::crt::free>(c, buffer);
			effect.buffer() = nullptr;
		}
		effect.active() = 0;
		effect.running() = 0;
	}
	return;
}
CIV3_ADAPTER(palette_release, civ3::engine::palette_release);

uint32_t civ3::engine::palette_make(rc::Cpu& c, const civ3::Palette p) {
	civ3::direct<palette_release>(c, p);
	p.jgl_palette() = jgl_object_ptr(c)->make_palette(c, p);
	drawing_palette(c, p).initialize(c);
	return 0;
}
CIV3_ADAPTER(palette_make, civ3::engine::palette_make);

uint32_t civ3::engine::palette_present(rc::Cpu& c, const civ3::Palette p) {
	if (p.jgl_palette()) drawing_palette(c, p).present(c);
	return 0;
}
CIV3_ADAPTER(palette_present, civ3::engine::palette_present);

uint32_t civ3::engine::palette_set_quads(rc::Cpu& c, Palette p, BitmapInfo info, uint32_t first, uint32_t count) {
	if (!info) return 3;
	if (!p.jgl_palette()) p.make_palette(c);
	uint8_t entries[256 * 3]{};
	const Bytes colors(c, local_view<uint8_t[256 * 3]>(entries).ptr());
	// BITMAPINFO's BGR quads become jgl's packed RGB triples.
	if (static_cast<int32_t>(first) < static_cast<int32_t>(first + count)) {
		for (uint32_t k = 0; k < count; ++k) {
			const BitmapQuad quad = info.colors()[first + k];
			colors.at<uint8_t>(k * 3) = quad.red();
			colors.at<uint8_t>(k * 3 + 1) = quad.green();
			colors.at<uint8_t>(k * 3 + 2) = quad.blue();
		}
	}
	return drawing_palette(c, p).set_entries_at(c, 0x304, colors.ptr<const uint8_t>(), first, count);
}
CIV3_ADAPTER(palette_set_quads, civ3::engine::palette_set_quads);

uint32_t civ3::engine::surface_set_font(rc::Cpu&, Surface s, DrawingFont font, DrawingFont braces, DrawingFont brackets, DrawingFont link) {
	if (!font) return 3;
	if (font.jgl_font()) s.fonts()[0] = font;
	s.fonts()[1] = braces;
	s.fonts()[2] = brackets;
	s.fonts()[3] = link;
	return 0;
}
CIV3_ADAPTER(surface_set_font, civ3::engine::surface_set_font);

void civ3::engine::surface_set_style0(rc::Cpu&, Surface s, uint32_t colour, uint32_t shadow,
                                      uint32_t dx, uint32_t dy) {
	style(s, 0, colour, shadow, dx, dy);
}
CIV3_ADAPTER(surface_set_style0, civ3::engine::surface_set_style0);

void civ3::engine::surface_set_style_braces(rc::Cpu&, Surface s, uint32_t colour, uint32_t shadow,
                                      uint32_t dx, uint32_t dy) {
	style(s, 1, colour, shadow, dx, dy);
}
CIV3_ADAPTER(surface_set_style_braces, civ3::engine::surface_set_style_braces);

void civ3::engine::surface_set_style_brackets(rc::Cpu&, Surface s, uint32_t colour, uint32_t shadow,
                                      uint32_t dx, uint32_t dy) {
	style(s, 2, colour, shadow, dx, dy);
}
CIV3_ADAPTER(surface_set_style_brackets, civ3::engine::surface_set_style_brackets);

void civ3::engine::surface_set_style1(rc::Cpu&, Surface s, uint32_t colour, uint32_t shadow,
                                      uint32_t dx, uint32_t dy) {
	style(s, 3, colour, shadow, dx, dy);
}
CIV3_ADAPTER(surface_set_style1, civ3::engine::surface_set_style1);

uint32_t civ3::engine::surface_set_clip(rc::Cpu& c, Surface s, Clip clip) {
	return s.jgl_surface() ? drawing_surface(c, s).set_clip(c, clip) : 0x18;
}
CIV3_ADAPTER(surface_set_clip, civ3::engine::surface_set_clip);

uint32_t civ3::engine::surface_set_clip_size(rc::Cpu& c, Surface s, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	civ3::storage_t<Clip> clip_storage{};
	const Clip clip = civ3::local_view<Clip>(clip_storage);
	rectangle(clip, x, y, width, height);
	return civ3::direct_at<surface_set_clip>(c, 0x14, s, clip);
}
CIV3_ADAPTER(surface_set_clip_size, civ3::engine::surface_set_clip_size);

uint32_t civ3::engine::surface_set_palette(rc::Cpu& c, const civ3::Surface s, const civ3::Palette p) {
	if (!s.jgl_surface()) return 7;
	if (!p) return 3;
	drawing_surface(c, s).set_palette(c, p.jgl_palette());
	return 0;
}
CIV3_ADAPTER(surface_set_palette, civ3::engine::surface_set_palette);

uint32_t civ3::engine::surface_set_transparent(rc::Cpu& c, Surface s, uint32_t colour, uint32_t mode) {
	if (!s.jgl_surface()) return 7;
	const Clip bounds = drawing_surface(c, s).bounds(c);
	return drawing_surface(c, s).replace_colour(c, bounds, colour, mode);
}
CIV3_ADAPTER(surface_set_transparent, civ3::engine::surface_set_transparent);

uint32_t civ3::engine::surface_fill_rect(rc::Cpu& c, Surface s, Clip rect, uint32_t colour) {
	return s.jgl_surface() ? drawing_surface(c, s).fill(c, rect, colour) : 7;
}
CIV3_ADAPTER(surface_fill_rect, civ3::engine::surface_fill_rect);

uint32_t civ3::engine::surface_fill(rc::Cpu& c, Surface s, uint32_t x, uint32_t y, uint32_t width,
                                   uint32_t height, uint32_t colour) {
	civ3::storage_t<Clip> rect_storage{};
	const Clip rect = civ3::local_view<Clip>(rect_storage);
	rectangle(rect, x, y, width, height);
	return civ3::direct_at<surface_fill_rect>(c, 0x14, s, rect, colour);
}
CIV3_ADAPTER(surface_fill, civ3::engine::surface_fill);

void civ3::engine::surface_clear(rc::Cpu& c, Surface s, uint32_t colour) {
	if (s.jgl_surface()) drawing_surface(c, s).fill(c, Clip::none(c), colour);
}
CIV3_ADAPTER(surface_clear, civ3::engine::surface_clear);

uint32_t civ3::engine::surface_fill_pattern(rc::Cpu& c, Surface s, Clip rect, Surface pattern,
                                           uint32_t percent, gaddr<const uint8_t> lookup) {
	if (!s.jgl_surface() || !pattern.jgl_surface()) return 7;
	return drawing_surface(c, s).shade(c, rect, pattern.jgl_surface().get(), percent, lookup.as<const uint16_t>());
}
CIV3_ADAPTER(surface_fill_pattern, civ3::engine::surface_fill_pattern);

void civ3::engine::surface_draw_line(rc::Cpu& c, Surface s, uint32_t x1, uint32_t y1, uint32_t x2, uint32_t y2, uint32_t colour) {
	if (s.jgl_surface()) drawing_surface(c, s).line(c, x1, y1, x2, y2, colour, 1);
}
CIV3_ADAPTER(surface_draw_line, civ3::engine::surface_draw_line);

void civ3::engine::surface_hline(rc::Cpu& c, Surface s, uint32_t left, uint32_t right, uint32_t y, uint32_t colour) {
	if (s.jgl_surface()) drawing_surface(c, s).line(c, left, y, right, y, colour, 1);
}
CIV3_ADAPTER(surface_hline, civ3::engine::surface_hline);

void civ3::engine::surface_vline(rc::Cpu& c, Surface s, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour) {
	if (s.jgl_surface()) drawing_surface(c, s).line(c, x, top, x, bottom, colour, 1);
}
CIV3_ADAPTER(surface_vline, civ3::engine::surface_vline);

void civ3::engine::surface_dotted_hline(rc::Cpu& c, Surface s, uint32_t left, uint32_t right, uint32_t y, uint32_t colour) {
	const PixelFormat format = s.jgl_surface() ? drawing_surface(c, s).format(c) : PixelFormat(c, 0);
	if (format.bits() == 8) civ3::direct<dotted_hline8>(c, s, left, right, y, colour);
	else if (format.bits() == 16) civ3::direct<dotted_hline16>(c, s, left, right, y, colour);
}
CIV3_ADAPTER(surface_dotted_hline, civ3::engine::surface_dotted_hline);

void civ3::engine::surface_dotted_vline(rc::Cpu& c, Surface s, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour) {
	const PixelFormat format = s.jgl_surface() ? drawing_surface(c, s).format(c) : PixelFormat(c, 0);
	if (format.bits() == 8) civ3::direct<dotted_vline8>(c, s, x, top, bottom, colour);
	else if (format.bits() == 16) civ3::direct<dotted_vline16>(c, s, x, top, bottom, colour);
}
CIV3_ADAPTER(surface_dotted_vline, civ3::engine::surface_dotted_vline);

// The accessors write AL only (0x00600cb0 and 0x00600cc0).
civ3::ResultInAl civ3::engine::surface_pixel_format_set(rc::Cpu&, Surface s) {
	return {s.pixel_format_set()};
}
CIV3_ADAPTER(surface_pixel_format_set, civ3::engine::surface_pixel_format_set);

civ3::ResultInAl civ3::engine::surface_set_pixel_format_set(rc::Cpu&, Surface s, uint8_t format_set) {
	s.pixel_format_set() = format_set;
	return {format_set};
}
CIV3_ADAPTER(surface_set_pixel_format_set, civ3::engine::surface_set_pixel_format_set);

// Drawing state and the engine's adapters on jgl (docs/re/engine-drawing.md).
#include "civ3/crt/runtime.h"
#include "civ3/engine/drawing.h"
#include "civ3/override.h"

#include <cstring>

namespace {

using civ3::DrawingFont;
using civ3::Palette;
using civ3::Surface;
using civ3::call_method;
using civ3::call_virtual;
using civ3::method_at;
using civ3::virtual_at;

uint32_t jgl(rc::Cpu& c) { return rc::rd32(c.mem, civ3::globals::jgl); }

uint32_t surface_call(rc::Cpu& c, Surface s, uint32_t slot, std::initializer_list<uint32_t> args) {
	return s.jgl_surface() ? call_virtual(c, s.jgl_surface(), slot, args) : 7;
}

void rectangle(rc::Cpu& c, uint32_t at, uint32_t x, uint32_t y, uint32_t width, uint32_t height) {
	const civ3::Clip r(c, at);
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

CIV3_HAND_WRITTEN(palette_release);
CIV3_HAND_WRITTEN(surface_fill_rect);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_hline);
CIV3_HAND_WRITTEN(surface_vline);
CIV3_HAND_WRITTEN(dotted_hline8);
CIV3_HAND_WRITTEN(dotted_hline16);
CIV3_HAND_WRITTEN(dotted_vline8);
CIV3_HAND_WRITTEN(dotted_vline16);

CIV3_THISCALL(palette_construct, 0) {
	const Palette p(c, c.ecx);
	p.vtable() = civ3::globals::palette_vtable;
	p.jgl_palette() = 0;
	for (uint32_t k = 0; k < 5; ++k) {
		const civ3::PaletteEffect effect = p.effects()[k];
		effect.index() = -1;
		effect.object() = 0;
		effect.active() = 0;
		effect.running() = 0;
		effect.buffer() = 0;
	}
	return p.addr;
}

CIV3_THISCALL(palette_destruct, 0) {
	Palette(c, c.ecx).vtable() = civ3::globals::palette_vtable;
	return call_method(c, civ3_palette_release, c.ecx);
}

// Assignment is empty in the original, including between two live palettes.
CIV3_THISCALL(palette_assign, 1) { return c.eax; }

CIV3_THISCALL(palette_release, 0) {
	const Palette p(c, c.ecx);
	if (p.jgl_palette() && jgl(c)) {
		call_virtual(c, jgl(c), 0x90, {p.jgl_palette()});
		p.jgl_palette() = 0;
	}
	for (uint32_t k = 0; k < 5; ++k) {
		const civ3::PaletteEffect effect = p.effects()[k];
		effect.index() = -1;
		if (const uint32_t object = effect.object()) {
			call_virtual(c, object, 0, {1});
			effect.object() = 0;
		}
		if (const uint32_t buffer = effect.buffer()) {
			civ3::direct<civ3::crt::free>(c, buffer);
			effect.buffer() = 0;
		}
		effect.active() = 0;
		effect.running() = 0;
	}
	return c.eax;
}

CIV3_THISCALL(palette_make, 0) {
	const Palette p(c, c.ecx);
	call_method(c, civ3_palette_release, p.addr);
	p.jgl_palette() = call_virtual(c, jgl(c), 0x78, {p.addr});
	call_virtual(c, p.jgl_palette(), 4);
	return 0;
}

CIV3_THISCALL(palette_present, 0) {
	const Palette p(c, c.ecx);
	if (p.jgl_palette()) call_virtual(c, p.jgl_palette(), 0xc);
	return 0;
}

CIV3_THISCALL(palette_set_quads, 3) {
	const Palette p(c, c.ecx);
	const uint32_t info = A(0), first = A(1), count = A(2);
	if (!info) return 3;
	if (!p.jgl_palette()) call_virtual(c, p.addr, Palette::make);
	const uint32_t colors = c.esp - 0x300;
	// BITMAPINFO's BGR quads become jgl's packed RGB triples.
	if (static_cast<int32_t>(first) < static_cast<int32_t>(first + count)) {
		for (uint32_t k = 0; k < count; ++k) {
			const uint32_t src = info + 0x28 + (first + k) * 4;
			rc::wr8(c.mem, colors + k * 3, rc::rd8(c.mem, src + 2));
			rc::wr8(c.mem, colors + k * 3 + 1, rc::rd8(c.mem, src + 1));
			rc::wr8(c.mem, colors + k * 3 + 2, rc::rd8(c.mem, src));
		}
	}
	return virtual_at(c, 0x304, p.jgl_palette(), Palette::jgl_set, {colors, first, count});
}

CIV3_THISCALL(surface_set_font, 4) {
	const Surface s(c, c.ecx);
	const DrawingFont font(c, A(0));
	if (!font) return 3;
	if (font.jgl_font()) s.fonts()[0] = font.addr;
	s.fonts()[1] = A(1);
	s.fonts()[2] = A(2);
	s.fonts()[3] = A(3);
	return 0;
}

CIV3_THISCALL(surface_set_style0, 4) {
	style(Surface(c, c.ecx), 0, A(0), A(1), A(2), A(3));
	return c.eax;
}

CIV3_THISCALL(surface_set_style_braces, 4) {
	style(Surface(c, c.ecx), 1, A(0), A(1), A(2), A(3));
	return c.eax;
}

CIV3_THISCALL(surface_set_style_brackets, 4) {
	style(Surface(c, c.ecx), 2, A(0), A(1), A(2), A(3));
	return c.eax;
}

CIV3_THISCALL(surface_set_style1, 4) {
	style(Surface(c, c.ecx), 3, A(0), A(1), A(2), A(3));
	return c.eax;
}

CIV3_THISCALL(surface_set_clip, 1) {
	const Surface s(c, c.ecx);
	return s.jgl_surface() ? call_virtual(c, s.jgl_surface(), 0x34, {A(0)}) : 0x18;
}

CIV3_THISCALL(surface_set_clip_size, 4) {
	const Surface s(c, c.ecx);
	const uint32_t r = c.esp - 0x10;
	rectangle(c, r, A(0), A(1), A(2), A(3));
	return method_at(c, 0x14, civ3_surface_set_clip, s.addr, {r});
}

CIV3_THISCALL(surface_set_palette, 1) {
	const Surface s(c, c.ecx);
	const Palette p(c, A(0));
	if (!s.jgl_surface()) return 7;
	if (!p) return 3;
	call_virtual(c, s.jgl_surface(), civ3::jgl_surface::set_palette, {p.jgl_palette()});
	return 0;
}

CIV3_THISCALL(surface_set_transparent, 2) {
	const Surface s(c, c.ecx);
	const uint32_t color = A(0), mode = A(1);
	if (!s.jgl_surface()) return 7;
	const uint32_t r = call_virtual(c, s.jgl_surface(), 0xd4);
	return call_virtual(c, s.jgl_surface(), 0x58, {r, color, mode});
}

CIV3_THISCALL(surface_fill_rect, 2) {
	return surface_call(c, Surface(c, c.ecx), 0x44, {A(0), A(1)});
}

CIV3_THISCALL(surface_fill, 5) {
	const uint32_t self = c.ecx, r = c.esp - 0x10, color = A(4);
	rectangle(c, r, A(0), A(1), A(2), A(3));
	return method_at(c, 0x14, civ3_surface_fill_rect, self, {r, color});
}

CIV3_THISCALL(surface_clear, 1) {
	const Surface s(c, c.ecx);
	if (s.jgl_surface()) return call_virtual(c, s.jgl_surface(), 0x44, {0, A(0)});
	return c.eax;
}

CIV3_THISCALL(surface_fill_pattern, 4) {
	const Surface s(c, c.ecx), pattern(c, A(1));
	if (!s.jgl_surface() || !pattern.jgl_surface()) return 7;
	return call_virtual(c, s.jgl_surface(), 0x54, {A(0), pattern.jgl_surface(), A(2), A(3)});
}

CIV3_THISCALL(surface_draw_line, 5) {
	const Surface s(c, c.ecx);
	if (s.jgl_surface()) return call_virtual(c, s.jgl_surface(), 0x64, {A(0), A(1), A(2), A(3), A(4), 1});
	return c.eax;
}

CIV3_THISCALL(surface_hline, 4) {
	const Surface s(c, c.ecx);
	if (s.jgl_surface()) return call_virtual(c, s.jgl_surface(), 0x64, {A(0), A(2), A(1), A(2), A(3), 1});
	return c.eax;
}

CIV3_THISCALL(surface_vline, 4) {
	const Surface s(c, c.ecx);
	if (s.jgl_surface()) return call_virtual(c, s.jgl_surface(), 0x64, {A(0), A(1), A(0), A(2), A(3), 1});
	return c.eax;
}

CIV3_THISCALL(surface_dotted_hline, 4) {
	const Surface s(c, c.ecx);
	const uint32_t a0 = A(0), a1 = A(1), a2 = A(2), a3 = A(3);
	const civ3::PixelFormat format(c, s.jgl_surface() ? call_virtual(c, s.jgl_surface(), civ3::jgl_surface::format) : 0);
	if (format.bits() == 8) return call_method(c, civ3_dotted_hline8, s.addr, {a0, a1, a2, a3});
	if (format.bits() == 16) return call_method(c, civ3_dotted_hline16, s.addr, {a0, a1, a2, a3});
	return c.eax;
}

CIV3_THISCALL(surface_dotted_vline, 4) {
	const Surface s(c, c.ecx);
	const uint32_t a0 = A(0), a1 = A(1), a2 = A(2), a3 = A(3);
	const civ3::PixelFormat format(c, s.jgl_surface() ? call_virtual(c, s.jgl_surface(), civ3::jgl_surface::format) : 0);
	if (format.bits() == 8) return call_method(c, civ3_dotted_vline8, s.addr, {a0, a1, a2, a3});
	if (format.bits() == 16) return call_method(c, civ3_dotted_vline16, s.addr, {a0, a1, a2, a3});
	return c.eax;
}

CIV3_THISCALL(surface_pixel_format_set, 0) {
	return (c.eax & 0xffffff00u) | Surface(c, c.ecx).pixel_format_set();
}

CIV3_THISCALL(surface_set_pixel_format_set, 1) {
	Surface(c, c.ecx).pixel_format_set() = A(0);
	return (c.eax & 0xffffff00u) | (A(0) & 0xff);
}

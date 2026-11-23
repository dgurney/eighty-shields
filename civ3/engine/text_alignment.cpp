// Text boundaries, metrics and alignment on the engine's surfaces.
#include "civ3/engine/drawing.h"
#include "civ3/guest/override.h"

#include <algorithm>
#include <cstring>

CIV3_HAND_WRITTEN(surface_render_text_run);
CIV3_HAND_WRITTEN(surface_text_width_n);
CIV3_HAND_WRITTEN(surface_baseline_height);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(surface_draw_text_centered);
CIV3_HAND_WRITTEN(surface_draw_text_in);
CIV3_HAND_WRITTEN(surface_draw_text_in_rect);
CIV3_HAND_WRITTEN(surface_draw_text_centered_at);
CIV3_HAND_WRITTEN(surface_draw_text_right_in_width);
CIV3_HAND_WRITTEN(surface_draw_text_right);
CIV3_HAND_WRITTEN(surface_draw_text_right_in_rect);
CIV3_HAND_WRITTEN(surface_draw_wrapped_text);
CIV3_HAND_WRITTEN(surface_draw_text_fit);
CIV3_HAND_WRITTEN(surface_draw_text_fit_in_rect);

namespace {
using civ3::DrawingFont;
using civ3::Surface;
using civ3::call_method;

uint32_t scan(rc::Cpu& c, uint32_t text, uint32_t count_at, const char* delimiters) {
	uint32_t left = rc::rd32(c.mem, count_at);
	while (left) {
		const uint8_t ch = rc::rd8(c.mem, text);
		if (ch && std::strchr(delimiters, ch)) break;
		++text;
		--left;
	}
	rc::wr32(c.mem, count_at, left);
	return text;
}

DrawingFont primary_font(rc::Cpu& c, Surface surface) {
	if (!surface.fonts()[0]) surface.fonts()[0] = rc::rd32(c.mem, civ3::globals::default_font);
	return {c, surface.fonts()[0]};
}

bool valid_font(Surface surface) {
	const uint32_t font = surface.fonts()[0];
	return font && DrawingFont(surface.mem, font).jgl_font();
}

int32_t text_count(rc::Cpu& c, uint32_t text, int32_t requested) {
	const int32_t length = static_cast<int32_t>(std::strlen(reinterpret_cast<const char*>(c.mem + text)));
	return std::min(length, requested);
}

uint32_t with_font(rc::Cpu& c, uint32_t font, rc::HostFn draw, std::initializer_list<uint32_t> args) {
	const Surface surface(c, c.ecx);
	uint32_t previous[3];
	for (uint32_t i = 0; i < 3; ++i) previous[i] = surface.fonts()[i];
	if (font && DrawingFont(c, font).jgl_font()) {
		surface.fonts()[0] = font;
		surface.fonts()[1] = 0;
		surface.fonts()[2] = 0;
	}
	const uint32_t result = civ3::method_at(c, 0x10, draw, surface.addr, args);
	for (uint32_t i = 0; i < 3; ++i) surface.fonts()[i] = previous[i];
	return result;
}

enum class Align { left, centered, centered_in_width, right, right_in_width };

uint32_t aligned(rc::Cpu& c, uint32_t text, uint32_t x, uint32_t y, uint32_t width,
                 int32_t requested, Align alignment) {
	const Surface surface(c, c.ecx);
	if (!text) return x;
	if (!valid_font(surface)) return 3;
	const int32_t count = text_count(c, text, requested);
	if (count <= 0) return x;
	if (alignment != Align::left) {
		const int32_t measured = call_method(c, civ3_surface_text_width_n, surface.addr,
		                                      {text, static_cast<uint32_t>(count)});
		switch (alignment) {
		case Align::centered: x -= static_cast<uint32_t>(measured >> 1); break;
		case Align::centered_in_width:
			x += static_cast<uint32_t>(static_cast<int32_t>(width - measured) / 2); break;
		case Align::right: x -= static_cast<uint32_t>(measured); break;
		case Align::right_in_width: x += width - measured; break;
		case Align::left: break;
		}
	}
	return call_method(c, civ3_surface_render_text_run, surface.addr, {text, x, y, static_cast<uint32_t>(count)});
}

uint32_t aligned_in_rect(rc::Cpu& c, uint32_t text, uint32_t rectangle, int32_t requested, bool right) {
	const Surface surface(c, c.ecx);
	if (!text || !rectangle) return 0;
	// The left variant silently ignores an absent font, unlike the right variant.
	if (!valid_font(surface)) return right ? 3 : 0;
	const int32_t count = text_count(c, text, requested);
	if (count <= 0) return 0;
	const civ3::Clip rect(c, rectangle);
	uint32_t x = rect.left();
	if (right) x = static_cast<uint32_t>(rect.right()) - call_method(c, civ3_surface_text_width_n,
		surface.addr, {text, static_cast<uint32_t>(count)});
	const int32_t height = call_method(c, civ3_surface_baseline_height, surface.addr);
	const uint32_t y = static_cast<uint32_t>(rect.top()) +
		static_cast<int32_t>(static_cast<uint32_t>(rect.bottom()) - static_cast<uint32_t>(rect.top()) - height) / 2;
	return call_method(c, civ3_surface_render_text_run, surface.addr, {text, x, y, static_cast<uint32_t>(count)});
}
} // namespace

CIV3_CDECL(text_scan_draw_boundary) { return scan(c, A(0), A(1), "{}[]$~"); }
CIV3_CDECL(text_scan_link_boundary) { return scan(c, A(0), A(1), "{}[]$="); }
CIV3_CDECL(text_scan_dropdown_boundary) { return scan(c, A(0), A(1), "{}[]$=~"); }

CIV3_THISCALL(surface_baseline_height, 0) {
	return static_cast<uint32_t>(primary_font(c, Surface(c, c.ecx)).baseline_height());
}
CIV3_THISCALL(surface_line_height, 0) {
	const DrawingFont font = primary_font(c, Surface(c, c.ecx));
	return font.extra_height() >= 0 ? static_cast<uint32_t>(font.extra_height()) + static_cast<uint32_t>(font.baseline_height())
	                              : static_cast<uint32_t>(font.line_height());
}
CIV3_THISCALL(surface_draw_text, 4) { return aligned(c, A(0), A(1), A(2), 0, A(3), Align::left); }
CIV3_THISCALL(surface_draw_text_centered, 5) { return aligned(c, A(0), A(1), A(2), A(3), A(4), Align::centered_in_width); }
CIV3_THISCALL(surface_draw_text_centered_at, 4) { return aligned(c, A(0), A(1), A(2), 0, A(3), Align::centered); }
CIV3_THISCALL(surface_draw_text_right_in_width, 5) { return aligned(c, A(0), A(1), A(2), A(3), A(4), Align::right_in_width); }
CIV3_THISCALL(surface_draw_text_right, 4) { return aligned(c, A(0), A(1), A(2), 0, A(3), Align::right); }
CIV3_THISCALL(surface_draw_text_left_in_rect, 3) { return aligned_in_rect(c, A(0), A(1), A(2), false); }
CIV3_THISCALL(surface_draw_text_right_in_rect, 3) { return aligned_in_rect(c, A(0), A(1), A(2), true); }

CIV3_THISCALL(surface_draw_text_at, 5) { return with_font(c, A(0), civ3_surface_draw_text, {A(1), A(2), A(3), A(4)}); }
CIV3_THISCALL(surface_draw_text_left_rect_with_font, 4) { return with_font(c, A(0), civ3_surface_draw_text_left_in_rect, {A(1), A(2), A(3)}); }
CIV3_THISCALL(surface_draw_text_centered_in, 6) { return with_font(c, A(0), civ3_surface_draw_text_centered, {A(1), A(2), A(3), A(4), A(5)}); }
CIV3_THISCALL(surface_draw_text_rect_with_font, 4) { return with_font(c, A(0), civ3_surface_draw_text_in_rect, {A(1), A(2), A(3)}); }
CIV3_THISCALL(surface_draw_text_area_with_font, 7) { return with_font(c, A(0), civ3_surface_draw_text_in, {A(1), A(2), A(3), A(4), A(5), A(6)}); }
CIV3_THISCALL(surface_draw_text_centered_at_with_font, 5) { return with_font(c, A(0), civ3_surface_draw_text_centered_at, {A(1), A(2), A(3), A(4)}); }
CIV3_THISCALL(surface_draw_text_right_width_with_font, 6) { return with_font(c, A(0), civ3_surface_draw_text_right_in_width, {A(1), A(2), A(3), A(4), A(5)}); }
CIV3_THISCALL(surface_draw_text_right_with_font, 5) { return with_font(c, A(0), civ3_surface_draw_text_right, {A(1), A(2), A(3), A(4)}); }
CIV3_THISCALL(surface_draw_text_right_rect_with_font, 4) { return with_font(c, A(0), civ3_surface_draw_text_right_in_rect, {A(1), A(2), A(3)}); }
CIV3_THISCALL(surface_draw_wrapped_text_with_font, 3) { return with_font(c, A(0), civ3_surface_draw_wrapped_text, {A(1), A(2), 0, 0}); }
CIV3_THISCALL(surface_draw_text_lines, 5) { return with_font(c, A(0), civ3_surface_draw_text_fit, {A(1), A(2), A(3), A(4)}); }
CIV3_THISCALL(surface_draw_text_fit_rect_with_font, 3) { return with_font(c, A(0), civ3_surface_draw_text_fit_in_rect, {A(1), A(2)}); }

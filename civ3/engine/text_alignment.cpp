// Text boundaries, metrics and alignment on the engine's surfaces.
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/text_run.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

#include <algorithm>
#include <string_view>

namespace {
using civ3::Bytes;
using civ3::Clip;
using civ3::DrawingFont;
using civ3::gaddr;
using civ3::Local;
using civ3::Surface;
namespace engine = civ3::engine;

gaddr<const char> scan(rc::Cpu& c, gaddr<const char> text, gaddr<uint32_t> count_at,
                      std::string_view delimiters) {
	const Local<uint32_t> count = civ3::deref(c, count_at);
	uint32_t left = count;
	Bytes at(c, text);
	while (left) {
		const uint8_t ch = at.at<uint8_t>(0);
		if (ch && delimiters.find(static_cast<char>(ch)) != std::string_view::npos) break;
		at = at + 1;
		--left;
	}
	count.set(left);
	return at.ptr<const char>();
}

DrawingFont primary_font(rc::Cpu& c, Surface surface) {
	if (!surface.fonts()[0]) surface.fonts()[0] = civ3::default_font_ptr(c).get();
	return {c, surface.fonts()[0]};
}

bool valid_font(rc::Cpu& c, Surface surface) {
	const DrawingFont font(c, surface.fonts()[0]);
	return font && font.jgl_font();
}

int32_t text_count(rc::Cpu& c, gaddr<const char> text, int32_t requested) {
	const int32_t length = static_cast<int32_t>(Bytes(c, text).str().size());
	return std::min(length, requested);
}

template <auto Draw, class... Args>
uint32_t with_font(rc::Cpu& c, Surface surface, DrawingFont font, Args... args) {
	gaddr<DrawingFont> previous[3];
	for (uint32_t i = 0; i < 3; ++i) previous[i] = surface.fonts()[i].get();
	if (font && font.jgl_font()) {
		surface.fonts()[0] = font;
		surface.fonts()[1] = nullptr;
		surface.fonts()[2] = nullptr;
	}
	const uint32_t result = civ3::direct_at<Draw>(c, 0x10, surface, args...);
	for (uint32_t i = 0; i < 3; ++i) surface.fonts()[i] = previous[i];
	return result;
}

enum class Align { left, centered, centered_in_width, right, right_in_width };

uint32_t aligned(rc::Cpu& c, Surface surface, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width,
                 int32_t requested, Align alignment) {
	if (!text) return x;
	if (!valid_font(c, surface)) return 3;
	const int32_t count = text_count(c, text, requested);
	if (count <= 0) return x;
	if (alignment != Align::left) {
		const int32_t measured = civ3::direct<engine::surface_text_width_n>(c, surface, text, count);
		switch (alignment) {
		case Align::centered: x -= static_cast<uint32_t>(measured >> 1); break;
		case Align::centered_in_width:
			x += static_cast<uint32_t>(static_cast<int32_t>(width - measured) / 2); break;
		case Align::right: x -= static_cast<uint32_t>(measured); break;
		case Align::right_in_width: x += width - measured; break;
		case Align::left: break;
		}
	}
	return civ3::direct<engine::surface_render_text_run>(c, surface, text, x, y, count);
}

uint32_t aligned_in_rect(rc::Cpu& c, Surface surface, gaddr<const char> text, Clip rect,
                         int32_t requested, bool right) {
	if (!text || !rect) return 0;
	// The right variant reports a missing font (0x005ff530).
	if (!valid_font(c, surface)) return right ? 3 : 0;
	const int32_t count = text_count(c, text, requested);
	if (count <= 0) return 0;
	uint32_t x = rect.left();
	if (right) x = static_cast<uint32_t>(rect.right()) -
	               civ3::direct<engine::surface_text_width_n>(c, surface, text, count);
	const int32_t height = civ3::direct<engine::surface_baseline_height>(c, surface);
	const uint32_t y = static_cast<uint32_t>(rect.top()) +
		static_cast<int32_t>(static_cast<uint32_t>(rect.bottom()) - static_cast<uint32_t>(rect.top()) - height) / 2;
	return civ3::direct<engine::surface_render_text_run>(c, surface, text, x, y, count);
}
} // namespace

civ3::gaddr<const char> civ3::engine::text_scan_draw_boundary(rc::Cpu& c, gaddr<const char> text, gaddr<uint32_t> left) {
	return scan(c, text, left, "{}[]$~");
}
CIV3_ADAPTER(text_scan_draw_boundary, civ3::engine::text_scan_draw_boundary);

civ3::gaddr<const char> civ3::engine::text_scan_link_boundary(rc::Cpu& c, gaddr<const char> text, gaddr<uint32_t> left) {
	return scan(c, text, left, "{}[]$=");
}
CIV3_ADAPTER(text_scan_link_boundary, civ3::engine::text_scan_link_boundary);

civ3::gaddr<const char> civ3::engine::text_scan_dropdown_boundary(rc::Cpu& c, gaddr<const char> text, gaddr<uint32_t> left) {
	return scan(c, text, left, "{}[]$=~");
}
CIV3_ADAPTER(text_scan_dropdown_boundary, civ3::engine::text_scan_dropdown_boundary);

uint32_t civ3::engine::surface_baseline_height(rc::Cpu& c, Surface self) {
	return static_cast<uint32_t>(primary_font(c, self).baseline_height());
}
CIV3_ADAPTER(surface_baseline_height, civ3::engine::surface_baseline_height);

uint32_t civ3::engine::surface_line_height(rc::Cpu& c, Surface self) {
	const DrawingFont font = primary_font(c, self);
	return font.extra_height() >= 0 ? static_cast<uint32_t>(font.extra_height()) + static_cast<uint32_t>(font.baseline_height())
	                              : static_cast<uint32_t>(font.line_height());
}
CIV3_ADAPTER(surface_line_height, civ3::engine::surface_line_height);

uint32_t civ3::engine::surface_draw_text(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return aligned(c, self, text, x, y, 0, length, Align::left);
}
CIV3_ADAPTER(surface_draw_text, civ3::engine::surface_draw_text);

uint32_t civ3::engine::surface_draw_text_centered(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length) {
	return aligned(c, self, text, x, y, width, length, Align::centered_in_width);
}
CIV3_ADAPTER(surface_draw_text_centered, civ3::engine::surface_draw_text_centered);

uint32_t civ3::engine::surface_draw_text_centered_at(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return aligned(c, self, text, x, y, 0, length, Align::centered);
}
CIV3_ADAPTER(surface_draw_text_centered_at, civ3::engine::surface_draw_text_centered_at);

uint32_t civ3::engine::surface_draw_text_right_in_width(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length) {
	return aligned(c, self, text, x, y, width, length, Align::right_in_width);
}
CIV3_ADAPTER(surface_draw_text_right_in_width, civ3::engine::surface_draw_text_right_in_width);

uint32_t civ3::engine::surface_draw_text_right(rc::Cpu& c, Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return aligned(c, self, text, x, y, 0, length, Align::right);
}
CIV3_ADAPTER(surface_draw_text_right, civ3::engine::surface_draw_text_right);

uint32_t civ3::engine::surface_draw_text_left_in_rect(rc::Cpu& c, Surface self, gaddr<const char> text, Clip rect, int32_t length) {
	return aligned_in_rect(c, self, text, rect, length, false);
}
CIV3_ADAPTER(surface_draw_text_left_in_rect, civ3::engine::surface_draw_text_left_in_rect);

uint32_t civ3::engine::surface_draw_text_right_in_rect(rc::Cpu& c, Surface self, gaddr<const char> text, Clip rect, int32_t length) {
	return aligned_in_rect(c, self, text, rect, length, true);
}
CIV3_ADAPTER(surface_draw_text_right_in_rect, civ3::engine::surface_draw_text_right_in_rect);

uint32_t civ3::engine::surface_draw_text_at(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return with_font<surface_draw_text>(c, self, font, text, x, y, length);
}
CIV3_ADAPTER(surface_draw_text_at, civ3::engine::surface_draw_text_at);

uint32_t civ3::engine::surface_draw_text_left_rect_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length) {
	return with_font<surface_draw_text_left_in_rect>(c, self, font, text, rect, length);
}
CIV3_ADAPTER(surface_draw_text_left_rect_with_font, civ3::engine::surface_draw_text_left_rect_with_font);

uint32_t civ3::engine::surface_draw_text_centered_in(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length) {
	return with_font<surface_draw_text_centered>(c, self, font, text, x, y, width, length);
}
CIV3_ADAPTER(surface_draw_text_centered_in, civ3::engine::surface_draw_text_centered_in);

uint32_t civ3::engine::surface_draw_text_rect_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length) {
	return with_font<surface_draw_text_in_rect>(c, self, font, text, rect, length);
}
CIV3_ADAPTER(surface_draw_text_rect_with_font, civ3::engine::surface_draw_text_rect_with_font);

uint32_t civ3::engine::surface_draw_text_area_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, uint32_t height, int32_t length) {
	return with_font<surface_draw_text_in>(c, self, font, text, x, y, width, height, length);
}
CIV3_ADAPTER(surface_draw_text_area_with_font, civ3::engine::surface_draw_text_area_with_font);

uint32_t civ3::engine::surface_draw_text_centered_at_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return with_font<surface_draw_text_centered_at>(c, self, font, text, x, y, length);
}
CIV3_ADAPTER(surface_draw_text_centered_at_with_font, civ3::engine::surface_draw_text_centered_at_with_font);

uint32_t civ3::engine::surface_draw_text_right_width_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length) {
	return with_font<surface_draw_text_right_in_width>(c, self, font, text, x, y, width, length);
}
CIV3_ADAPTER(surface_draw_text_right_width_with_font, civ3::engine::surface_draw_text_right_width_with_font);

uint32_t civ3::engine::surface_draw_text_right_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return with_font<surface_draw_text_right>(c, self, font, text, x, y, length);
}
CIV3_ADAPTER(surface_draw_text_right_with_font, civ3::engine::surface_draw_text_right_with_font);

uint32_t civ3::engine::surface_draw_text_right_rect_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length) {
	return with_font<surface_draw_text_right_in_rect>(c, self, font, text, rect, length);
}
CIV3_ADAPTER(surface_draw_text_right_rect_with_font, civ3::engine::surface_draw_text_right_rect_with_font);

uint32_t civ3::engine::surface_draw_wrapped_text_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, Clip rect) {
	return with_font<surface_draw_wrapped_text>(c, self, font, text, rect, gaddr<gaddr<const char>>(nullptr), gaddr<uint32_t>(nullptr));
}
CIV3_ADAPTER(surface_draw_wrapped_text_with_font, civ3::engine::surface_draw_wrapped_text_with_font);

uint32_t civ3::engine::surface_draw_text_lines(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, int32_t x, int32_t y, int32_t width) {
	return with_font<surface_draw_text_fit>(c, self, font, text, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width));
}
CIV3_ADAPTER(surface_draw_text_lines, civ3::engine::surface_draw_text_lines);

uint32_t civ3::engine::surface_draw_text_fit_rect_with_font(rc::Cpu& c, Surface self, DrawingFont font, gaddr<const char> text, Clip rect) {
	return with_font<surface_draw_text_fit_in_rect>(c, self, font, text, rect);
}
CIV3_ADAPTER(surface_draw_text_fit_rect_with_font, civ3::engine::surface_draw_text_fit_rect_with_font);

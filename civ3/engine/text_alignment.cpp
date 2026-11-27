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

gaddr<const char> scan(gaddr<const char> text, gaddr<uint32_t> count_at, std::string_view delimiters) {
	const Local<uint32_t> count = civ3::deref(count_at);
	uint32_t left = count;
	Bytes at(text);
	while (left) {
		const uint8_t ch = at.at<uint8_t>(0);
		if (ch && delimiters.find(static_cast<char>(ch)) != std::string_view::npos) break;
		at = at + 1;
		--left;
	}
	count.set(left);
	return at.ptr<const char>();
}

DrawingFont primary_font(Surface surface) {
	if (!surface.fonts()[0]) surface.fonts()[0] = civ3::default_font_ptr().get();
	return {surface.fonts()[0]};
}

bool valid_font(Surface surface) {
	const DrawingFont font(surface.fonts()[0]);
	return font && font.jgl_font();
}

int32_t text_count(gaddr<const char> text, int32_t requested) {
	const int32_t length = static_cast<int32_t>(Bytes(text).str().size());
	return std::min(length, requested);
}

template <auto Draw, class... Args>
uint32_t with_font(Surface surface, DrawingFont font, Args... args) {
	gaddr<DrawingFont> previous[3];
	for (uint32_t i = 0; i < 3; ++i) previous[i] = surface.fonts()[i].get();
	if (font && font.jgl_font()) {
		surface.fonts()[0] = font;
		surface.fonts()[1] = nullptr;
		surface.fonts()[2] = nullptr;
	}
	const uint32_t result = Draw(surface, args...);
	for (uint32_t i = 0; i < 3; ++i) surface.fonts()[i] = previous[i];
	return result;
}

enum class Align { left, centered, centered_in_width, right, right_in_width };

uint32_t aligned(Surface surface, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t requested, Align alignment) {
	if (!text) return x;
	if (!valid_font(surface)) return 3;
	const int32_t count = text_count(text, requested);
	if (count <= 0) return x;
	if (alignment != Align::left) {
		const int32_t measured = engine::surface_text_width_n(surface, text, count);
		switch (alignment) {
		case Align::centered: x -= static_cast<uint32_t>(measured >> 1); break;
		case Align::centered_in_width:
			x += static_cast<uint32_t>(static_cast<int32_t>(width - measured) / 2); break;
		case Align::right: x -= static_cast<uint32_t>(measured); break;
		case Align::right_in_width: x += width - measured; break;
		case Align::left: break;
		}
	}
	return engine::surface_render_text_run(surface, text, x, y, count);
}

uint32_t aligned_in_rect(Surface surface, gaddr<const char> text, Clip rect, int32_t requested, bool right) {
	if (!text || !rect) return 0;
	// The right variant reports a missing font (0x005ff530).
	if (!valid_font(surface)) return right ? 3 : 0;
	const int32_t count = text_count(text, requested);
	if (count <= 0) return 0;
	uint32_t x = rect.left();
	if (right) x = static_cast<uint32_t>(rect.right()) -
	               engine::surface_text_width_n(surface, text, count);
	const int32_t height = engine::surface_baseline_height(surface);
	const uint32_t y = static_cast<uint32_t>(rect.top()) +
		static_cast<int32_t>(static_cast<uint32_t>(rect.bottom()) - static_cast<uint32_t>(rect.top()) - height) / 2;
	return engine::surface_render_text_run(surface, text, x, y, count);
}
} // namespace

civ3::gaddr<const char> civ3::engine::text_scan_draw_boundary(gaddr<const char> text, gaddr<uint32_t> left) {
	return scan(text, left, "{}[]$~");
}
civ3::gaddr<const char> civ3::engine::text_scan_link_boundary(gaddr<const char> text, gaddr<uint32_t> left) {
	return scan(text, left, "{}[]$=");
}
civ3::gaddr<const char> civ3::engine::text_scan_dropdown_boundary(gaddr<const char> text, gaddr<uint32_t> left) {
	return scan(text, left, "{}[]$=~");
}
uint32_t civ3::engine::surface_baseline_height(Surface self) {
	return static_cast<uint32_t>(primary_font(self).baseline_height());
}
uint32_t civ3::engine::surface_line_height(Surface self) {
	const DrawingFont font = primary_font(self);
	return font.extra_height() >= 0 ? static_cast<uint32_t>(font.extra_height()) + static_cast<uint32_t>(font.baseline_height())
	                              : static_cast<uint32_t>(font.line_height());
}
uint32_t civ3::engine::surface_draw_text(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return aligned(self, text, x, y, 0, length, Align::left);
}
uint32_t civ3::engine::surface_draw_text_centered(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length) {
	return aligned(self, text, x, y, width, length, Align::centered_in_width);
}
uint32_t civ3::engine::surface_draw_text_centered_at(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return aligned(self, text, x, y, 0, length, Align::centered);
}
uint32_t civ3::engine::surface_draw_text_right_in_width(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length) {
	return aligned(self, text, x, y, width, length, Align::right_in_width);
}
uint32_t civ3::engine::surface_draw_text_right(Surface self, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return aligned(self, text, x, y, 0, length, Align::right);
}
uint32_t civ3::engine::surface_draw_text_left_in_rect(Surface self, gaddr<const char> text, Clip rect, int32_t length) {
	return aligned_in_rect(self, text, rect, length, false);
}
uint32_t civ3::engine::surface_draw_text_right_in_rect(Surface self, gaddr<const char> text, Clip rect, int32_t length) {
	return aligned_in_rect(self, text, rect, length, true);
}
uint32_t civ3::engine::surface_draw_text_at(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return with_font<surface_draw_text>(self, font, text, x, y, length);
}
uint32_t civ3::engine::surface_draw_text_left_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length) {
	return with_font<surface_draw_text_left_in_rect>(self, font, text, rect, length);
}
uint32_t civ3::engine::surface_draw_text_centered_in(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length) {
	return with_font<surface_draw_text_centered>(self, font, text, x, y, width, length);
}
uint32_t civ3::engine::surface_draw_text_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length) {
	return with_font<surface_draw_text_in_rect>(self, font, text, rect, length);
}
uint32_t civ3::engine::surface_draw_text_area_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, uint32_t height, int32_t length) {
	return with_font<surface_draw_text_in>(self, font, text, x, y, width, height, length);
}
uint32_t civ3::engine::surface_draw_text_centered_at_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return with_font<surface_draw_text_centered_at>(self, font, text, x, y, length);
}
uint32_t civ3::engine::surface_draw_text_right_width_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, uint32_t width, int32_t length) {
	return with_font<surface_draw_text_right_in_width>(self, font, text, x, y, width, length);
}
uint32_t civ3::engine::surface_draw_text_right_with_font(Surface self, DrawingFont font, gaddr<const char> text, uint32_t x, uint32_t y, int32_t length) {
	return with_font<surface_draw_text_right>(self, font, text, x, y, length);
}
uint32_t civ3::engine::surface_draw_text_right_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect, int32_t length) {
	return with_font<surface_draw_text_right_in_rect>(self, font, text, rect, length);
}
uint32_t civ3::engine::surface_draw_wrapped_text_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect) {
	return with_font<surface_draw_wrapped_text>(self, font, text, rect, gaddr<gaddr<const char>>(nullptr), gaddr<uint32_t>(nullptr));
}
uint32_t civ3::engine::surface_draw_text_lines(Surface self, DrawingFont font, gaddr<const char> text, int32_t x, int32_t y, int32_t width) {
	return with_font<surface_draw_text_fit>(self, font, text, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width));
}
uint32_t civ3::engine::surface_draw_text_fit_rect_with_font(Surface self, DrawingFont font, gaddr<const char> text, Clip rect) {
	return with_font<surface_draw_text_fit_in_rect>(self, font, text, rect);
}

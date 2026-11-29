// Shared text and drawing helpers for domestic and cultural advisor screens.
#pragma once

#include "civ3/ui/ui_styles.h"
#include "civ3/engine/state.h"
#include "civ3/engine/files.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/game/city.h"
#include "civ3/game/state.h"
#include "civ3/text.h"

#include <charconv>

namespace civ3::ui::advisor_text {

inline void temp_clear() { civ3::temp_str()[0] = 0; }
inline void temp_append(const char* s) { civ3::temp_str().append(s); }
inline void temp_append_at(gaddr<char> s) { civ3::temp_str().append(cstr::view(chars(s))); }

inline void temp_append_int(int32_t v) {
	char s[12];
	*std::to_chars(s, s + 11, v).ptr = 0;
	temp_append(s);
}

inline DrawingFont font(uint32_t size) { return civ3::ui::font_get(size, 0); }

// RGB555 color without shadow (IsRGB565 always returns 0).
inline void style(Surface surface, uint32_t rgb) {
	engine::surface_set_style0(surface, rgb, ~0u, 2, 2);
}

constexpr uint32_t black = 0x80000000;

inline void style_black(Surface surface) { style(surface, black); }

inline void set_font(Surface surface, DrawingFont f) {
	engine::surface_set_font(surface, f, DrawingFont(0), DrawingFont(0), DrawingFont(0));
}

inline void draw_temp_at(Surface surface, DrawingFont f, int32_t x, int32_t y) {
	engine::surface_draw_text_at(surface, f, civ3::temp_str().ptr().as<const char>(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<int32_t>(civ3::temp_str().size()));
}

inline void draw_temp_centered(Surface surface, DrawingFont f, int32_t x, int32_t y, int32_t width) {
	engine::surface_draw_text_centered_in(surface, f, civ3::temp_str().ptr().as<const char>(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width), static_cast<int32_t>(civ3::temp_str().size()));
}

// Truncates temp_str to fit `width`, preserving the original's 4-byte step.
inline void fit_by_font(DrawingFont f, int32_t width) {
	while (static_cast<int32_t>(engine::font_text_width(f, civ3::temp_str().ptr())) > width) {
		civ3::temp_str().data()[static_cast<int32_t>(civ3::temp_str().size()) - 4] = 0;
		temp_append("...");
	}
}

inline void fit_by_surface(Surface surface, int32_t width) {
	if (static_cast<int32_t>(engine::surface_text_width(surface, civ3::temp_str().ptr().as<const char>())) <= width) return;
	int32_t end = static_cast<int32_t>(civ3::temp_str().size());
	do {
		civ3::temp_str().data()[end--] = 0;
	} while (static_cast<int32_t>(engine::surface_text_width(surface, civ3::temp_str().ptr().as<const char>())) > width);
	temp_append("...");
}

inline void fit_cutting(gaddr<char> text, Surface surface, int32_t width) {
	const auto wider = [&] { return static_cast<int32_t>(engine::surface_text_width(surface, gaddr<const char>(text))) > width; };
	if (!wider()) return;
	char* const buffer = chars(text);
	int32_t end = static_cast<int32_t>(std::strlen(buffer)) - 1;
	if (wider()) {
		do {
			buffer[end--] = 0;
		} while (wider());
	}
	cstr::append(buffer, "...");
}

inline City city_at(int32_t id) {
	return the_city_list().at_address<City>(the_city_list().object(id));
}

} // namespace civ3::ui::advisor_text

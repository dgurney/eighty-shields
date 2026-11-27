// What the domestic and cultural advisors' screens share in drawing: the
// text they build in the global temp_str, the palette's choice of a colour by
// the display's mode, and the city list's slots.
#pragma once

#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/game/city.h"
#include "civ3/guest/bytes.h"

#include <charconv>

namespace civ3::ui::advisor_text {

inline void temp_clear() { civ3::temp_str().bytes()[0] = 0; }
inline uint32_t temp_length() { return static_cast<uint32_t>(civ3::bytes_of(civ3::temp_str()).str().size()); }
inline void temp_append(const char* s) { civ3::bytes_of(civ3::temp_str()).strcat(s); }
inline void temp_append_at(gaddr<char> s) { civ3::bytes_of(civ3::temp_str()).strcat(Bytes(s)); }

// _itoa in decimal, appended.
inline void temp_append_int(int32_t v) {
	char s[12];
	*std::to_chars(s, s + 11, v).ptr = 0;
	temp_append(s);
}

inline DrawingFont font(uint32_t size) { return civ3::ui::font_get(size, 0); }

// The colour text and lines take next, with no shadow. The advisors'
// colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4) for
// each, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
inline void style(Surface surface, uint32_t rgb) {
	engine::surface_set_style0(surface, rgb, ~0u, 2, 2);
}

constexpr uint32_t black = 0x80000000;

inline void style_black(Surface surface) { style(surface, black); }

inline void set_font(Surface surface, DrawingFont f) {
	engine::surface_set_font(surface, f, DrawingFont(0), DrawingFont(0), DrawingFont(0));
}

// temp_str at (x, y), with its length.
inline void draw_temp_at(Surface surface, DrawingFont f, int32_t x, int32_t y) {
	engine::surface_draw_text_at(surface, f, civ3::temp_str().ptr().as<const char>(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<int32_t>(temp_length()));
}

// temp_str centred in a width from (x, y).
inline void draw_temp_centered(Surface surface, DrawingFont f, int32_t x, int32_t y, int32_t width) {
	engine::surface_draw_text_centered_in(surface, f, civ3::temp_str().ptr().as<const char>(), static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width), static_cast<int32_t>(temp_length()));
}

// temp_str cut to a width by the font: four of its bytes off at a time, then
// "...". A text under four bytes reaches before the buffer, as the original's.
inline void fit_by_font(DrawingFont f, int32_t width) {
	while (static_cast<int32_t>(engine::font_text_width(f, civ3::temp_str().ptr())) > width) {
		civ3::temp_str().bytes()[temp_length() - 4] = 0;
		temp_append("...");
	}
}

// temp_str cut by the surface's font a byte at a time to fit a width, then
// "...", if it didn't.
inline void fit_by_surface(Surface surface, int32_t width) {
	if (static_cast<int32_t>(engine::surface_text_width(surface, civ3::temp_str().ptr().as<const char>())) <= width) return;
	uint32_t end = temp_length();
	do {
		civ3::temp_str().bytes()[end--] = 0;
	} while (static_cast<int32_t>(engine::surface_text_width(surface, civ3::temp_str().ptr().as<const char>())) > width);
	temp_append("...");
}

// A text cut to a width by the surface's font: if it is too wide, measured
// again, then cut a byte at a time while it stays so, and "..." after it. The
// measuring goes below `depth`, for a text in the caller's frame.
inline void fit_cutting(gaddr<char> text, Surface surface, int32_t width) {
	const auto wider = [&] { return static_cast<int32_t>(engine::surface_text_width(surface, gaddr<const char>(text))) > width; };
	if (!wider()) return;
	const Bytes buffer(text);
	uint32_t end = static_cast<uint32_t>(buffer.str().size()) - 1;
	if (wider()) {
		do {
			(buffer + end--).fill(0, 1);
		} while (wider());
	}
	buffer.strcat("...");
}

// The city a slot of the list holds: the object, or 0 for an id it hasn't.
inline City city_at(int32_t id) {
	return the_city_list().at_address<City>(the_city_list().object(id));
}

} // namespace civ3::ui::advisor_text

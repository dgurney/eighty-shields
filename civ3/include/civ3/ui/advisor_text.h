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

inline void temp_clear(rc::Cpu& c) { civ3::temp_str(c).bytes()[0] = 0; }
inline uint32_t temp_length(const rc::Cpu& c) { return static_cast<uint32_t>(civ3::bytes_of(civ3::temp_str(c)).str().size()); }
inline void temp_append(rc::Cpu& c, const char* s) { civ3::bytes_of(civ3::temp_str(c)).strcat(s); }
inline void temp_append_at(rc::Cpu& c, gaddr<char> s) { civ3::bytes_of(civ3::temp_str(c)).strcat(Bytes(c, s)); }

// _itoa in decimal, appended.
inline void temp_append_int(rc::Cpu& c, int32_t v) {
	char s[12];
	*std::to_chars(s, s + 11, v).ptr = 0;
	temp_append(c, s);
}

inline DrawingFont font(rc::Cpu& c, uint32_t size) { return civ3::ui::font_get_at(c, 0, size, 0, 0); }

// The colour text and lines take next, with no shadow. The advisors'
// colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4) for
// each, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
inline void style(rc::Cpu& c, Surface surface, uint32_t rgb) {
	direct<engine::surface_set_style0>(c, surface, rgb, ~0u, 2, 2);
}

constexpr uint32_t black = 0x80000000;

inline void style_black(rc::Cpu& c, Surface surface) { style(c, surface, black); }

inline void set_font(rc::Cpu& c, Surface surface, DrawingFont f) {
	direct<engine::surface_set_font>(c, surface, f,
	                               DrawingFont(c, 0), DrawingFont(c, 0), DrawingFont(c, 0));
}

// temp_str at (x, y), with its length.
inline void draw_temp_at(rc::Cpu& c, Surface surface, DrawingFont f, int32_t x, int32_t y) {
	direct<engine::surface_draw_text_at>(c, surface, f,
	                                  civ3::temp_str(c).ptr().as<const char>(), static_cast<uint32_t>(x),
	                                  static_cast<uint32_t>(y), static_cast<int32_t>(temp_length(c)));
}

// temp_str centred in a width from (x, y).
inline void draw_temp_centered(rc::Cpu& c, Surface surface, DrawingFont f, int32_t x, int32_t y, int32_t width) {
	direct<engine::surface_draw_text_centered_in>(c, surface, f,
	                                           civ3::temp_str(c).ptr().as<const char>(), static_cast<uint32_t>(x),
	                                           static_cast<uint32_t>(y), static_cast<uint32_t>(width),
	                                           static_cast<int32_t>(temp_length(c)));
}

// temp_str cut to a width by the font: four of its bytes off at a time, then
// "...". A text under four bytes reaches before the buffer, as the original's.
inline void fit_by_font(rc::Cpu& c, DrawingFont f, int32_t width) {
	while (static_cast<int32_t>(direct<engine::font_text_width>(c, f, civ3::temp_str(c).ptr())) > width) {
		civ3::temp_str(c).bytes()[temp_length(c) - 4] = 0;
		temp_append(c, "...");
	}
}

// temp_str cut by the surface's font a byte at a time to fit a width, then
// "...", if it didn't.
inline void fit_by_surface(rc::Cpu& c, Surface surface, int32_t width) {
	if (static_cast<int32_t>(direct<engine::surface_text_width>(c, surface, civ3::temp_str(c).ptr().as<const char>())) <= width) return;
	uint32_t end = temp_length(c);
	do {
		civ3::temp_str(c).bytes()[end--] = 0;
	} while (static_cast<int32_t>(direct<engine::surface_text_width>(c, surface, civ3::temp_str(c).ptr().as<const char>())) > width);
	temp_append(c, "...");
}

// A text cut to a width by the surface's font: if it is too wide, measured
// again, then cut a byte at a time while it stays so, and "..." after it. The
// measuring goes below `depth`, for a text in the caller's frame.
inline void fit_cutting(rc::Cpu& c, uint32_t depth, gaddr<char> text, Surface surface, int32_t width) {
	const auto wider = [&] { return static_cast<int32_t>(direct_at<engine::surface_text_width>(c, depth, surface, gaddr<const char>(text))) > width; };
	if (!wider()) return;
	const Bytes buffer(c, text);
	uint32_t end = static_cast<uint32_t>(buffer.str().size()) - 1;
	if (wider()) {
		do {
			(buffer + end--).fill(0, 1);
		} while (wider());
	}
	buffer.strcat("...");
}

// The city a slot of the list holds: the object, or 0 for an id it hasn't.
inline City city_at(const rc::Cpu& c, int32_t id) {
	return the_city_list(c).at_address<City>(the_city_list(c).object(id));
}

} // namespace civ3::ui::advisor_text

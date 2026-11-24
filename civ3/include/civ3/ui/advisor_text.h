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
inline uint32_t temp_length(const rc::Cpu& c) { return static_cast<uint32_t>(Bytes(c, civ3::temp_str(c).addr).str().size()); }
inline void temp_append(rc::Cpu& c, const char* s) { Bytes(c, civ3::temp_str(c).addr).strcat(s); }
inline void temp_append_at(rc::Cpu& c, uint32_t s) { Bytes(c, civ3::temp_str(c).addr).strcat(Bytes(c, s)); }

// _itoa in decimal, appended.
inline void temp_append_int(rc::Cpu& c, int32_t v) {
	char s[12];
	*std::to_chars(s, s + 11, v).ptr = 0;
	temp_append(c, s);
}

inline uint32_t font(rc::Cpu& c, uint32_t size) { return civ3::ui::font_get_at(c, 0, size, 0, 0).addr; }

// The colour text and lines take next, with no shadow. The advisors'
// colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4) for
// each, which answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
inline void style(rc::Cpu& c, uint32_t surface, uint32_t rgb) {
	direct<engine::surface_set_style0>(c, Surface(c, surface), rgb, ~0u, 2, 2);
}

constexpr uint32_t black = 0x80000000;

inline void style_black(rc::Cpu& c, uint32_t surface) { style(c, surface, black); }

inline void set_font(rc::Cpu& c, uint32_t surface, uint32_t f) {
	direct<engine::surface_set_font>(c, Surface(c, surface), DrawingFont(c, f),
	                               DrawingFont(c, 0), DrawingFont(c, 0), DrawingFont(c, 0));
}

// temp_str at (x, y), with its length.
inline void draw_temp_at(rc::Cpu& c, uint32_t surface, uint32_t f, int32_t x, int32_t y) {
	direct<engine::surface_draw_text_at>(c, Surface(c, surface), DrawingFont(c, f),
	                                  gaddr<const char>(civ3::temp_str(c).addr), static_cast<uint32_t>(x),
	                                  static_cast<uint32_t>(y), static_cast<int32_t>(temp_length(c)));
}

// temp_str centred in a width from (x, y).
inline void draw_temp_centered(rc::Cpu& c, uint32_t surface, uint32_t f, int32_t x, int32_t y, int32_t width) {
	direct<engine::surface_draw_text_centered_in>(c, Surface(c, surface), DrawingFont(c, f),
	                                           gaddr<const char>(civ3::temp_str(c).addr), static_cast<uint32_t>(x),
	                                           static_cast<uint32_t>(y), static_cast<uint32_t>(width),
	                                           static_cast<int32_t>(temp_length(c)));
}

// temp_str cut to a width by the font: four of its bytes off at a time, then
// "...". A text under four bytes reaches before the buffer, as the original's.
inline void fit_by_font(rc::Cpu& c, uint32_t f, int32_t width) {
	while (static_cast<int32_t>(direct<engine::font_text_width>(c, DrawingFont(c, f), civ3::temp_str(c).addr)) > width) {
		civ3::temp_str(c).bytes()[temp_length(c) - 4] = 0;
		temp_append(c, "...");
	}
}

// temp_str cut by the surface's font a byte at a time to fit a width, then
// "...", if it didn't.
inline void fit_by_surface(rc::Cpu& c, uint32_t surface, int32_t width) {
	if (static_cast<int32_t>(direct<engine::surface_text_width>(c, Surface(c, surface), gaddr<const char>(civ3::temp_str(c).addr))) <= width) return;
	uint32_t end = temp_length(c);
	do {
		civ3::temp_str(c).bytes()[end--] = 0;
	} while (static_cast<int32_t>(direct<engine::surface_text_width>(c, Surface(c, surface), gaddr<const char>(civ3::temp_str(c).addr))) > width);
	temp_append(c, "...");
}

// A text cut to a width by the surface's font: if it is too wide, measured
// again, then cut a byte at a time while it stays so, and "..." after it. The
// measuring goes below `depth`, for a text in the caller's frame.
inline void fit_cutting(rc::Cpu& c, uint32_t depth, uint32_t text, uint32_t surface, int32_t width) {
	const auto wider = [&] { return static_cast<int32_t>(direct_at<engine::surface_text_width>(c, depth, Surface(c, surface), gaddr<const char>(text))) > width; };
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
inline uint32_t city_at(const rc::Cpu& c, int32_t id) {
	return the_city_list(c).object(id);
}

} // namespace civ3::ui::advisor_text

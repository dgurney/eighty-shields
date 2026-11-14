// What the domestic and cultural advisors' screens share in drawing: the
// text they build in the global temp_str, the palette's choice of a colour by
// the display's mode, and the city list's slots.
#pragma once

#include "civ3/override.h"

#include <charconv>
#include <cstring>

CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(font_text_width);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_text_at);
CIV3_HAND_WRITTEN(surface_draw_text_centered_in);
CIV3_HAND_WRITTEN(surface_text_width);

namespace civ3::ui::advisor_text {

constexpr uint32_t temp = globals::temp_str;

inline void temp_clear(rc::Cpu& c) { rc::wr8(c.mem, temp, 0); }
inline uint32_t temp_length(const rc::Cpu& c) { return static_cast<uint32_t>(std::strlen(ptr(c, temp))); }
inline void temp_append(rc::Cpu& c, const char* s) { std::memcpy(ptr(c, temp + temp_length(c)), s, std::strlen(s) + 1); }
inline void temp_append_at(rc::Cpu& c, uint32_t s) { copy_str(c, temp + temp_length(c), s); }

// _itoa in decimal, appended.
inline void temp_append_int(rc::Cpu& c, int32_t v) {
	char s[12];
	*std::to_chars(s, s + 11, v).ptr = 0;
	temp_append(c, s);
}

inline uint32_t font(rc::Cpu& c, uint32_t size) { return call(c, civ3_font_get, {size, 0, 0}); }

// jgl's IsRGB565, as the choice of the colour's two encodings asks it.
inline uint32_t colour(rc::Cpu& c, uint32_t rgb565, uint32_t rgb555) {
	return call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4) == 1 ? rgb565 : rgb555;
}

// The colour text and lines take next, with no shadow.
inline void style(rc::Cpu& c, uint32_t surface, uint32_t rgb) {
	call_method(c, civ3_surface_set_style0, surface, {rgb, ~0u, 2, 2});
}

constexpr uint32_t black = 0x80000000;

inline void style_black(rc::Cpu& c, uint32_t surface) {
	call_virtual(c, rc::rd32(c.mem, globals::jgl), 0xb4);
	style(c, surface, black);
}

inline void set_font(rc::Cpu& c, uint32_t surface, uint32_t f) {
	call_method(c, civ3_surface_set_font, surface, {f, 0, 0, 0});
}

// temp_str at (x, y), with its length.
inline void draw_temp_at(rc::Cpu& c, uint32_t surface, uint32_t f, int32_t x, int32_t y) {
	call_method(c, civ3_surface_draw_text_at, surface,
	            {f, temp, static_cast<uint32_t>(x), static_cast<uint32_t>(y), temp_length(c)});
}

// temp_str centred in a width from (x, y).
inline void draw_temp_centered(rc::Cpu& c, uint32_t surface, uint32_t f, int32_t x, int32_t y, int32_t width) {
	call_method(c, civ3_surface_draw_text_centered_in, surface,
	            {f, temp, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(width), temp_length(c)});
}

// temp_str cut to a width by the font: four of its bytes off at a time, then
// "...". A text under four bytes reaches before the buffer, as the original's.
inline void fit_by_font(rc::Cpu& c, uint32_t f, int32_t width) {
	while (static_cast<int32_t>(call_method(c, civ3_font_text_width, f, {temp})) > width) {
		rc::wr8(c.mem, temp + temp_length(c) - 4, 0);
		temp_append(c, "...");
	}
}

// temp_str cut by the surface's font a byte at a time to fit a width, then
// "...", if it didn't.
inline void fit_by_surface(rc::Cpu& c, uint32_t surface, int32_t width) {
	if (static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface, {temp})) <= width) return;
	uint32_t end = temp + temp_length(c);
	do {
		rc::wr8(c.mem, end--, 0);
	} while (static_cast<int32_t>(call_method(c, civ3_surface_text_width, surface, {temp})) > width);
	temp_append(c, "...");
}

// A text cut to a width by the surface's font: if it is too wide, measured
// again, then cut a byte at a time while it stays so, and "..." after it. The
// measuring goes below `depth`, for a text in the caller's frame.
inline void fit_cutting(rc::Cpu& c, uint32_t depth, uint32_t text, uint32_t surface, int32_t width) {
	const auto wider = [&] { return static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {text})) > width; };
	if (!wider()) return;
	const auto length = [&] { return static_cast<uint32_t>(std::strlen(ptr(c, text))); };
	uint32_t end = text + length() - 1;
	if (wider()) {
		do {
			rc::wr8(c.mem, end--, 0);
		} while (wider());
	}
	std::memcpy(ptr(c, text + length()), "...", 4);
}

// The city a slot of the list holds: the object, or 0 for an id it hasn't.
inline uint32_t city_at(const rc::Cpu& c, int32_t id) {
	const uint32_t slots = rc::rd32(c.mem, globals::city_list + 4);
	if (!slots || id < 0 || id > static_cast<int32_t>(rc::rd32(c.mem, globals::city_list + 0x10))) return 0;
	const uint32_t item = rc::rd32(c.mem, slots + 8 * static_cast<uint32_t>(id) + 4);
	return item ? item - 0x1c : 0;
}

} // namespace civ3::ui::advisor_text

// What surface.cpp, text.cpp and graphics.cpp share of a surface.
#pragma once

#include "platform/surface.h"

#include <array>
#include <cstdint>
#include <memory>

namespace platform::surface {

struct Surface {
	int32_t width = 0, height = 0;
	uint32_t bpp = 0;
	uint32_t stride = 0; // bytes per row
	std::unique_ptr<uint8_t[]> pixels;
	std::array<uint32_t, 256> colors{}; // 0x00RRGGBB colour table of an 8-bit surface
	Rect clip;                          // within (0, 0, width, height)
	text::Font font = 0;
	Color color;
	// Whether line pens can be opened on it (platform::lines::prepare).
	bool lines_ready = false;

	uint8_t* row(int32_t y) const { return pixels.get() + static_cast<size_t>(y) * stride; }
};

// The surface of the number, or null where there is none.
Surface* find(Handle surface);

inline uint32_t rgb555_to_rgb(uint16_t p) {
	const uint32_t r = (p >> 10) & 31, g = (p >> 5) & 31, b = p & 31;
	return (((r << 3) | (r >> 2)) << 16) | (((g << 3) | (g >> 2)) << 8) | ((b << 3) | (b >> 2));
}
inline uint16_t rgb_to_rgb555(uint32_t c) {
	return static_cast<uint16_t>((((c >> 19) & 31) << 10) | (((c >> 11) & 31) << 5) | ((c >> 3) & 31));
}

// Pixel (x, y) in 0x00RRGGBB, and written from it: an 8-bit surface takes
// the entry of its colour table nearest the colour.
uint32_t read_pixel(const Surface& s, int32_t x, int32_t y);
void write_pixel(const Surface& s, int32_t x, int32_t y, uint32_t rgb);
// The entry of an 8-bit surface's colour table nearest 0x00RRGGBB `rgb`.
uint8_t nearest_index(const Surface& s, uint32_t rgb);

// The 16-bit rows presented while no window shows the screen, which wait in
// their own format until something reads the screen (host/display.h).
void convert_waiting_rows();
// The screen changed size and was cleared, and what waited with it.
void forget_waiting_rows();

} // namespace platform::surface

// Drawing of the antialiased lines Civ3 draws with OpenGL, for the opengl32
// HLE (opengl32.cpp): view-volume clipping, coverage and blending into RGB555.
// It depends only on FreeType, so it can be tested on its own. See
// docs/opengl.md.
#pragma once

#include <ft2build.h>
#include FT_FREETYPE_H

#include <array>
#include <cstdint>
#include <functional>

namespace platform::host::gl {

struct Vec {
	double x, y;
};

struct LineStyle {
	float width = 1.0f;   // glLineWidth
	bool stipple = false; // GL_LINE_STIPPLE with the game's only pattern, glLineStipple(5, 0xAAAA)
};

// Clips a segment in normalised device coordinates to the view volume of an
// orthographic projection, the square -1 <= x, y <= 1. False if nothing is left.
bool clip_segment(Vec& a, Vec& b);

// Pixels [x, x + len) of row y, each covered by `coverage` in [0, 1].
using SpanFn = std::function<void(int32_t y, int32_t x, int32_t len, float coverage)>;

// Rasterises one GL_LINES segment with GL_LINE_SMOOTH, in window coordinates
// (pixel (x, y) covers [x, x+1] x [y, y+1]), into spans inside
// [0, width) x [0, height).
FT_Error raster_line(FT_Library ft, const LineStyle& style, double x0, double y0, double x1, double y1, int32_t width,
                     int32_t height, const SpanFn& out);

// Blends `color` (RGBA in [0, 1]) at `coverage` into pixels [x, x + len) of
// window row y, stored as RGB555 at `row`: glBlendFunc(GL_SRC_ALPHA,
// GL_ONE_MINUS_SRC_ALPHA), then GL_DITHER.
void blend_span(uint8_t* row, int32_t y, int32_t x, int32_t len, const std::array<float, 4>& color, float coverage);

} // namespace platform::host::gl

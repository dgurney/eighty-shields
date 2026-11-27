// GL_LINE_SMOOTH lines (OpenGL 1.1, 3.4.2): a line is a rectangle of the
// line's width, centred on the segment and ending at its end points, and a
// pixel's coverage is the area of the rectangle inside it. FreeType's
// antialiasing rasteriser computes exactly that for an outline.

#include "gl_raster.h"

#include FT_OUTLINE_H

#include <algorithm>
#include <cmath>
#include <type_traits>
#include <utility>
#include <vector>

namespace platform::host::gl {

namespace {

// GL_DITHER is on by default and the game leaves it on. 4x4 ordered dither
// thresholds (i + 0.5) / 16, indexed [y & 3][x & 3] in window coordinates.
constexpr float kDither[4][4] = {
	{0.5f / 16, 8.5f / 16, 2.5f / 16, 10.5f / 16},
	{12.5f / 16, 4.5f / 16, 14.5f / 16, 6.5f / 16},
	{3.5f / 16, 11.5f / 16, 1.5f / 16, 9.5f / 16},
	{15.5f / 16, 7.5f / 16, 13.5f / 16, 5.5f / 16},
};

} // namespace

// Liang-Barsky.
bool clip_segment(Vec& a, Vec& b) {
	double t0 = 0, t1 = 1;
	for (const auto coord : {&Vec::x, &Vec::y}) {
		for (const double sign : {1.0, -1.0}) {
			const double da = 1 + sign * (a.*coord), db = 1 + sign * (b.*coord);
			if (da < 0 && db < 0) return false;
			if (da < 0) t0 = std::max(t0, da / (da - db));
			else if (db < 0) t1 = std::min(t1, da / (da - db));
		}
	}
	if (t0 > t1) return false;
	const Vec oa = a, ob = b;
	if (t0 > 0) a = {oa.x + (ob.x - oa.x) * t0, oa.y + (ob.y - oa.y) * t0};
	if (t1 < 1) b = {oa.x + (ob.x - oa.x) * t1, oa.y + (ob.y - oa.y) * t1};
	return true;
}

FT_Error raster_line(FT_Library ft, const LineStyle& style, double x0, double y0, double x1, double y1, int32_t width,
                     int32_t height, const SpanFn& out) {
	const double len = std::hypot(x1 - x0, y1 - y0);
	if (len == 0) return 0; // the rectangle has no area
	const double dx = (x1 - x0) / len, dy = (y1 - y0) / len;
	const double nx = -dy * style.width / 2, ny = dx * style.width / 2;

	// Stretches of the rectangle to draw, as distances along the segment. The
	// stipple counter restarts for every GL_LINES segment and steps once per
	// pixel of length; pattern 0xAAAA with factor 5 skips 5, draws 5, and so on.
	std::vector<std::pair<double, double>> runs;
	if (!style.stipple) runs.emplace_back(0.0, len);
	else
		for (double s = 5; s < len; s += 10) runs.emplace_back(s, std::min(s + 5, len));

	// One four-point contour per stretch, in FreeType's 26.6 fixed point.
	std::vector<FT_Vector> points;
	std::vector<std::remove_pointer_t<decltype(FT_Outline::contours)>> contours;
	auto corner = [&](double s, double side) {
		points.push_back({std::lround(64 * (x0 + dx * s + side * nx)), std::lround(64 * (y0 + dy * s + side * ny))});
	};
	for (const auto& [s, e] : runs) {
		corner(s, 1);
		corner(e, 1);
		corner(e, -1);
		corner(s, -1);
		contours.push_back(static_cast<decltype(contours)::value_type>(points.size() - 1));
	}
	std::vector<std::remove_pointer_t<decltype(FT_Outline::tags)>> tags(points.size(), FT_CURVE_TAG_ON);
	FT_Outline outline{};
	outline.n_contours = static_cast<decltype(outline.n_contours)>(contours.size());
	outline.n_points = static_cast<decltype(outline.n_points)>(points.size());
	outline.points = points.data();
	outline.tags = tags.data();
	outline.contours = contours.data();

	FT_Raster_Params params{};
	params.flags = FT_RASTER_FLAG_AA | FT_RASTER_FLAG_DIRECT | FT_RASTER_FLAG_CLIP;
	params.gray_spans = [](int y, int count, const FT_Span* spans, void* user) {
		const SpanFn& fn = *static_cast<const SpanFn*>(user);
		for (int i = 0; i < count; ++i) fn(y, spans[i].x, spans[i].len, spans[i].coverage / 255.0f);
	};
	params.user = const_cast<SpanFn*>(&out);
	params.clip_box = {0, 0, width, height};
	return FT_Outline_Render(ft, &outline, &params);
}

void blend_span(uint8_t* row, int32_t y, int32_t x, int32_t len, const std::array<float, 4>& color, float coverage) {
	const float a = color[3] * coverage;
	uint8_t* p = row + 2 * x;
	for (int32_t px = x; px < x + len; ++px, p += 2) {
		const uint32_t d = p[0] | p[1] << 8;
		uint32_t out = 0;
		for (uint32_t i = 0; i < 3; ++i) {
			const uint32_t shift = 10 - 5 * i;
			const float v = color[i] * a + static_cast<float>((d >> shift) & 31) / 31 * (1 - a);
			out |= static_cast<uint32_t>(v * 31 + kDither[y & 3][px & 3]) << shift;
		}
		p[0] = static_cast<uint8_t>(out);
		p[1] = static_cast<uint8_t>(out >> 8);
	}
}

} // namespace platform::host::gl

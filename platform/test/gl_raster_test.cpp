// Standalone checks of the GL line drawing (platform/src/gl_raster.cpp): coverage
// against a supersampled reference, clipping, and RGB555 blending. Run with
// `ctest --test-dir build`.

#include "gl_raster.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <utility>

using namespace platform::host::gl;

static int g_fail = 0;
#define CHECK(cond, ...)                                     \
	do {                                                     \
		if (!(cond)) {                                       \
			++g_fail;                                        \
			std::printf("FAIL %s:%d: ", __FILE__, __LINE__); \
			std::printf(__VA_ARGS__);                        \
			std::printf("\n");                               \
		}                                                    \
	} while (0)

FT_Library g_ft;

// Coverage per pixel, and how often a pixel was emitted more than once.
struct Pixels {
	std::map<std::pair<int, int>, float> cov;
	int dupes = 0;
	double total() const {
		double s = 0;
		for (const auto& [k, v] : cov) s += v;
		return s;
	}
	float at(int x, int y) const { return cov.count({x, y}) ? cov.at({x, y}) : 0.0f; }
};

Pixels draw(const LineStyle& s, double x0, double y0, double x1, double y1, int w = 100, int h = 100) {
	Pixels p;
	const FT_Error err = raster_line(g_ft, s, x0, y0, x1, y1, w, h, [&](int32_t y, int32_t x, int32_t len, float c) {
		for (int32_t i = x; i < x + len; ++i) {
			if (p.cov.count({i, y})) ++p.dupes;
			p.cov[{i, y}] += c;
		}
	});
	CHECK(err == 0, "raster_line error %d", err);
	return p;
}

// Coverage of pixel (px, py) by the line's rectangle, from n x n samples.
// With `stipple`, only the stretches [5, 10), [15, 20)... along the line count.
double supersampled(double x0, double y0, double x1, double y1, double w, bool stipple, int px, int py, int n = 64) {
	const double len = std::hypot(x1 - x0, y1 - y0);
	const double dx = (x1 - x0) / len, dy = (y1 - y0) / len;
	int in = 0;
	for (int j = 0; j < n; ++j)
		for (int i = 0; i < n; ++i) {
			const double sx = px + (i + 0.5) / n, sy = py + (j + 0.5) / n;
			const double u = (sx - x0) * dx + (sy - y0) * dy, v = -(sx - x0) * dy + (sy - y0) * dx;
			if (u >= 0 && u <= len && std::abs(v) <= w / 2 && (!stipple || std::fmod(u, 10) >= 5)) ++in;
		}
	return static_cast<double>(in) / (n * n);
}

// The 16 pixels of a 4x4 dither cell, all `value` before blending.
std::array<uint16_t, 16> blend_cell(uint16_t value, const std::array<float, 4>& color, float coverage) {
	std::array<uint8_t, 8> rows[4];
	std::array<uint16_t, 16> out;
	for (int y = 0; y < 4; ++y) {
		for (int x = 0; x < 4; ++x) {
			rows[y][2 * x] = static_cast<uint8_t>(value);
			rows[y][2 * x + 1] = static_cast<uint8_t>(value >> 8);
		}
		blend_span(rows[y].data(), y, 0, 4, color, coverage);
		for (int x = 0; x < 4; ++x) out[4 * y + x] = static_cast<uint16_t>(rows[y][2 * x] | rows[y][2 * x + 1] << 8);
	}
	return out;
}

int main() {
	if (FT_Init_FreeType(&g_ft)) return 2;
	std::mt19937 rng(1234);
	std::uniform_real_distribution<double> pos(20, 80);
	const float widths[] = {1, 2, 3, 4, 6}; // all glLineWidth arguments in the game
	auto width = [&] { return widths[std::uniform_int_distribution<int>(0, 4)(rng)]; };

	// Width 1, horizontal on a pixel edge (y up): rows 19 and 20 at one half.
	{
		const Pixels p = draw({}, 10, 20, 50, 20);
		bool ok = p.cov.size() == 80;
		for (const auto& [k, v] : p.cov)
			ok &= (k.second == 19 || k.second == 20) && k.first >= 10 && k.first < 50 && std::abs(v - 0.5f) < 0.005f;
		CHECK(ok, "horizontal width 1: %zu pixels", p.cov.size());
	}
	// Width 3, vertical: columns at 0.5, 1, 1, 0.5.
	{
		const Pixels p = draw({3.0f, false}, 5, 0, 5, 10);
		CHECK(p.cov.size() == 40, "vertical width 3: %zu pixels", p.cov.size());
		CHECK(std::abs(p.at(3, 4) - 0.5f) < 0.005f && p.at(4, 4) == 1.0f && p.at(5, 4) == 1.0f && std::abs(p.at(6, 4) - 0.5f) < 0.005f,
		      "vertical width 3 coverage %f %f %f %f", p.at(3, 4), p.at(4, 4), p.at(5, 4), p.at(6, 4));
	}
	// Random segments at the widths the game uses: each pixel matches the
	// supersampled rectangle, and the coverage adds up to length x width.
	for (int it = 0; it < 300; ++it) {
		const float w = width();
		const double x0 = pos(rng), y0 = pos(rng), x1 = pos(rng), y1 = pos(rng);
		const Pixels p = draw({w, false}, x0, y0, x1, y1);
		const double area = std::hypot(x1 - x0, y1 - y0) * w;
		CHECK(std::abs(p.total() - area) < 0.01 * area + 0.05, "area %f vs %f", p.total(), area);
		CHECK(p.dupes == 0, "pixel emitted twice");
		if (it < 40) {
			double maxerr = 0;
			for (const auto& [k, v] : p.cov)
				maxerr = std::max(maxerr, std::abs(v - supersampled(x0, y0, x1, y1, w, false, k.first, k.second)));
			CHECK(maxerr < 0.03, "supersample mismatch %f", maxerr);
		}
	}
	// Stipple (5, 0xAAAA): 5 pixels off, 5 on, counted from the first vertex.
	{
		const Pixels p = draw({1.0f, true}, 0, 0.5, 23, 0.5);
		CHECK(p.cov.size() == 10 && p.at(5, 0) == 1.0f && p.at(9, 0) == 1.0f && !p.cov.count({4, 0}) &&
		          !p.cov.count({10, 0}) && p.at(15, 0) == 1.0f && p.at(19, 0) == 1.0f && !p.cov.count({20, 0}),
		      "stipple: %zu pixels", p.cov.size());
		const Pixels q = draw({1.0f, true}, 23, 0.5, 0, 0.5);
		CHECK(q.cov.size() == 10 && q.cov.count({17, 0}) && q.cov.count({13, 0}) && !q.cov.count({18, 0}),
		      "stipple runs from the first vertex");
		CHECK(draw({1.0f, true}, 0, 0.5, 4, 0.5).cov.empty(), "stipple: a line of 5 or less is all off");
	}
	// Stipple on lines at any angle: one counter step per pixel of length.
	for (int it = 0; it < 40; ++it) {
		const float w = width();
		const double x0 = pos(rng), y0 = pos(rng), x1 = pos(rng), y1 = pos(rng);
		const Pixels p = draw({w, true}, x0, y0, x1, y1);
		const double len = std::hypot(x1 - x0, y1 - y0);
		double kept = 0;
		for (double s = 5; s < len; s += 10) kept += std::min(s + 5, len) - s;
		CHECK(std::abs(p.total() - kept * w) < 0.01 * kept * w + 0.05, "stipple area %f vs %f", p.total(), kept * w);
		double maxerr = 0;
		for (const auto& [k, v] : p.cov)
			maxerr = std::max(maxerr, std::abs(v - supersampled(x0, y0, x1, y1, w, true, k.first, k.second)));
		CHECK(maxerr < 0.03, "stipple supersample mismatch %f", maxerr);
	}
	// Clipping to [0, width) x [0, height).
	{
		const Pixels p = draw({4.0f, false}, -5, -5, 20, 17, 10, 10);
		bool ok = !p.cov.empty() && p.cov.count({0, 0}) && p.cov.count({9, 9});
		for (const auto& [k, v] : p.cov) ok &= k.first >= 0 && k.first < 10 && k.second >= 0 && k.second < 10;
		CHECK(ok, "clip");
	}
	CHECK(draw({}, 3, 3, 3, 3).cov.empty(), "zero length");

	// View-volume clipping in normalised device coordinates.
	{
		Vec a{-0.5, 0.25}, b{0.5, -0.75};
		CHECK(clip_segment(a, b) && a.x == -0.5 && a.y == 0.25 && b.x == 0.5 && b.y == -0.75, "inside: unchanged");
		a = {-3, 0}, b = {1, 0.5};
		CHECK(clip_segment(a, b) && a.x == -1 && std::abs(a.y - 0.25) < 1e-12 && b.x == 1 && b.y == 0.5, "left edge");
		a = {0, 3}, b = {0, -3};
		CHECK(clip_segment(a, b) && a.y == 1 && b.y == -1, "both edges, first vertex kept first");
		a = {1, -0.5}, b = {1, 0.5};
		CHECK(clip_segment(a, b) && a.x == 1 && b.x == 1, "on an edge: kept");
		a = {-3, 2}, b = {3, 2};
		CHECK(!clip_segment(a, b), "outside");
		a = {0.5, 3}, b = {3, 0.5};
		CHECK(!clip_segment(a, b), "past a corner");
	}
	// Blending and dithering into RGB555.
	{
		const uint16_t beige = 29 << 10 | 27 << 5 | 23;
		// Nothing changes with zero alpha or coverage, for every stored value.
		bool same = true;
		for (uint16_t v = 0; v < 32; ++v) {
			const uint16_t px = static_cast<uint16_t>(v << 10 | v << 5 | v);
			for (uint16_t q : blend_cell(px, {1, 0.5f, 0, 0.5f}, 0)) same &= q == px;
			for (uint16_t q : blend_cell(px, {1, 0.5f, 0, 0}, 1)) same &= q == px;
		}
		CHECK(same, "zero alpha changes a pixel");
		// The game's white, (31 << 3) / 255 = 0.973, is 30.15 of 31: 2 of 16 dither cells round up.
		const float white = 248.0f / 255;
		int up = 0;
		for (uint16_t q : blend_cell(0, {white, white, white, 1}, 1)) {
			CHECK((q & 31) == 30 || (q & 31) == 31, "white: %u", q & 31);
			CHECK((q >> 10) == (q & 31) && ((q >> 5) & 31) == (q & 31), "white: channels differ");
			up += (q & 31) == 31;
		}
		CHECK(up == 2, "white: %d cells at 31", up);
		// Over a cell the dithered mean matches the exact blend within 1/32 of a step.
		std::uniform_real_distribution<float> unit(0, 1);
		bool mean_ok = true;
		for (int it = 0; it < 1000; ++it) {
			const std::array<float, 4> color{unit(rng), unit(rng), unit(rng), unit(rng)};
			const float cov = unit(rng);
			const auto cell = blend_cell(beige, color, cov);
			for (uint32_t ch = 0; ch < 3; ++ch) {
				const uint32_t shift = 10 - 5 * ch;
				double sum = 0;
				for (uint16_t q : cell) sum += (q >> shift) & 31;
				const float a = color[3] * cov, dst = static_cast<float>((beige >> shift) & 31);
				mean_ok &= std::abs(sum / 16 - (color[ch] * 31 * a + dst * (1 - a))) <= 1.0 / 32 + 1e-4;
			}
		}
		CHECK(mean_ok, "dithered mean");
	}
	std::printf("%s (%d failures)\n", g_fail ? "FAILED" : "ok", g_fail);
	return g_fail != 0;
}

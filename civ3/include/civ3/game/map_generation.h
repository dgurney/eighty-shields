// Map generation: midpoint-displacement noise maps, landmass/terrain/river passes.
#pragma once

#include "civ3/game/map.h"
#include "civ3/game/random.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

// 129x65 midpoint-displacement noise grid sampled by bilinear interpolation.
struct NoiseMap {
	int32_t width;                     // 0x00, map width in tiles
	int32_t height;                    // 0x04
	uint32_t flags;                    // 0x08, NoiseMap::Flags
	Random random;              // 0x0c
	Float<double> scale_x;             // 0x10, 128 / width
	Float<double> scale_y;             // 0x18, 64 / height
	uint8_t cells[129][65];            // 0x20, indexed [x][y]
	uint8_t pad0[0x20e8 - 0x20e1];
	CIV3_FIELDS(width, height, flags, random, scale_x, scale_y, cells)

	using Cells = uint8_t (&)[129][65];

	static constexpr int32_t columns = 128, rows = 64;

	enum Flags : uint32_t {
		wraps_x = 1u << 0,
		wraps_y = 1u << 1,
		percent = 1u << 2,    // at() scales output to 0..99 instead of 0..255
		low_poles = 1u << 3,  // zero top and bottom rows (water poles)
		two_seams = 1u << 4,  // carve() also cuts a second seam at x = 64
	};

	int32_t fill(int32_t width, int32_t height, int32_t frequency, uint32_t flags, int32_t seed, NoiseMap* carve);
	void carve(NoiseMap* by);
	int32_t at(int32_t x, int32_t y);
	int32_t threshold(uint8_t percent);
};
static_assert(offsetof(NoiseMap, height) == 0x04);
static_assert(offsetof(NoiseMap, flags) == 0x08);
static_assert(offsetof(NoiseMap, random) == 0x0c);
static_assert(offsetof(NoiseMap, scale_x) == 0x10);
static_assert(offsetof(NoiseMap, scale_y) == 0x18);
static_assert(offsetof(NoiseMap, cells) == 0x20);
static_assert(sizeof(NoiseMap) == 0x20e8);

} // namespace civ3


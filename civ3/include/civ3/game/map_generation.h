// Map generation: midpoint-displacement noise maps, landmass/terrain/river passes.
#pragma once

#include "civ3/game/map.h"
#include "civ3/game/random.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

// 129x65 midpoint-displacement noise grid sampled by bilinear interpolation.
struct NoiseMapLayout {
	int32_t width;                     // 0x00, map width in tiles
	int32_t height;                    // 0x04
	uint32_t flags;                    // 0x08, NoiseMap::Flags
	embed<Random> random;              // 0x0c
	double scale_x;                    // 0x10, 128 / width
	double scale_y;                    // 0x18, 64 / height
	uint8_t cells[129][65];            // 0x20, indexed [x][y]
	uint8_t pad0[0x20e8 - 0x20e1];
};
static_assert(offsetof(NoiseMapLayout, height) == 0x04);
static_assert(offsetof(NoiseMapLayout, flags) == 0x08);
static_assert(offsetof(NoiseMapLayout, random) == 0x0c);
static_assert(offsetof(NoiseMapLayout, scale_x) == 0x10);
static_assert(offsetof(NoiseMapLayout, scale_y) == 0x18);
static_assert(offsetof(NoiseMapLayout, cells) == 0x20);
static_assert(sizeof(NoiseMapLayout) == 0x20e8);

struct NoiseMap : View<NoiseMap, NoiseMapLayout> {
	using View::View;
	CIV3_FIELDS(width, height, flags, random, scale_x, scale_y, cells)

	using Cells = proxy_t<decltype(NoiseMapLayout::cells)>;

	static constexpr int32_t columns = 128, rows = 64;

	enum Flags : uint32_t {
		wraps_x = 1u << 0,
		wraps_y = 1u << 1,
		percent = 1u << 2,    // at() scales output to 0..99 instead of 0..255
		low_poles = 1u << 3,  // zero top and bottom rows (water poles)
		two_seams = 1u << 4,  // carve() also cuts a second seam at x = 64
	};
};

namespace noise {

int32_t fill(NoiseMap n, int32_t width, int32_t height, int32_t frequency, uint32_t flags, int32_t seed, NoiseMap carve);
void carve(NoiseMap n, NoiseMap by);
int32_t at(NoiseMap n, int32_t x, int32_t y);
int32_t threshold(NoiseMap n, uint8_t percent);

} // namespace noise

namespace map {

void reset_terrain(Map map, int32_t terrain, bool renumber);
void finalize_settings(Map map);
void make_land(Map map);
void separate_continents(Map map);
void make_coasts(Map map);
void find_landmasses(Map map);

// Rivers trace edges on a half-tile grid: tile (x, y) is at (2x, 2y), corners at
// (2x +- 2, 2y) / (2x, 2y +- 2), edge midpoints at (2x +- 1, 2y +- 1).
void make_lakes(Map map);
void make_rivers(Map map);
bool river_course(Map map, int32_t x, int32_t y, int32_t direction, int32_t length, int32_t since_fork, int32_t turn, int32_t straight);
bool river_fork(Map map, int32_t x, int32_t y, int32_t direction, int32_t length, int32_t since_fork, int32_t turn, int32_t straight, gaddr<int32_t> scores);
int32_t river_edge_appeal(Map map, int32_t x, int32_t y, int32_t direction, int32_t length, int32_t divisor);
int32_t river_tile_appeal(Map map, int32_t x, int32_t y, int32_t length, int32_t rank);
void add_river_edge(Map map, int32_t x, int32_t y, bool ne_sw);
void clear_river_edge(Map map, int32_t x, int32_t y, bool ne_sw);
bool river_crosses(Map map, int32_t x, int32_t y, int32_t x2, int32_t y2);

} // namespace map

} // namespace civ3

namespace civ3::map {

void make_hills(Map map);
void make_regions(Map map);
void grow_region(Map map, int32_t x, int32_t y, uint16_t region);
void make_climate(Map map);
void spread_terrain(Map map, int32_t x, int32_t y, int32_t terrain, gaddr<uint8_t> visited);
void add_bonus_grassland(Map map, int32_t factor);
void fix_terrain(Map map);
void fix_tundra_and_coasts(Map map);
void choose_terrain_art(Map map);

} // namespace civ3::map

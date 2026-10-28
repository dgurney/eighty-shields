// Map generation (docs/re/map.md, "Generation"): the steps that
// Map_impl_generate calls in order, as they are hand-written, and the noise
// maps that they draw the land and the terrain from. Each step draws on a
// random generator of its own, seeded from the map's seed (docs/re/rand.md,
// "The map generator's seeds").
#pragma once

#include "civ3/game/map.h"
#include "civ3/game/random.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// A noise map: a grid of bytes, 129 cells across (x) by 65 down (y), whose
// last row and column are copies of the first where the noise wraps that way,
// filled by midpoint displacement (noise::fill) and read at a tile of a map
// of `width` by `height` tiles by bilinear interpolation (noise::at). The
// steps keep them in their frames (0x20e8 bytes each), so their callers have
// a _chkstk; it has no constructor of its own, but the steps' frames inline
// the generator's.
struct NoiseMapLayout {
	int32_t width;                     // 0x00, the map's, in tiles
	int32_t height;                    // 0x04
	uint32_t flags;                    // 0x08, NoiseMap::Flags
	embed<Random> random;              // 0x0c, seeded by fill
	double scale_x;                    // 0x10, 128 / width: cells per tile across
	double scale_y;                    // 0x18, 64 / height
	uint8_t cells[129][65];            // 0x20, by x, then y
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

	// The cells across and down, but for the copies of the first.
	static constexpr int32_t columns = 128, rows = 64;

	enum Flags : uint32_t {
		wraps_x = 1u << 0,    // the last column a copy of the first
		wraps_y = 1u << 1,    // the last row a copy of the first
		percent = 1u << 2,    // at() gives the value out of 100 rather than 255
		low_poles = 1u << 3,  // the first and last rows 0, water at the poles (rather than wraps_y)
		two_seams = 1u << 4,  // carve() cuts a second seam, across the middle
	};
};

// The noise maps' functions (civ3/game/map_generation.cpp), native functions
// (civ3/native.h).
namespace noise {

// Fills the noise map for a map of width by height tiles: the generator
// seeded with `seed` (or timeGetTime() for 0), cells of random bytes 2^(6 -
// frequency) apart (frequency 0 to 6, clamped), then the cells between them
// at each finer level, each the average of the two or four around it at the
// level above plus a random offset that halves level by level; then, where
// `carve` is a noise map, the seams it gives (carve below). Returns `seed`.
int32_t fill(rc::Cpu& c, NoiseMap n, int32_t width, int32_t height, int32_t frequency, uint32_t flags,
             int32_t seed, NoiseMap carve);
// Fades the noise map towards 0 in a band 16 cells wide on each side of a
// seam from north to south at x = 0, wrapped, offset in each row y by
// `by`'s cell at (96, y): water between the land's east and west edges.
// With the noise map's two_seams, a second band at x = 64, offset by `by`'s
// cell at (32, y), which splits the land in two.
void carve(rc::Cpu& c, NoiseMap n, NoiseMap by);
// The noise map's value at the tile (x, y), from 0 to 255 (or 0 to 99 with
// the flag `percent`): the four cells around the tile's place in the grid,
// interpolated.
int32_t at(rc::Cpu& c, NoiseMap n, int32_t x, int32_t y);
// The least cell value that `percent` (0 to 100) of the 128 by 64 cells are
// below, as near as a bisection of the bytes finds it; 0 for 0.
int32_t threshold(rc::Cpu& c, NoiseMap n, uint8_t percent);

} // namespace noise

// The steps of Map_impl_generate that are hand-written, in its order, and
// the map's vtable's slots 0x78 and 0x7c.
namespace map {

// Slot 0x78: every tile reset to the terrain (Tile::reset), where 14 to 23
// stand for a base terrain with a feature or a landmark (`landmark_terrain`
// below); the map's unknown_164 and seed cleared. With `renumber` the
// landmasses are found again (slot 0x7c) and the terrain fixed (slot 0x80).
void reset_terrain(rc::Cpu& c, Map map, int32_t terrain, bool renumber);
// Each world setting's actual value: the chosen one, clamped, or drawn
// where it is "random" (WorldCharacteristics).
void finalize_settings(rc::Cpu& c, Map map);
// Land (grassland) and water (sea and ocean) from noise maps by the final
// landmass and ocean coverage; up to ten maps until the largest landmasses'
// sizes suit the landmass.
void make_land(rc::Cpu& c, Map map);
// For continents only: the second landmass's tiles within a few tiles of the
// first's become sea, so that the two are apart.
void separate_continents(rc::Cpu& c, Map map);
// Water next to land becomes coast, and ocean next to coast sea (but where
// its features have bit 22).
void make_coasts(rc::Cpu& c, Map map);
// Slot 0x7c: the landmasses found again, the water's by the four tiles that
// share an edge with a tile and the land's by all eight neighbours, each
// tile's landmass set, a CONT record added to the map for each, and the
// records sorted (the land's first, the largest first).
void find_landmasses(rc::Cpu& c, Map map);

} // namespace map

// The lakes and the rivers (civ3/game/map_rivers.cpp, docs/re/map.md,
// "The lakes and the rivers"; #223). A river runs along the edges between
// tiles, on a grid of half tiles: the tile (x, y) is at (2x, 2y) on it, the
// corners of its diamond at (2x, 2y +- 2) and (2x +- 2, 2y), the middles of
// its edges at (2x +- 1, 2y +- 1). A river's course goes from the middle of
// an edge to a corner and on to the middle of the next edge, in one of four
// directions, 0 to 3: north-east, south-east, south-west and north-west (a
// step of (1, -1), (1, 1), (-1, 1) or (-1, -1) on the grid). A tile's
// `rivers` has a bit per direction of neighbor_offset (bit 0 the north, 1
// the north-east and on clockwise): the odd ones for a river along that
// edge, the even ones for a river that runs between it and the tile at that
// corner.
namespace map {

// Each landmass of 75 tiles or more without fresh water (the map's
// has_fresh_water, slot 0x60) on a tile with an irrigation bonus gets a lake:
// a tile of it without rivers, at random, becomes coast where it and its
// eight neighbours on the map are land with an irrigation bonus, else where
// they are land. Then the landmasses are found again (slot 0x7c).
void make_lakes(rc::Cpu& c, Map map);
// The rivers: each landmass a share of 3 rivers in 200 tiles (but one for
// each landmass of 37 tiles or more), started at the corners on its coast
// whose land around is the most worth one, at least four tiles apart, and
// traced inland by river_course; then each tile's corner bits.
void make_rivers(rc::Cpu& c, Map map);
// One step of a river's course: the edge whose middle is (x, y) gets the
// river, and the course goes on to the corner ahead in `direction` and from
// there by river_fork, `length` steps from the river's mouth. A course
// longer than 20 steps ends, and one that can go nowhere, 4 steps long or
// more and 2 or more past its last fork, ends too; the tile north of the
// corner where it ends becomes mountains, its source. Otherwise a course
// that can go nowhere takes its river off the edge again. `since_fork` is the
// steps since the river last forked, `turn` how far it has turned right (-2
// to 2), `straight` the steps it has gone straight. Whether the river ends
// at a source.
bool river_course(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t direction, int32_t length,
                  int32_t since_fork, int32_t turn, int32_t straight);
// From the corner (x, y): the course goes on along one, two or three of the
// edges to the left of `direction`, ahead and to the right, by `scores`
// (each river_edge_appeal's, or -1), the best first; it forks in two or
// three, at random, only 2 or more steps past its last fork. Whether one of
// them ends at a source.
bool river_fork(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t direction, int32_t length, int32_t since_fork,
                int32_t turn, int32_t straight, gaddr<int32_t> scores);
// How much the river wants the edge whose middle is (x, y), going in
// `direction` along it: -1 where a tile beside it is not land on the map, or
// those beside the next two edges ahead have a river or are off the map;
// else the sum of river_tile_appeal over the 49 tiles around each of the
// two tiles beside the edge three ahead, divided by `divisor` where it is
// above 0.
int32_t river_edge_appeal(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t direction, int32_t length,
                          int32_t divisor);
// How much a river `length` steps from its mouth wants the tile (x, y): -10
// off the map or on water, else by its terrain (in the first 4 steps the
// lowland, from 8 on mountains most) plus a draw of -5 to 5, the sum
// doubled for `rank` 2 and quadrupled for 1, plus another such draw. The
// draws are the tile's own: a generator seeded with the map's seed and the
// tile's index.
int32_t river_tile_appeal(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t length, int32_t rank);
// The river added to (add_river_edge) or taken off (clear_river_edge) the
// edge whose middle is (x, y): the bits of that edge of the two tiles beside
// it, of those on the map. `ne_sw` is whether the edge runs from north-east
// to south-west (the tiles south-east and north-west of the middle), else
// it runs from north-west to south-east (the tiles north-east and
// south-west of it).
void add_river_edge(rc::Cpu& c, Map map, int32_t x, int32_t y, bool ne_sw);
void clear_river_edge(rc::Cpu& c, Map map, int32_t x, int32_t y, bool ne_sw);
// Whether a river runs between the tile (x, y) and the tile (x2, y2) at one
// of its corners: along the two edges on either side of the corner, of
// either tile or of the tiles beside them.
bool river_crosses(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t x2, int32_t y2);

} // namespace map

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::noise::fill, noise_map_fill);
CIV3_NATIVE(thiscall, civ3::noise::carve, noise_map_carve);
CIV3_NATIVE(thiscall, civ3::noise::at, noise_map_at);
CIV3_NATIVE(thiscall, civ3::noise::threshold, noise_map_threshold);
CIV3_NATIVE(thiscall, civ3::map::reset_terrain, map_reset_terrain);
CIV3_NATIVE(thiscall, civ3::map::finalize_settings, map_finalize_settings);
CIV3_NATIVE(thiscall, civ3::map::make_land, map_make_land);
CIV3_NATIVE(thiscall, civ3::map::separate_continents, map_separate_continents);
CIV3_NATIVE(thiscall, civ3::map::make_coasts, map_make_coasts);
CIV3_NATIVE(thiscall, civ3::map::find_landmasses, map_find_landmasses);

// The land's terrain and its fixes (#222, civ3/game/map_terrain.cpp,
// docs/re/map.md, "The land's terrain"): the steps of Map_impl_generate that
// turn the land, all grassland, into its terrain, the regions they group
// it in, and the map's slot 0x80.
namespace civ3::map {

// Hills (5), mountains (6) and volcanoes (10) on grassland, where a noise
// map is in bands whose shares of the cells the final age picks.
void make_hills(rc::Cpu& c, Map map);
// Each landmass's tiles grouped into regions of a few tiles each, in the
// tiles' shuffled order (grow_region), in the map's tile_regions, and the
// count of each landmass's regions in its landmass_regions.
void make_regions(rc::Cpu& c, Map map);
// Region `region` of the landmass at (x, y), grown from that tile: sixteen
// walks of up to three steps to the next tile of the same landmass and the
// same kind (hills and mountains or not) that is in no region, or in this
// one. Where it took fewer than four tiles, the first neighbour and the tile
// itself join the region most of the four tiles that share an edge with
// them are in. The landmass's count of regions is one more where it kept a
// tile.
void grow_region(rc::Cpu& c, Map map, int32_t x, int32_t y, uint16_t region);
// The terrain of each region by its climate: from its first tile's latitude,
// a noise map and its nearness to water, desert (0), plains (1), grassland
// (2), tundra (3), jungle (8) or marsh (9), spread over the region
// (spread_terrain), with the features' pine forests (bit 21) where it is
// cold; then forests (7) from a second noise map, and the snow-capped
// mountains (bit 20) near tundra or other snow-capped mountains.
void make_climate(rc::Cpu& c, Map map);
// `terrain` set at (x, y), unless it is grassland (2) or the tile is hills,
// mountains or a volcano, then at each neighbour of the same landmass and
// region that `visited` (a byte per tile) has not, and so on. Hills,
// mountains and volcanoes keep their terrain and stop the spread.
void spread_terrain(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t terrain, gaddr<uint8_t> visited);
// One grassland tile in three (by a draw of 3) without a resource gets the
// bonus shield (bit 16 of the features), over the tiles in a shuffled order;
// the generator is seeded with the seed plus 0x8cf78, times `factor` (1).
void add_bonus_grassland(rc::Cpu& c, Map map, int32_t factor);
// Slot 0x80: the terrain fixed where its art can't draw it
// (fix_tundra_and_coasts, then choose_terrain_art), and the Extras chore of
// docs/re/dcl.md.
void fix_terrain(rc::Cpu& c, Map map);
// Tundra next to land other than tundra or grassland becomes grassland (and
// forest again where it was forest), and sea or ocean next to land becomes
// coast; a tile marked as kept (bit 22 of the features) changes its
// neighbour instead.
void fix_tundra_and_coasts(rc::Cpu& c, Map map);
// Each tile's art (set_art): the art set and the picture of the four base
// terrains that meet at its north corner. Where four different ones meet,
// the tile takes the base terrain of one of the tiles above it first (up to
// three tries), then the art set 6 if that didn't help; the landmasses are
// found again where the third try changed one.
void choose_terrain_art(rc::Cpu& c, Map map);

} // namespace civ3::map

CIV3_NATIVE(thiscall, civ3::map::make_hills, map_make_hills);
CIV3_NATIVE(thiscall, civ3::map::make_regions, map_make_regions);
CIV3_NATIVE(thiscall, civ3::map::grow_region, map_grow_region);
CIV3_NATIVE(thiscall, civ3::map::make_climate, map_make_climate);
CIV3_NATIVE(thiscall, civ3::map::spread_terrain, map_spread_terrain);
CIV3_NATIVE(thiscall, civ3::map::add_bonus_grassland, map_add_bonus_grassland);
CIV3_NATIVE(thiscall, civ3::map::fix_terrain, map_fix_terrain);
CIV3_NATIVE(thiscall, civ3::map::fix_tundra_and_coasts, map_fix_tundra_and_coasts);
CIV3_NATIVE(thiscall, civ3::map::choose_terrain_art, map_choose_terrain_art);
CIV3_NATIVE(thiscall, civ3::map::make_lakes, map_make_lakes);
CIV3_NATIVE(thiscall, civ3::map::make_rivers, map_make_rivers);
CIV3_NATIVE(thiscall, civ3::map::river_course, map_river_course);
CIV3_NATIVE(thiscall, civ3::map::river_fork, map_river_fork);
CIV3_NATIVE(thiscall, civ3::map::river_edge_appeal, map_river_edge_appeal);
CIV3_NATIVE(thiscall, civ3::map::river_tile_appeal, map_river_tile_appeal);
CIV3_NATIVE(thiscall, civ3::map::add_river_edge, map_add_river_edge);
CIV3_NATIVE(thiscall, civ3::map::clear_river_edge, map_clear_river_edge);
CIV3_NATIVE(thiscall, civ3::map::river_crosses, map_river_crosses);

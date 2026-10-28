// Map generation's first steps (docs/re/map.md, "Generation"): the world's
// settings, the land and the water from noise maps, the continents kept
// apart, the coasts and the landmasses, and the noise maps themselves. The
// code is the same in both releases but for the compilers' arrangement of it.
//
// Each step seeds a random generator of its own on the stack from the map's
// seed (docs/re/rand.md, "The map generator's seeds"), and draws from it in
// the original's order. The noise maps interpolate on the x87, whose
// arithmetic is the model's (rc::farith): each operation rounded to the
// guest's precision control, in the original's order. The generator, the
// noise maps the land step fills and the offsets that neighbor_offset gives
// stay at the original's places below the entry esp, where their addresses
// are passed on, and the calls go below them.

#include "civ3/crt/runtime.h"
#include "civ3/game/map_generation.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_RECOMPILED(continent_construct);
CIV3_RECOMPILED(continent_reset);

namespace {

using civ3::Continent;
using civ3::Map;
using civ3::NoiseMap;
using civ3::Random;
using civ3::Tile;
using civ3::WorldCharacteristics;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }

// An x87 operation `a op b`, as the model's farith does it: rounded to the
// precision control, and a NaN operand's NaN by the x87's choice.
double x87(const Cpu& c, double a, char op, double b) {
	if (std::isunordered(a, b)) return rc::fnan(a, b);
	switch (op) {
	case '+': return rc::fprec(c, a + b);
	case '-': return rc::fprec(c, a - b);
	case '*': return rc::fprec(c, a * b);
	default: return rc::fprec(c, a / b);
	}
}

// A value on the x87 stack truncated to an int by _ftol, which the original
// calls; its edx, the upper half, no caller reads.
int32_t ftol(Cpu& c, uint32_t depth, double v) {
	rc::fpush(c, v);
	return static_cast<int32_t>(civ3::direct_at<civ3::crt::_ftol>(c, depth));
}

int32_t draw(Cpu& c, uint32_t depth, Random rng, uint32_t limit) {
	return civ3::direct_at<civ3::random::draw>(c, depth, rng, limit);
}

// The cells of a noise map, by x then y: 129 by 65.
constexpr int32_t cells_x = 129, cells_y = 65;

// The last row and column of a noise map, for the next level of its fill
// and its reads: the first and last rows 0 (low_poles) or the last a copy of
// the first (wraps_y), and the last column a copy of the first (wraps_x).
void fix_edges(NoiseMap n) {
	const NoiseMap::Cells cells = n.cells();
	if (n.flags() & NoiseMap::low_poles) {
		for (uint32_t x = 0; x < cells_x; ++x) {
			cells[x][0] = 0;
			cells[x][cells_y - 1] = 0;
		}
	} else if (n.flags() & NoiseMap::wraps_y) {
		for (uint32_t x = 0; x < cells_x; ++x) cells[x][cells_y - 1] = cells[x][0].get();
	}
	if (n.flags() & NoiseMap::wraps_x)
		for (uint32_t y = 0; y < cells_y; ++y) cells[cells_x - 1][y] = cells[0][y].get();
}

// A cell's x wrapped once around the 128 columns.
int32_t wrap_column(int32_t x) { return x < 0 ? x + 128 : x >= 128 ? x - 128 : x; }

// A tile's place, by the low word of its index: rows of width / 2 tiles,
// whose x are even in even rows and odd in odd ones. The original divides
// with idiv.
struct Place {
	int32_t x, y;
};
Place place_of(Cpu& c, Map map, uint32_t index, const char* fn) {
	const int32_t half = map.width() >> 1;
	if (half == 0) civ3::divide_error(c, fn);
	const int32_t i = static_cast<int32_t>(index & 0xffff);
	const int32_t y = i / half;
	return {static_cast<int32_t>((u32(y) & 1) + u32(i % half) * 2), y};
}

// The place (x + dx, y + dy), wrapped once where the map wraps that way, in
// `to`, and whether it is on the map; the original inlines it.
bool neighbor(Map map, int32_t x, int32_t y, int32_t dx, int32_t dy, Place& to) {
	const uint32_t wraps = map.wrap_flags();
	int32_t nx = plus(x, dx), ny = plus(y, dy);
	if (wraps & Map::wraps_x) {
		const int32_t width = map.width();
		if (nx < 0) nx = plus(width, nx);
		else if (nx >= width) nx = minus(nx, width);
	}
	if (wraps & Map::wraps_y) {
		const int32_t height = map.height();
		if (ny < 0) ny = plus(height, ny);
		else if (ny >= height) ny = minus(ny, height);
	}
	to = {nx, ny};
	return nx >= 0 && nx < map.width() && ny >= 0 && ny < map.height();
}

// The offset of the n-th tile around one (neighbor_offset), through the
// dwords at dx_at and dy_at, which it writes.
Place offset_of(Cpu& c, uint32_t depth, int32_t n, uint32_t dx_at, uint32_t dy_at) {
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, civ3::gaddr<int32_t>(dx_at), civ3::gaddr<int32_t>(dy_at));
	return {static_cast<int32_t>(rc::rd32(c.mem, dx_at)), static_cast<int32_t>(rc::rd32(c.mem, dy_at))};
}

Tile tile_at_xy(Cpu& c, uint32_t depth, Map map, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::map::tile_xy>(c, depth, map, x, y);
}
Tile tile_by_index(Cpu& c, uint32_t depth, Map map, int32_t index) {
	return civ3::direct_at<civ3::map::tile_unchecked>(c, depth, map, index);
}
bool is_water(Cpu& c, uint32_t depth, Tile t) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, Tile::is_water)) != 0;
}
int16_t landmass_of(Cpu& c, uint32_t depth, Tile t) {
	return static_cast<int16_t>(civ3::virtual_at(c, depth, t.addr, Tile::get_landmass));
}
int32_t terrain_of(Cpu& c, uint32_t depth, Tile t) {
	return static_cast<int32_t>(civ3::virtual_at(c, depth, t.addr, Tile::terrain_type));
}
// The terrain set at the tile, which tells the map's display nothing (x and
// y -1).
void set_terrain(Cpu& c, uint32_t depth, Tile t, int32_t terrain) {
	civ3::virtual_at(c, depth, t.addr, Tile::set_terrain_at, {u32(terrain), 0xffffffff, 0xffffffff});
}

// The terrain types that the generation's steps set.
constexpr int32_t grassland = Tile::grassland, coast = Tile::coast, sea = Tile::sea, ocean = Tile::ocean;
// The features' bit that keeps an ocean next to coast ocean [guess: a
// scenario's deep water].
constexpr uint32_t feature_deep = 1u << 22;

} // namespace

namespace civ3::noise {

// The coarsest level's cells are random; each finer level's are the average
// of the two cells of the level above beside them (in an odd row or column)
// or the four at their corners (in both), plus a random offset of half the
// range of the level above's, clamped to a byte. The draws are row by row
// of x, level by level.
int32_t fill(Cpu& c, NoiseMap n, int32_t width, int32_t height, int32_t frequency, uint32_t flags, int32_t seed,
             NoiseMap carve_by) {
	n.width() = width;
	n.height() = height;
	n.flags() = flags;
	n.random().state() = seed ? u32(seed) : call_import(c, imports::timeGetTime);
	n.scale_x() = x87(c, 128.0, '/', static_cast<double>(n.width().get()));
	n.scale_y() = x87(c, 64.0, '/', static_cast<double>(n.height().get()));
	// The coarsest level, whose cells are 2^level apart. The original tests
	// the subtraction's sign, which wraps for a frequency near INT32_MIN.
	const int32_t from = minus(6, frequency);
	const int32_t coarsest = from < 0 ? 0 : from > 6 ? 6 : from;
	direct<random::step>(c, n.random());
	const NoiseMap::Cells cells = n.cells();
	for (int32_t level = coarsest; level >= 0; --level) {
		fix_edges(n);
		// The last column and row are drawn too where the noise doesn't wrap.
		const uint32_t f = n.flags();
		const int32_t across = (0x80 >> level) + static_cast<int32_t>(~f & 1);
		const int32_t down = (0x40 >> level) + static_cast<int32_t>(~f >> 1 & 1);
		// The offset's range: 2^(8 - steps) at `steps` levels below the
		// coarsest.
		const int32_t range = level - coarsest + 8;
		for (int32_t i = 0; i < across; ++i) {
			for (int32_t j = 0; j < down; ++j) {
				const uint32_t x = u32(i) << level, y = u32(j) << level;
				if (level == coarsest) {
					cells[x][y] = static_cast<uint8_t>(draw(c, 0, n.random(), 0x100));
					continue;
				}
				const uint32_t x0 = u32(i - 1) << level, x1 = u32(i + 1) << level;
				const uint32_t y0 = u32(j - 1) << level, y1 = u32(j + 1) << level;
				int32_t v;
				if (i & 1) {
					if (j & 1)
						v = (cells[x1][y1] + cells[x0][y1] + cells[x1][y0] + cells[x0][y0]) >> 2;
					else
						v = (cells[x0][y] + cells[x1][y]) >> 1;
				} else if (j & 1) {
					v = (cells[x][y0] + cells[x][y1]) >> 1;
				} else {
					continue;
				}
				v += (draw(c, 0, n.random(), 1u << range) & 0xffff) - (1 << (range - 1));
				cells[x][y] = static_cast<uint8_t>(v < 0 ? 0 : v > 0xff ? 0xff : v);
			}
		}
	}
	fix_edges(n);
	if (carve_by) direct<carve>(c, n, carve_by);
	return seed;
}

// The bands fade a cell i columns from the seam to i / 16 of it (plus 16 -
// i, out of 16, in the second band), so that the seam's cells are 0. Each
// seam's column is read again for each cell of its band.
void carve(Cpu&, NoiseMap n, NoiseMap by) {
	const NoiseMap::Cells cells = n.cells();
	const auto fade = [&](int32_t x, uint32_t y, int32_t i, int32_t bias) {
		Field<uint8_t> cell = cells[u32(x)][y];
		cell = static_cast<uint8_t>((cell * i + bias) / 16);
	};
	for (uint32_t y = 0; y < cells_y; ++y) {
		for (int32_t i = 0; i < 16; ++i) {
			const int32_t seam = (by.cells()[96][y] - 128) / 8;
			const int32_t east = wrap_column(seam + i), west = wrap_column(seam - i);
			fade(east, y, i, 0);
			fade(west, y, i, 0);
			if (n.flags() & NoiseMap::two_seams) {
				const int32_t middle = (by.cells()[32][y] - 128) / 4 + 64;
				const int32_t right = wrap_column(middle + i), left = wrap_column(middle - i);
				fade(right, y, i, 16 - i);
				fade(left, y, i, 16 - i);
			}
		}
	}
	for (uint32_t y = 0; y < cells_y; ++y) cells[cells_x - 1][y] = cells[0][y].get();
}

// The tile's place in the grid, (x * scale_x, y * scale_y), truncated, gives
// the cell, and the fractions the weights of it and the three after it,
// summed in the original's order.
int32_t at(Cpu& c, NoiseMap n, int32_t x, int32_t y) {
	const double fx = x87(c, static_cast<double>(x), '*', n.scale_x());
	const int32_t ix = ftol(c, 0, fx);
	const double fy = x87(c, static_cast<double>(y), '*', n.scale_y());
	const int32_t iy = ftol(c, 0, fy);
	const double rx = x87(c, fx, '-', static_cast<double>(ix)), ry = x87(c, fy, '-', static_cast<double>(iy));
	const double sx = x87(c, 1.0, '-', rx), sy = x87(c, 1.0, '-', ry);
	const NoiseMap::Cells cells = n.cells();
	const auto cell = [&](int32_t cx, int32_t cy) { return static_cast<double>(cells[u32(cx)][u32(cy)].get()); };
	const auto term = [&](double v, double a, double b) { return x87(c, x87(c, v, '*', a), '*', b); };
	double sum = term(cell(ix, iy), sx, sy);
	sum = x87(c, sum, '+', term(cell(ix + 1, iy), sy, rx));
	sum = x87(c, sum, '+', term(cell(ix, iy + 1), sx, ry));
	sum = x87(c, sum, '+', term(cell(ix + 1, iy + 1), ry, rx));
	int32_t v = ftol(c, 0, sum);
	v = v < 0 ? 0 : v > 0xff ? 0xff : v;
	if (n.flags() & NoiseMap::percent) v = (v & 0xff) * 100 >> 8;
	return v;
}

// A bisection of the bytes from percent * 255 / 100 between 0 and 255, by
// the share of the cells below the guess (in whole percent, rounded down),
// until the guess comes back to its lower bound.
int32_t threshold(Cpu&, NoiseMap n, uint8_t percent) {
	const uint32_t want = percent > 100 ? 100 : percent;
	int32_t result = static_cast<int32_t>(want * 255 / 100);
	uint8_t guess = static_cast<uint8_t>(result);
	if (!guess) return result;
	const NoiseMap::Cells cells = n.cells();
	uint8_t low = 0, high = 0xff;
	do {
		uint32_t below = 0;
		for (uint32_t x = 0; x < NoiseMap::columns; ++x)
			for (uint32_t y = 0; y < NoiseMap::rows; ++y)
				if (cells[x][y] < guess) ++below;
		if ((below * 100 >> 13) > want) {
			high = guess;
			result = (guess + low) / 2;
		} else {
			low = guess;
			result = (guess + high) / 2;
		}
		guess = static_cast<uint8_t>(result);
	} while (guess != low);
	return result;
}

} // namespace civ3::noise

namespace civ3::map {

// The terrains 14 to 23, a base terrain with a feature (a grassland's bit
// 16 [guess: a bonus grassland's shield], snow-capped mountains and a pine
// forest) or a landmark.
void reset_terrain(Cpu& c, Map map, int32_t terrain, bool renumber) {
	uint32_t features = 0;
	bool landmark = false;
	switch (terrain) {
	case 14: terrain = Tile::grassland, features = 1u << 16; break;
	case 15: terrain = Tile::mountains, features = 1u << 20; break;
	case 16: terrain = Tile::forest, features = 1u << 21; break;
	case 17: terrain = Tile::desert, landmark = true; break;
	case 18: terrain = Tile::plains, landmark = true; break;
	case 19: terrain = Tile::grassland, landmark = true; break;
	case 20: terrain = Tile::hills, landmark = true; break;
	case 21: terrain = Tile::mountains, landmark = true; break;
	case 22: terrain = Tile::forest, landmark = true; break;
	case 23: terrain = Tile::sea, landmark = true; break;
	default: break;
	}
	map.unknown_164() = 0;
	map.seed() = 0;
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		const Tile t = direct<tile_unchecked>(c, map, static_cast<int32_t>(i));
		t.call_virtual(c, Tile::reset, {u32(terrain)});
		if (landmark) t.call_virtual(c, Tile::set_landmark, {1});
		if (features) t.call_virtual(c, Tile::set_flags, {Tile::features, features, 0xffffffff, 0xffffffff});
	}
	if (renumber) {
		map.call_virtual(c, Map::find_landmasses_slot);
		map.call_virtual(c, Map::fix_terrain_slot);
	}
}

// The generator is seeded with the map's seed plus 0xcc98 and stepped three
// times first. The settings are drawn in the order of their fields' final
// values: the ocean coverage (which may be 4, 40% water, though the screen
// offers 0 to 2), the climate, the age, the landmass, the temperature and the
// barbarians (-1, none, to 3, raging).
void finalize_settings(Cpu& c, Map map) {
	constexpr uint32_t depth = 4;
	const Random rng(c, c.esp - depth);
	rng.state() = u32(map.seed()) + 0xcc98;
	for (int k = 0; k < 3; ++k) direct_at<random::step>(c, depth, rng);
	const WorldCharacteristics w = map.world();
	const auto chosen = [&](int32_t v) {
		return v == WorldCharacteristics::random_choice ? draw(c, depth, rng, u32(v)) & 0xffff : v;
	};
	const auto clamp = [](int32_t v, int32_t low, int32_t high) { return v < low ? low : v > high ? high : v; };
	w.final_ocean_coverage() = clamp(chosen(w.ocean_coverage()), 0, 4);
	w.final_aridity() = clamp(chosen(w.aridity()), 0, 2);
	w.final_age() = clamp(chosen(w.age()), 0, 2);
	w.final_landmass() = clamp(chosen(w.landmass()), 0, 2);
	w.final_temperature() = clamp(chosen(w.temperature()), 0, 2);
	const int32_t barbarians = w.chosen_barbarian_activity();
	w.barbarian_activity() = clamp(barbarians == WorldCharacteristics::random_barbarians
	                                   ? (draw(c, depth, rng, 5) & 0xffff) - 1
	                                   : barbarians,
	                               -1, 3);
}

// The land is the cells of the land's noise map above the percentile of the
// ocean coverage that have one of their 8 neighbours above it too, and the
// water below it ocean, but sea above a second percentile; one cell in 50 of
// the top 4% is sea too. A noise map is drawn again, with another seed,
// until that percentile is far enough from the middle (70 to 130 of 255 is
// too near, 80 to 120 after ten maps, any after fifteen). Then the
// landmasses are found, and the land made again (up to ten times) unless
// the largest landmasses suit the landmass: an archipelago's third largest
// is more than half the largest; continents' second is more than two thirds
// of the largest and the third is no land or less than a quarter of the
// largest; a pangaea's second is no land or less than an eighth of it.
void make_land(Cpu& c, Map map) {
	// The noise maps, the generator and the neighbours' offsets, at the
	// original's places (the noise maps' and the generator's are the same in
	// both releases), and the calls below them.
	constexpr uint32_t depth = 0x62e4;
	const NoiseMap land(c, c.esp - 0x62b8), seams(c, c.esp - 0x41d0), detail(c, c.esp - 0x20e8);
	const Random rng(c, c.esp - 0x62e4);
	const uint32_t dx_at = c.esp - 0x62c8, dy_at = c.esp - 0x62c4;

	const WorldCharacteristics w = map.world();
	// The percentiles of the land's and the sea's cuts: 82 and 67 for 80%
	// water and so on.
	int32_t land_percent, sea_percent;
	switch (w.final_ocean_coverage()) {
	case 0: land_percent = 0x52, sea_percent = 0x43; break;
	case 1: land_percent = 0x48, sea_percent = 0x39; break;
	case 4: land_percent = 0x2a, sea_percent = 0x1b; break;
	default: land_percent = 0x3e, sea_percent = 0x2f; break;
	}
	rng.state() = u32(map.seed()) + 0xcc98;
	direct_at<random::step>(c, depth, rng);
	direct_at<random::step>(c, depth, rng);
	const uint32_t wraps_y = map.wrap_flags() & Map::wraps_y;
	uint32_t flags = NoiseMap::wraps_x | (wraps_y ? NoiseMap::wraps_y : NoiseMap::low_poles);
	if (w.final_landmass() == WorldCharacteristics::continents) flags |= NoiseMap::two_seams;

	const auto fill = [&](NoiseMap n, int32_t frequency, uint32_t f, uint32_t seed, NoiseMap carve_by) {
		direct_at<noise::fill>(c, depth, n, map.width().get(), map.height().get(), frequency, f,
		                       static_cast<int32_t>(seed), carve_by);
	};
	const auto value = [&](int32_t x, int32_t y) { return direct_at<noise::at>(c, depth, land, x, y) & 0xff; };
	const auto threshold = [&](int32_t percent) {
		return direct_at<noise::threshold>(c, depth, land, static_cast<uint8_t>(percent)) & 0xff;
	};
	const NoiseMap none(c, 0);
	// The noise maps drawn so far, which offset each one's seed by 113.
	uint32_t maps = 0;
	int32_t rounds = 0;
	bool done;
	do {
		++rounds;
		int32_t high_cut, land_cut, sea_cut;
		for (;;) {
			const uint32_t offset = maps * 113, seed = u32(map.seed()) + offset;
			const int32_t landmass = w.final_landmass();
			if (landmass == WorldCharacteristics::archipelago) {
				fill(land, 3, flags, ~seed, none);
			} else {
				fill(seams, 2, wraps_y, seed + 0x3039, none);
				if (landmass == WorldCharacteristics::continents) {
					fill(land, 2, flags, ~seed, seams);
					fill(detail, 3, flags, seed, seams);
					const NoiseMap::Cells a = land.cells(), b = detail.cells();
					for (uint32_t x = 0; x < cells_x; ++x)
						for (uint32_t y = 0; y < cells_y; ++y) a[x][y] = static_cast<uint8_t>((b[x][y] + a[x][y]) / 2);
				} else {
					fill(land, 2, flags, ~seed, seams);
				}
			}
			high_cut = threshold(0x60);
			land_cut = threshold(land_percent);
			sea_cut = threshold(sea_percent);
			++maps;
			if (offset < 10 * 113 ? land_cut < 70 || land_cut > 130
			                      : offset >= 15 * 113 || land_cut < 80 || land_cut > 120)
				break;
		}

		for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
			const Place p = place_of(c, map, u32(i), "map_make_land");
			const int32_t x = p.x & 0xffff, y = p.y & 0xffff;
			int32_t terrain = -1;
			if (value(x, y) > high_cut && (draw(c, depth, rng, 50) & 0xffff) == 0) {
				terrain = sea;
			} else if (value(x, y) > land_cut) {
				for (int32_t n = 1; n < 9; ++n) {
					const Place d = offset_of(c, depth, n, dx_at, dy_at);
					Place q;
					if (neighbor(map, x, y, d.x, d.y, q) && value(q.x, q.y) > land_cut) {
						terrain = grassland;
						break;
					}
				}
			} else {
				terrain = value(x, y) > sea_cut ? sea : ocean;
			}
			if (terrain >= 0) set_terrain(c, depth, tile_by_index(c, depth, map, i), terrain);
		}

		virtual_at(c, depth, map.addr, Map::find_landmasses_slot);
		const int32_t count = continent_count(map);
		const auto size = [&](uint32_t k) { return map.continents()[k].tile_count().get(); };
		const auto is_land = [&](uint32_t k) { return map.continents()[k].is_land() != 0; };
		switch (w.final_landmass()) {
		case WorldCharacteristics::archipelago:
			done = count > 2 && is_land(2) && size(0) < times(size(2), 2);
			break;
		case WorldCharacteristics::continents:
			done = count > 2 && is_land(1) && size(0) < times(size(1), 3) / 2 &&
			       (!is_land(2) || size(0) > times(size(2), 4));
			break;
		default:
			done = count > 1 && (!is_land(1) || size(0) > times(size(1), 8));
			break;
		}
	} while (!done && rounds < 10);
}

// The reach is the tiles within 2 + k of each, (2k + 5)^2 of them less the
// tile, k = (width + height) / 100 and at most 4 (halved, then divided by
// 50, each towards zero). A tile within it of the first landmass's is set
// again for each such tile. Then the landmasses are found again.
void separate_continents(Cpu& c, Map map) {
	constexpr uint32_t depth = 8;
	const uint32_t dx_at = c.esp - 8, dy_at = c.esp - 4;
	const int32_t k = plus(map.height(), map.width()) / 2 / 50;
	const int32_t side = (k > 4 ? 4 : k) * 2 + 5;
	const int32_t reach = times(side, side);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Place p = place_of(c, map, u32(i), "map_separate_continents");
		if (landmass_of(c, depth, tile_at_xy(c, depth, map, p.x, p.y)) != 1 || reach <= 1) continue;
		const int32_t x = p.x & 0xffff, y = p.y & 0xffff;
		for (int32_t n = 1; n < reach; ++n) {
			const Place d = offset_of(c, depth, n, dx_at, dy_at);
			Place q;
			if (neighbor(map, x, y, d.x, d.y, q) && landmass_of(c, depth, tile_at_xy(c, depth, map, q.x, q.y)) == 0)
				set_terrain(c, depth, tile_by_index(c, depth, map, i), sea);
		}
	}
	virtual_at(c, depth, map.addr, Map::find_landmasses_slot);
}

// Each pass looks at the 8 neighbours until one answers, in the tiles'
// order, so that a tile made coast is coast to the tiles after it.
void make_coasts(Cpu& c, Map map) {
	constexpr uint32_t depth = 8;
	const uint32_t dx_at = c.esp - 8, dy_at = c.esp - 4;
	const auto any_neighbor = [&](int32_t index, auto&& test) {
		const Place p = place_of(c, map, u32(index), "map_make_coasts");
		const int32_t x = p.x & 0xffff, y = p.y & 0xffff;
		for (int32_t n = 1; n < 9; ++n) {
			const Place d = offset_of(c, depth, n, dx_at, dy_at);
			Place q;
			if (neighbor(map, x, y, d.x, d.y, q) && test(tile_at_xy(c, depth, map, q.x, q.y))) return true;
		}
		return false;
	};
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		const int32_t index = static_cast<int32_t>(i & 0xffff);
		if (!is_water(c, depth, tile_by_index(c, depth, map, index))) continue;
		if (any_neighbor(index, [&](Tile t) { return !is_water(c, depth, t); }))
			set_terrain(c, depth, tile_by_index(c, depth, map, index), coast);
	}
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		const int32_t index = static_cast<int32_t>(i & 0xffff);
		if (terrain_of(c, depth, tile_by_index(c, depth, map, index)) != ocean) continue;
		if (!any_neighbor(index, [&](Tile t) { return terrain_of(c, depth, t) == coast; })) continue;
		const Tile t = tile_by_index(c, depth, map, index);
		if (!(virtual_at(c, depth, t.addr, Tile::get_features) & feature_deep)) set_terrain(c, depth, t, sea);
	}
}

// A breadth-first walk from each tile not yet in one, through a queue of
// tile indices (words) as long as the map's tiles. The water's tiles are
// joined through the four tiles that share an edge with them (dx, dy of
// (1, -1), (1, 1), (-1, 1), (-1, -1)), the land's through the eight. Each
// landmass is a local CONT record that the map's list copies, by its index
// in the list at the walk's start, and its count of tiles.
void find_landmasses(Cpu& c, Map map) {
	// The local landmass and the offsets of neighbor_offset are in the frame
	// (at the same places in both releases), and the calls below them.
	constexpr uint32_t depth = 0x3c;
	const Continent local(c, c.esp - 0x34);
	const uint32_t dx_at = c.esp - 0x3c, dy_at = c.esp - 0x38;
	constexpr int32_t edge_dx[] = {1, 1, -1, -1}, edge_dy[] = {-1, 1, 1, -1};

	method_at(c, depth, civ3_continent_construct, local.addr);
	const uint32_t queue = direct_at<crt::operator_new>(c, depth, u32(map.tile_count()) * 2).addr;
	virtual_at(c, depth, map.addr, Map::clear_continents_slot);
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i)
		virtual_at(c, depth, tile_by_index(c, depth, map, static_cast<int32_t>(i & 0xffff)).addr, Tile::set_landmass,
		           {0xffffffff});

	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		const int32_t start = static_cast<int32_t>(i & 0xffff);
		if (landmass_of(c, depth, tile_by_index(c, depth, map, start)) != -1) continue;
		const uint32_t water = static_cast<uint8_t>(
			virtual_at(c, depth, tile_by_index(c, depth, map, start).addr, Tile::is_water));
		const int32_t id = continent_count(map);
		method_at(c, depth, civ3_continent_reset, local.addr, {water});
		virtual_at(c, depth, tile_by_index(c, depth, map, start).addr, Tile::set_landmass, {u32(id)});
		++local.tile_count();
		uint32_t head = 0, tail = 1;
		rc::wr16(c.mem, queue, static_cast<uint16_t>(i));
		const auto join = [&](const Place& q) {
			const Tile t = tile_at_xy(c, depth, map, q.x, q.y);
			if (is_water(c, depth, t) != (water != 0) || landmass_of(c, depth, t) == static_cast<int16_t>(id)) return;
			const uint32_t index = (u32(map.width() >> 1) * u32(q.y) + ((u32(q.x) & 0xffff) >> 1)) & 0xffff;
			rc::wr16(c.mem, queue + (tail & 0xffff) * 2, static_cast<uint16_t>(index));
			virtual_at(c, depth, tile_by_index(c, depth, map, static_cast<int32_t>(index)).addr, Tile::set_landmass,
			           {u32(id)});
			++local.tile_count();
			++tail;
		};
		do {
			const Place p = place_of(c, map, rc::rd16(c.mem, queue + (head & 0xffff) * 2), "map_find_landmasses");
			++head;
			const int32_t x = p.x & 0xffff, y = p.y & 0xffff;
			Place q;
			if (water) {
				for (int k = 0; k < 4; ++k)
					if (neighbor(map, x, y, edge_dx[k], edge_dy[k], q)) join(q);
			} else {
				for (int32_t n = 1; n < 9; ++n) {
					const Place d = offset_of(c, depth, n, dx_at, dy_at);
					if (neighbor(map, x, y, d.x, d.y, q)) join(q);
				}
			}
		} while (static_cast<uint16_t>(tail) > static_cast<uint16_t>(head));
		virtual_at(c, depth, map.addr, Map::add_continent_slot, {local.addr});
	}
	virtual_at(c, depth, map.addr, Map::finish_sorted_continents_slot);
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(queue));
	local.item_vtable() = globals::list_item_vtable;
	method_at(c, depth, civ3_dataio_destruct, local.addr);
}

} // namespace civ3::map

CIV3_ADAPTER(noise_map_fill, civ3::noise::fill);
CIV3_ADAPTER(noise_map_carve, civ3::noise::carve);
CIV3_ADAPTER(noise_map_at, civ3::noise::at);
CIV3_ADAPTER(noise_map_threshold, civ3::noise::threshold);
CIV3_ADAPTER(map_reset_terrain, civ3::map::reset_terrain);
CIV3_ADAPTER(map_finalize_settings, civ3::map::finalize_settings);
CIV3_ADAPTER(map_make_land, civ3::map::make_land);
CIV3_ADAPTER(map_separate_continents, civ3::map::separate_continents);
CIV3_ADAPTER(map_make_coasts, civ3::map::make_coasts);
CIV3_ADAPTER(map_find_landmasses, civ3::map::find_landmasses);

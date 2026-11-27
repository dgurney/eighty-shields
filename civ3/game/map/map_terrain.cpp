// Map generation's land terrain and its fixes: hills and mountains, the
// regions of each landmass, their climate's terrain, forests and snow-capped
// mountains, the bonus grassland, and the map's slot 0x80, which fixes what
// the terrain's art can't draw.
//
// Each step seeds a random generator of its own from the map's seed (and a
// tile's index or a region's) and draws from it in the original's order.
// The generators, the noise maps and the offsets that neighbor_offset gives
// stay in the frame, where their addresses are passed on, and the calls go
// below them.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "platform/file.h"
#include "platform/process.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/save.h"

#include <array>

namespace {
namespace source_literals {

CIV3_STRING(str_civ3xinf_dat, "Civ3XInf.dat");
CIV3_STRING(str_fixed_1st_try, "* * * * * * * * * * * * * * * * Fixed on 1st try!\n");
CIV3_STRING(str_fixed_2nd_try, "* * * * * * * * * * * * * * * * Fixed on 2nd try!\n");
CIV3_STRING(str_fixed_3rd_try, "* * * * * * * * * * * * * * * * Fixed on 3rd try!\n");
CIV3_STRING(str_jaimo_zip, "Extras\\Jaimo.zip");

} // namespace source_literals
} // namespace

namespace {

using civ3::Map;
using civ3::NoiseMap;
using civ3::Random;
using civ3::Tile;
using civ3::WorldCharacteristics;

// A draw of `limit`, as the callers compare it: its low word.
uint16_t draw(Random rng, uint32_t limit) {
	return static_cast<uint16_t>(civ3::random::draw(rng, limit));
}
void step(Random rng, int times_) {
	for (int k = 0; k < times_; ++k) civ3::random::step(rng);
}

// A tile's place, by the low word of its index: rows of width / 2 tiles,
// whose x are even in even rows and odd in odd ones. The original divides
// with idiv.
using Place = civ3::map::TileCoords;
// x + dx and y + dy, wrapped once where the map wraps that way.
Place wrapped(Map map, int32_t x, int32_t y, int32_t dx, int32_t dy) {
	const uint32_t wraps = map.wrap_flags();
	int32_t nx = x + dx, ny = y + dy;
	if (wraps & Map::wraps_x) {
		const int32_t width = map.width();
		if (nx < 0) nx = width + nx;
		else if (nx >= width) nx = nx - width;
	}
	if (wraps & Map::wraps_y) {
		const int32_t height = map.height();
		if (ny < 0) ny = height + ny;
		else if (ny >= height) ny = ny - height;
	}
	return {nx, ny};
}
// Whether a place is on the map; some of the steps ask it of the low words
// of its coordinates.
bool on_map(Map map, const Place& p) { return p.x >= 0 && p.x < map.width() && p.y >= 0 && p.y < map.height(); }
bool on_map16(Map map, const Place& p) {
	return static_cast<int32_t>(static_cast<uint32_t>(p.x) & 0xffff) < map.width() &&
	       static_cast<int32_t>(static_cast<uint32_t>(p.y) & 0xffff) < map.height();
}

// The index of the tile at a place, as the map's tile_xy computes it.

// The offset of the n-th tile around one (neighbor_offset), through the
// dwords at dx_at and dy_at, which it writes.
Place offset_of(int32_t n, civ3::Local<int32_t> dx_at, civ3::Local<int32_t> dy_at) {
	civ3::map::neighbor_offset(n, dx_at.ptr(), dy_at.ptr());
	return {dx_at.get(), dy_at.get()};
}

// The four tiles that share an edge with a tile, (dx, dy), as the table at
// 0x0067055c has them.
constexpr int32_t edge_dx[] = {1, 1, -1, -1}, edge_dy[] = {-1, 1, 1, -1};

Tile at_xy(Map map, int32_t x, int32_t y) {
	return civ3::map::tile_xy(map, x, y);
}
Tile at_index(Map map, uint32_t index) {
	return civ3::map::tile_unchecked(map, static_cast<int32_t>(index));
}
uint16_t landmass_of(Tile t) {
	return static_cast<uint16_t>(t.get_landmass());
}
int32_t terrain_of(Tile t) {
	return static_cast<int32_t>(t.terrain_type());
}
int32_t base_of(Tile t) { return static_cast<int32_t>(t.base_terrain()); }
// The terrain set at the tile, the map's display told at (x, y), or nothing
// for -1.
void set_terrain(Tile t, int32_t terrain, int32_t x = -1, int32_t y = -1) {
	t.set_terrain_at(terrain, x, y);
}
void set_feature(Tile t, uint32_t bits) {
	t.set_flags(static_cast<int32_t>(Tile::features), bits, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
}
bool hilly(int32_t terrain) { return terrain == Tile::hills || terrain == Tile::mountains || terrain == Tile::volcano; }

// The features' bits that these steps set and read: the bonus shield of a
// grassland (map_shield_yield_at adds one to grassland with it); the
// snow-capped mountains and the pine forests; and a tile that the fixes
// keep as it is, changing its neighbour instead (change_tile_terrain marks a
// changed tile's neighbours with it around its call of slot 0x80, and
// Map_impl_generate clears it after its own).
constexpr uint32_t bonus_shield = 1u << 16, snowcap = 1u << 20, pine = 1u << 21, kept = 1u << 22;

// The tiles' indices at `order`, words, shuffled: each in turn swapped with
// one at or after it, drawn from `rng`.
void shuffle_words(Map map, Random rng, civ3::gaddr<uint16_t> order) {
	if (!map.tile_count()) return;
	uint32_t i = 0;
	do {
		const uint32_t j = draw(rng, static_cast<uint32_t>(map.tile_count()) - i) + i;
		if (static_cast<uint16_t>(j) != static_cast<uint16_t>(i)) {
			swap(civ3::elements(order)[j & 0xffff], civ3::elements(order)[i & 0xffff]);
		}
		++i;
	} while (static_cast<uint16_t>(i) < map.tile_count());
}


// The four words at the end of grow_region's frame, which a look leaves for
// the next look and the next call to read: make_regions carries them from
// one call to the next here, as the calls between them may write anything
// below their esp. Null outside make_regions, where grow_region takes the
// words its frame holds.
std::array<uint16_t, 4>* around_carried = nullptr;

} // namespace

namespace civ3::map {

// The noise map's thresholds cut it into bands, by the final age: the
// tiles in the band from `low` to `high` and in that from `hills` to
// `mountains` become hills, those from `mountains` to `top` mountains, or
// volcanoes for a draw of 100 at or above `chance`. The draws before them,
// one per tile, are of a shuffle whose order nothing reads.
void make_hills(Map map) {
	civ3::storage_t<NoiseMap> noise_storage{};
	const NoiseMap noise = civ3::local_view<NoiseMap>(noise_storage);
	civ3::storage_t<Random> rng_storage{};
	const Random rng = civ3::local_view<Random>(rng_storage);
	noise::fill(noise, map.width().get(), map.height().get(), 2, uint32_t{NoiseMap::wraps_x}, map.seed() + 0x9a2112, NoiseMap(0));
	rng.state() = static_cast<uint32_t>(map.seed()) + 0xd431;
	if (map.tile_count()) {
		uint32_t i = 0;
		do {
			draw(rng, static_cast<uint32_t>(map.tile_count()) - i);
			++i;
		} while (static_cast<uint16_t>(i) < map.tile_count());
	}
	const auto cut = [&](uint8_t percent) {
		return static_cast<uint8_t>(noise::threshold(noise, percent));
	};
	uint8_t low, high, hills, mountains, top, chance;
	switch (map.world().final_age()) {
	case 0:
		low = cut(0x12), high = cut(0x1c), hills = cut(0x37), mountains = cut(0x41), top = cut(0x4d), chance = 0x5e;
		break;
	case 1:
		low = cut(0x14), high = cut(0x19), hills = cut(0x3f), mountains = cut(0x46), chance = 0x60, top = cut(0x4d);
		break;
	default:
		low = cut(0x15), high = cut(0x18), hills = cut(0x42), mountains = cut(0x46), chance = 0x62, top = cut(0x4a);
		break;
	}
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		const Place p = civ3::map::tile_coords(map, i, "map_make_hills");
		if (terrain_of(at_xy(map, p.x, p.y)) != Tile::grassland) continue;
		const uint8_t v =
			static_cast<uint8_t>(noise::at(noise, static_cast<int32_t>(static_cast<uint32_t>(p.x) & 0xffff), static_cast<int32_t>(static_cast<uint32_t>(p.y) & 0xffff)));
		if (v > top) continue;
		int32_t terrain;
		if (v >= mountains) {
			terrain = draw(rng, 100) < chance ? Tile::mountains : Tile::volcano;
		} else if (v >= hills || (v <= high && v >= low)) {
			terrain = Tile::hills;
		} else {
			continue;
		}
		set_terrain(at_index(map, i & 0xffff), terrain);
	}
}

// The tiles in a shuffled order (a generator seeded with the seed plus
// 0xd431); each land tile in no region yet starts one of its landmass, the
// next of its count. Where a landmass already has 0xffff regions, which
// takes as many calls, a tile joins the region of a tile that shares an
// edge with one of the same landmass after it in the order (from a random
// one of the four), else of any neighbour (from a random one of the
// eight), until it has one.
void make_regions(Map map) {
	// The generator and neighbor_offset's offsets in the frame; grow_region
	// is called where the original calls it, and the words it leaves at its
	// frame's end, which its next call reads again as the original's does,
	// are carried from one call to the next (around_carried).
	civ3::storage_t<Random> rng_storage{};
	const Random rng = civ3::local_view<Random>(rng_storage);
	civ3::storage_t<int32_t> dx_at_storage{};
	civ3::Local<int32_t> dx_at = civ3::local_view<int32_t>(dx_at_storage);
	civ3::storage_t<int32_t> dy_at_storage{};
	civ3::Local<int32_t> dy_at = civ3::local_view<int32_t>(dy_at_storage);
	constexpr const char* fn = "map_make_regions";

	const gaddr<uint16_t> order = crt::operator_new((static_cast<uint32_t>(map.tile_count()) & 0xffff) << 1).as<uint16_t>();
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		map.tile_regions()[i & 0xffff] = 0xffff;
		civ3::elements(order)[(i & 0xffff)] = static_cast<uint16_t>(i);
	}
	for (uint32_t k = 0; static_cast<int32_t>(k & 0xffff) < continent_count(map); ++k)
		map.landmass_regions()[k & 0xffff] = 0;
	rng.state() = static_cast<uint32_t>(map.seed()) + 0xd431;
	shuffle_words(map, rng, order);
	// The words grow_region keeps at its frame's end: no region before the
	// map's first look, where the original's hold what the shuffle left at
	// that depth (docs/re/departures.md, "The map's first region choice").
	std::array<uint16_t, 4> around{0xffff, 0xffff, 0xffff, 0xffff};
	around_carried = &around;
	struct Done {
		~Done() { around_carried = nullptr; }
	} done;

	const auto at = [&](uint32_t j) { return uint32_t{civ3::elements(order)[(j & 0xffff)].get()}; };
	const auto region_of = [&](uint32_t index) { return uint16_t{map.tile_regions()[index & 0xffff]}; };
	const auto landmass_at = [&](uint32_t index) { return landmass_of(at_index(map, index)); };
	// Tile j joins the region of a neighbour of its landmass that has one:
	// of the four that share an edge with it (`edges`), or of the eight.
	const auto join = [&](uint32_t i, uint32_t j, bool edges) {
		if (landmass_at(at(j)) != landmass_at(at(i))) return false;
		const uint32_t index = at(j);
		if (region_of(index) < 0xffff) return false;
		const Place p = civ3::map::tile_coords(map, index, fn);
		const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(p.x) & 0xffff), y = static_cast<int32_t>(static_cast<uint32_t>(p.y) & 0xffff);
		uint8_t d = static_cast<uint8_t>(draw(rng, edges ? 4 : 8));
		for (uint32_t k = 0; static_cast<uint16_t>(k) < (edges ? 4 : 8); ++k, ++d) {
			d = edges ? d % 4 : d % 8;
			Place q;
			if (edges) {
				q = wrapped(map, x, y, edge_dx[d], edge_dy[d]);
			} else {
				const Place o = offset_of(d + 1, dx_at, dy_at);
				q = wrapped(map, x, y, o.x, o.y);
			}
			if (!on_map16(map, q)) continue;
			const Tile n = at_xy(map, q.x, q.y);
			if (landmass_of(at_xy(map, p.x, p.y)) != landmass_of(n)) continue;
			const uint16_t r = region_of(static_cast<uint32_t>(civ3::map::tile_index(map, q.x, q.y)));
			if (r < 0xffff) {
				map.tile_regions()[at(j)] = r;
				return true;
			}
		}
		return false;
	};

	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		if (region_of(at(i)) < 0xffff) continue;
		if ((at_index(map, at(i)).is_water() != 0)) continue;
		const int16_t land = static_cast<int16_t>(landmass_at(at(i)));
		if (map.landmass_regions()[land] < 0xffff) {
			const uint32_t index = at(i);
			const Place p = civ3::map::tile_coords(map, index, fn);
			const uint16_t region = map.landmass_regions()[static_cast<int16_t>(landmass_at(index & 0xffff))];
			grow_region(map, static_cast<int32_t>(static_cast<uint32_t>(p.x) & 0xffff), static_cast<int32_t>(static_cast<uint32_t>(p.y) & 0xffff), region);
			continue;
		}
		if (region_of(at(i)) < 0xffff) continue;
		do {
			bool joined = false;
			for (uint32_t j = i; static_cast<uint16_t>(j) < map.tile_count(); ++j) joined |= join(i, j, true);
			if (!joined)
				for (uint32_t j = i; static_cast<uint16_t>(j) < map.tile_count(); ++j)
					if (join(i, j, false)) break;
		} while (region_of(at(i)) >= 0xffff);
	}
	crt::operator_delete(order);
}

// The generator is seeded with the seed plus 29 times the region, stepped
// four times. Each of the sixteen walks starts at (x, y), wrapped, and steps
// from a random one of the four tiles that share an edge with the tile,
// trying them in turn; where none will do, the walks end. Where fewer than
// four tiles joined, it gives tiles away again (below): the four words at
// the end of the frame hold the regions of the tiles around one, set only
// for those on the map, so that one off the map keeps the last value
// there, of an earlier look or call, as in the original; before the map's
// first look make_regions sets them to no region (docs/re/departures.md,
// "The map's first region choice").
void grow_region(Map map, int32_t x, int32_t y, uint16_t region) {
	civ3::storage_t<Random> rng_storage{};
	const Random rng = civ3::local_view<Random>(rng_storage);
	civ3::storage_t<int32_t> dx_at_storage{};
	civ3::Local<int32_t> dx_at = civ3::local_view<int32_t>(dx_at_storage);
	civ3::storage_t<int32_t> dy_at_storage{};
	civ3::Local<int32_t> dy_at = civ3::local_view<int32_t>(dy_at_storage);
	civ3::storage_t<uint16_t[4]> around_storage{};
	const auto around = civ3::local_view<uint16_t[4]>(around_storage);
	const auto region_at = [&](const Place& p) -> Field<uint16_t> {
		return map.tile_regions()[static_cast<uint32_t>(civ3::map::tile_index(map, p.x, p.y))];
	};
	const auto same_land = [&](const Place& a, const Place& b) {
		const Tile tb = at_xy(map, b.x, b.y);
		return landmass_of(at_xy(map, a.x, a.y)) == landmass_of(tb);
	};
	const auto kind_at = [&](const Place& p) {
		return static_cast<uint8_t>(at_xy(map, p.x, p.y).is_hills_or_mountains());
	};

	if (around_carried)
		for (uint32_t q = 0; q < 4; ++q) around[q] = (*around_carried)[q];
	uint8_t placed = 0, before = 0;
	rng.state() = static_cast<uint32_t>(map.seed()) + uint32_t{region} * 29;
	step(rng, 4);
	for (uint32_t walk = 0; static_cast<uint16_t>(walk) < 16; ++walk) {
		Place at = wrapped(map, x, y, 0, 0);
		uint8_t steps = 0;
		const uint8_t kind = kind_at({x, y});
		bool stuck = false;
		while (region_at(at) != 0xffff) {
			uint8_t d = static_cast<uint8_t>(draw(rng, 4));
			bool moved = false;
			for (int32_t k = 0; k < 4; ++k, ++d) {
				d %= 4;
				const Place to = wrapped(map, at.x, at.y, edge_dx[d], edge_dy[d]);
				if (!on_map(map, to) || !same_land(at, to) || kind_at(to) != kind) continue;
				const uint16_t r = region_at(to);
				if (r < 0xffff && r != region) continue;
				moved = true;
				at = to;
				break;
			}
			if (!moved) {
				stuck = true;
				break;
			}
			if (++steps >= 3) break;
		}
		if (stuck) break;
		if (steps >= 3) continue;
		region_at(at) = region;
		++placed;
	}

	// The tiles at neighbour 1 and 0 of (x, y) (its first neighbour, then
	// itself) that are in the region leave it for the region that the most
	// of the four around them are in, or else the last of them in one,
	// while that keeps changing the count and it is under four.
	if (placed < 4) {
		do {
			if (placed == before) break;
			before = placed;
			for (int32_t n = 1; n >= 0; --n) {
				const Place o = offset_of(n, dx_at, dy_at);
				const Place p = wrapped(map, x, y, o.x, o.y);
				if (!on_map(map, p) || !same_land({x, y}, p) || region_at(p) != region) continue;
				for (int32_t q = 0; q < 4; ++q) {
					const Place e = wrapped(map, p.x, p.y, edge_dx[q], edge_dy[q]);
					if (!on_map(map, e)) continue;
					Field<uint16_t> slot = around[q];
					slot = 0xffff;
					if (!same_land({x, y}, e)) continue;
					const uint16_t r = region_at(e);
					if (r != region) slot = r;
				}
				uint16_t a[4];
				for (int32_t q = 0; q < 4; ++q) a[q] = around[q].get();
				constexpr uint16_t none = 0xffff;
				uint16_t to;
				if (a[0] != none && (a[0] == a[1] || a[0] == a[2] || a[0] == a[3])) to = a[0];
				else if (a[1] != none && (a[1] == a[2] || a[1] == a[3])) to = a[1];
				else if (a[2] != none && a[2] == a[3]) to = a[2];
				else if (a[3] != none) to = a[3];
				else if (a[2] != none) to = a[2];
				else if (a[1] != none) to = a[1];
				else if (a[0] != none) to = a[0];
				else continue;
				region_at(p) = to;
				--placed;
			}
		} while (placed < 4);
	}
	if (placed) ++map.landmass_regions()[static_cast<int16_t>(landmass_of(at_xy(map, x, y)))];
	if (around_carried)
		for (uint32_t q = 0; q < 4; ++q) (*around_carried)[q] = around[q].get();
}

// A tile's chill is its latitude, 0 at the middle row and 90 at the edges
// (180 * |height / 2 - y| / height), plus a noise map's value less 128,
// times 30 / 256; within two tiles of water it changes: in the band from
// 23 to 47 two more per step nearer, else one less. The final temperature and
// climate set the bands: of jungle below `jungle`, of desert and of plains
// between their bounds, and grassland else; above `cold` the features' pine
// forest, and tundra where the latitude is above `tundra`; between the
// middle of `jungle` and `cold` a pine forest one time in two; below
// `marsh`, grassland and jungle become marsh by a draw of 100, more likely
// near water. The tiles go in a shuffled order (a generator seeded with the
// seed plus 0xf0ff3), and each terrain spreads over the tile's region.
// Then forests where a second noise map is between its 70th and 100th
// percentiles (10 lower for plains), but not on desert, hills, mountains,
// volcanoes, jungle or marsh; and a mountain gets snow where a draw of 100
// is under a chance of 50 that halves at each ring, for each tile within
// three of it that is tundra or (within two) snow-capped.
// The frame's locals are at places of their own (the original's frame is 4
// bytes deeper, its offsets 8 lower).
void make_climate(Map map) {
	civ3::storage_t<NoiseMap> noise_storage{};
	const NoiseMap noise = civ3::local_view<NoiseMap>(noise_storage);
	civ3::storage_t<Random> rng_storage{};
	const Random rng = civ3::local_view<Random>(rng_storage);
	civ3::storage_t<int32_t> dx_at_storage{};
	civ3::Local<int32_t> dx_at = civ3::local_view<int32_t>(dx_at_storage);
	civ3::storage_t<int32_t> dy_at_storage{};
	civ3::Local<int32_t> dy_at = civ3::local_view<int32_t>(dy_at_storage);
	constexpr const char* fn = "map_make_climate";
	const WorldCharacteristics w = map.world();

	// The bands, by the final temperature and climate: a value outside 0 to 2,
	// which finalize_settings never leaves, would leave the original's locals
	// unset.
	int32_t jungle = 0, cold = 0, tundra = 0, marsh = 0, marsh_near = 0;
	switch (w.final_temperature()) {
	case 0: jungle = 3, cold = 0x23, tundra = 0x2d, marsh = 10, marsh_near = 3; break;
	case 1: jungle = 4, cold = 0x32, tundra = 0x3c, marsh = 12, marsh_near = 5; break;
	case 2: jungle = 5, cold = 0x37, tundra = 0x41, marsh = 0x10, marsh_near = 7; break;
	default: break;
	}
	int32_t jungle_marsh = 0, grass_marsh = 0, plains_low = 0, plains_high = 0, desert_low = 0, desert_high = 0;
	switch (w.final_aridity()) {
	case 0:
		jungle_marsh = 7, grass_marsh = 2, jungle = jungle - 1;
		plains_low = 12, plains_high = 0x2c, desert_low = 0xd, desert_high = 0x22;
		break;
	case 1:
		jungle_marsh = 10, grass_marsh = 5;
		plains_low = 0xe, plains_high = 0x2a, desert_low = 0x11, desert_high = 0x1e;
		break;
	case 2:
		jungle_marsh = 0xf, grass_marsh = 8, jungle = jungle + 2;
		plains_low = 0x10, plains_high = 0x28, desert_low = 0x14, desert_high = 0x1b;
		break;
	default: break;
	}
	const int32_t middle = (cold + jungle) / 2;

	const uint32_t count = map.tile_count();
	const gaddr<uint16_t> order = crt::operator_new((count & 0xffff) << 1).as<uint16_t>();
	const gaddr<uint8_t> visited = crt::operator_new(static_cast<uint32_t>(map.tile_count()) & 0xffff).as<uint8_t>();
	rng.state() = static_cast<uint32_t>(map.seed()) + 0xf0ff3;
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		civ3::elements(order)[(i & 0xffff)] = static_cast<uint16_t>(i);
		civ3::elements(visited)[(i & 0xffff)] = 0;
	}
	const uint32_t flags = (map.wrap_flags() & Map::wraps_y) ? NoiseMap::wraps_x | NoiseMap::wraps_y
	                                                         : NoiseMap::wraps_x | NoiseMap::low_poles;
	const auto fill = [&](int32_t frequency, uint32_t seed) {
		noise::fill(noise, map.width().get(), map.height().get(), frequency, flags, static_cast<int32_t>(seed), NoiseMap(0));
	};
	const auto noise_at = [&](int32_t x, int32_t y) {
		return static_cast<int32_t>(noise::at(noise, x, y) & 0xff);
	};
	fill(3, static_cast<uint32_t>(map.seed()) + 0x1e1735);
	shuffle_words(map, rng, order);

	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		const uint32_t index = civ3::elements(order)[(i & 0xffff)].get();
		const Place p = civ3::map::tile_coords(map, index, fn);
		const int32_t x16 = static_cast<int32_t>(static_cast<uint32_t>(p.x) & 0xffff), y16 = static_cast<int32_t>(static_cast<uint32_t>(p.y) & 0xffff);
		const int32_t height = map.height();
		int32_t from_middle = height / 2 - y16;
		from_middle = from_middle < 0 ? 0 - from_middle : from_middle;
		const int32_t latitude = civ3::checked_div(from_middle * 180, height, fn);
		const int32_t v = noise_at(x16, y16) - 0x80;
		int32_t chill = latitude + (v * 30) / 256;
		if ((at_xy(map, p.x, p.y).is_water() != 0)) continue;

		// 2 next to water, 1 two tiles from it, else 0.
		uint8_t near = 0;
		for (uint32_t n = 1; static_cast<uint16_t>(n) < 25; ++n) {
			const Place o = offset_of(static_cast<int32_t>(n & 0xffff), dx_at, dy_at);
			const Place q = wrapped(map, x16, y16, o.x, o.y);
			if (!on_map16(map, q)) continue;
			if ((at_xy(map, q.x, q.y).is_water() != 0)) {
				near = static_cast<uint16_t>(n) < 9 ? 2 : 1;
				break;
			}
		}
		chill = chill >= 0x17 && chill < 0x30 ? chill + near * 2 : chill - near;

		const auto tile = [&] { return at_index(map, index); };
		if (chill > cold) set_feature(tile(), pine);
		else if (chill > middle && draw(rng, 100) < 0x32) set_feature(tile(), pine);
		if (civ3::elements(visited)[index].get()) continue;

		int32_t terrain = Tile::grassland;
		if (chill > plains_low && chill < plains_high) terrain = Tile::plains;
		if (chill > desert_low && chill < desert_high) terrain = Tile::desert;
		if (chill < jungle) terrain = Tile::jungle;
		else if (chill > cold && latitude > tundra) terrain = Tile::tundra;
		if (chill < marsh && (terrain == Tile::grassland || terrain == Tile::jungle)) {
			const int32_t base = terrain == Tile::grassland ? grass_marsh : jungle_marsh;
			const int32_t share = near * marsh_near + base;
			if (int32_t{draw(rng, 100)} < share) terrain = Tile::marsh;
		}
		spread_terrain(map, x16, y16, terrain, visited);
	}

	fill(5, static_cast<uint32_t>(map.seed()) + 0x34b59e);
	const int32_t forest_low = noise::threshold(noise, uint8_t{0x46}) & 0xff;
	const int32_t forest_high = noise::threshold(noise, uint8_t{0x64}) & 0xff;
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		const uint32_t index = i & 0xffff;
		if (base_of(at_index(map, index)) == Tile::desert) continue;
		const int32_t terrain = terrain_of(at_index(map, index));
		if (terrain == Tile::jungle || hilly(terrain) || terrain == Tile::marsh) continue;
		const Place p = civ3::map::tile_coords(map, index, fn);
		if ((at_xy(map, p.x, p.y).is_water() != 0)) continue;
		int32_t v = noise_at(static_cast<int32_t>(static_cast<uint32_t>(p.x) & 0xffff), static_cast<int32_t>(static_cast<uint32_t>(p.y) & 0xffff));
		if (terrain == Tile::plains) v -= 10;
		if (v < forest_low || v > forest_high) continue;
		set_terrain(at_index(map, index), Tile::forest);
	}

	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		const uint32_t index = i & 0xffff;
		if (terrain_of(at_index(map, index)) != Tile::mountains) continue;
		const Place p = civ3::map::tile_coords(map, index, fn);
		const int32_t x16 = static_cast<int32_t>(static_cast<uint32_t>(p.x) & 0xffff), y16 = static_cast<int32_t>(static_cast<uint32_t>(p.y) & 0xffff);
		uint8_t chance = 0x32;
		for (uint32_t n = 0; static_cast<uint16_t>(n) < 0x31; ++n) {
			const Place o = offset_of(static_cast<int32_t>(n & 0xffff), dx_at, dy_at);
			const Place q = wrapped(map, x16, y16, o.x, o.y);
			if (!on_map16(map, q)) continue;
			const uint16_t ring = static_cast<uint16_t>(n);
			if (ring == 9 || ring == 0x19) chance >>= 1;
			if (base_of(at_xy(map, q.x, q.y)) != Tile::tundra) {
				if (ring >= 0x19) continue;
				if (!static_cast<uint8_t>(at_xy(map, q.x, q.y).is_snowcapped())) continue;
			}
			if (draw(rng, 100) < chance) {
				set_feature(at_index(map, index), snowcap);
				break;
			}
		}
	}
	crt::operator_delete(order);
	crt::operator_delete(visited);
}

// Recursive, depth first, in neighbor_offset's order of the eight.
void spread_terrain(Map map, int32_t x, int32_t y, int32_t terrain, gaddr<uint8_t> visited) {
	civ3::storage_t<int32_t> dx_at_storage{};
	civ3::Local<int32_t> dx_at = civ3::local_view<int32_t>(dx_at_storage);
	civ3::storage_t<int32_t> dy_at_storage{};
	civ3::Local<int32_t> dy_at = civ3::local_view<int32_t>(dy_at_storage);
	const uint32_t here = static_cast<uint32_t>(civ3::map::tile_index(map, x, y));
	civ3::elements(visited)[here] = 1;
	const auto stops = [&](int32_t tx, int32_t ty) {
		return terrain_of(at_xy(map, tx, ty)) == Tile::hills ||
		       terrain_of(at_xy(map, tx, ty)) == Tile::mountains ||
		       terrain_of(at_xy(map, tx, ty)) == Tile::volcano;
	};
	if (stops(x, y)) return;
	if (terrain != Tile::grassland) set_terrain(at_xy(map, x, y), terrain);
	for (int32_t n = 1; n < 9; ++n) {
		const Place o = offset_of(n, dx_at, dy_at);
		const Place q = wrapped(map, x, y, o.x, o.y);
		if (!on_map(map, q)) continue;
		const Tile t = at_xy(map, x, y);
		if (landmass_of(at_xy(map, q.x, q.y)) != landmass_of(t)) continue;
		const uint32_t there = static_cast<uint32_t>(civ3::map::tile_index(map, q.x, q.y));
		if (map.tile_regions()[here] != map.tile_regions()[there].get()) continue;
		if (stops(q.x, q.y)) continue;
		if (civ3::elements(visited)[there].get()) continue;
		spread_terrain(map, q.x, q.y, terrain, visited);
	}
}

// The generator is the argument's slot, as in the original. The order is
// of dwords, swapped as the shuffles of words are.
void add_bonus_grassland(Map map, int32_t factor) {
	civ3::storage_t<Random> rng_storage{};
	const Random rng = civ3::local_view<Random>(rng_storage);
	rng.state() = (static_cast<uint32_t>(map.seed()) + 0x8cf78) * static_cast<uint32_t>(factor);
	const gaddr<uint32_t> order = crt::operator_new((static_cast<uint32_t>(map.tile_count()) & 0xffff) << 2).as<uint32_t>();
	for (uint32_t i = 0; static_cast<int32_t>(i) < int32_t{map.tile_count()}; ++i) civ3::elements(order)[i] = i;
	if (map.tile_count()) {
		uint32_t i = 0;
		do {
			const uint32_t j = (draw(rng, static_cast<uint32_t>(map.tile_count()) - i) & 0xffffu) + i;
			if (j != i) {
				swap(civ3::elements(order)[j], civ3::elements(order)[i]);
			}
			++i;
		} while (static_cast<int32_t>(i) < int32_t{map.tile_count()});
	}
	for (uint32_t i = 0; static_cast<int32_t>(i) < int32_t{map.tile_count()}; ++i) {
		const uint32_t index = civ3::elements(order)[i].get();
		if (base_of(at_index(map, index)) != Tile::grassland) continue;
		if (static_cast<int32_t>(at_index(map, index).get_resource()) != -1) continue;
		if (draw(rng, 3)) continue;
		set_feature(at_index(map, index), bonus_shield);
	}
	crt::operator_delete(order);
}

} // namespace civ3::map

namespace {

// Slot 0x80's chore: from the year
// 2003 on (GetLocalTime) and where Extras\Jaimo.zip can't be read,
// Civ3XInf.dat decompressed (a temporary file) and moved there; the move
// fails where there is no Extras folder, as in the GOG install. It is no
// generation: it changes no game state, but explode's work buffer is the
// heap's afterwards, so decompress is called where the original calls it,
// with the temporary file in slot 0x80's frame.
void unpack_jaimo() {
	civ3::storage_t<civ3::TempFile> temp_storage{};
	const civ3::TempFile temp = civ3::local_view<civ3::TempFile>(temp_storage);
	if (platform::timer::local_time().fields.tm_year + 1900 < 2003) return;
	if (civ3::crt::_access(::source_literals::str_jaimo_zip.ptr(), 4) != -1) return;
	temp.name().bytes()[0] = 0;
	const civ3::gaddr<const char> file =
		civ3::save::decompress_file(temp, ::source_literals::str_civ3xinf_dat.ptr(), nullptr);
	platform::file::rename(civ3::Bytes(file).str(), ::source_literals::str_jaimo_zip.get());
	civ3::save::temp_file_destruct(temp);
}

} // namespace

namespace civ3::map {

void fix_terrain(Map map) {
	fix_tundra_and_coasts(map);
	choose_terrain_art(map);
	unpack_jaimo();
}

// The first neighbour (of the eight) that is land other than tundra or
// grassland makes a tundra grassland, and the first that is land makes a
// sea or ocean coast. With bit 22 the tile stays as it is and each such
// neighbour changes instead: to grassland (forest again where it was
// forest), or to coast.
void fix_tundra_and_coasts(Map map) {
	civ3::storage_t<int32_t> dx_at_storage{};
	civ3::Local<int32_t> dx_at = civ3::local_view<int32_t>(dx_at_storage);
	civ3::storage_t<int32_t> dy_at_storage{};
	civ3::Local<int32_t> dy_at = civ3::local_view<int32_t>(dy_at_storage);
	constexpr const char* fn = "map_fix_tundra_and_coasts";
	for (uint32_t i = 0; static_cast<int32_t>(i) < int32_t{map.tile_count()}; ++i) {
		const auto tile = [&] { return at_index(map, i); };
		const auto marked = [&] { return (tile().get_features() & kept) != 0; };
		const bool tundra = base_of(tile()) == Tile::tundra;
		if (!tundra && base_of(tile()) != Tile::ocean && base_of(tile()) != Tile::sea) continue;
		const Place p = civ3::map::tile_coords(map, i, fn);
		const int32_t x16 = static_cast<int32_t>(static_cast<uint32_t>(p.x) & 0xffff), y16 = static_cast<int32_t>(static_cast<uint32_t>(p.y) & 0xffff);
		for (int32_t n = 1; n < 9; ++n) {
			const Place o = offset_of(n, dx_at, dy_at);
			const Place q = wrapped(map, x16, y16, o.x, o.y);
			if (!on_map(map, q)) continue;
			const Tile t = at_xy(map, q.x, q.y);
			if ((t.is_water() != 0)) continue;
			if (tundra) {
				if (base_of(t) == Tile::tundra || base_of(t) == Tile::grassland) continue;
				if (marked()) {
					const bool forest = terrain_of(t) == Tile::forest;
					set_terrain(t, Tile::grassland, q.x, q.y);
					if (forest) set_terrain(t, Tile::forest, q.x, q.y);
					continue;
				}
				const bool forest = terrain_of(tile()) == Tile::forest;
				set_terrain(tile(), Tile::grassland, x16, y16);
				if (forest) set_terrain(tile(), Tile::forest, x16, y16);
				break;
			}
			if (marked()) {
				set_terrain(t, Tile::coast, q.x, q.y);
				continue;
			}
			set_terrain(tile(), Tile::coast, x16, y16);
			break;
		}
	}
}

// A tile's art shows the four tiles around its north corner: (x, y - 2),
// (x - 1, y - 1), (x + 1, y - 1) and (x, y), each off the map as coast. A set
// of pictures shows two or three base terrains in 81 pictures, one of three
// for each of the four tiles (1, 3, 9 and 27 times it): the set by the
// terrains that meet (a draw where two sets would do), from a generator
// seeded with the seed plus 101 times the tile's index plus 0x1d9d3 and
// stepped five times. Where four base terrains meet, the tile takes one
// from above it: of the tile up and away from its row's side, else up and
// toward it, where it is land or water as the tile is, else of the tile
// two rows up, then making the tile two rows down coast where that is
// water; and where four still meet, set 6, picture 80.
// The frame's locals are at the original's places.
void choose_terrain_art(Map map) {
	civ3::storage_t<Random> rng2_storage{};
	civ3::storage_t<Random> rng_storage{};
	const Random rng = civ3::local_view<Random>(rng_storage), rng2 = civ3::local_view<Random>(rng2_storage);
	civ3::storage_t<int32_t> dx_at_storage{};
	civ3::Local<int32_t> dx_at = civ3::local_view<int32_t>(dx_at_storage);
	civ3::storage_t<int32_t> dy_at_storage{};
	civ3::Local<int32_t> dy_at = civ3::local_view<int32_t>(dy_at_storage);
	constexpr const char* fn = "map_choose_terrain_art";
	bool found_again = false;
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		const uint32_t index = i & 0xffff;
		const Place p = civ3::map::tile_coords(map, index, fn);
		rng.state() = static_cast<uint32_t>(map.seed()) + index * 101 + 0x1d9d3;
		step(rng, 5);
		const int32_t x16 = static_cast<int32_t>(static_cast<uint32_t>(p.x) & 0xffff), y16 = static_cast<int32_t>(static_cast<uint32_t>(p.y) & 0xffff);
		const auto corner = [&](int32_t k) { return wrapped(map, x16, y16, k / 2 - (k & 1), (k + 1) / 2 - 2); };
		const auto tile = [&] { return at_index(map, index); };

		// The counts of the 14 base terrains, then the four tiles' terrains,
		// as the original's frame has them: a base terrain of 14 or 15 counts
		// in the first two tiles' terrains.
		int32_t frame[18];
		int32_t* const counts = frame;
		int32_t* const terrains = frame + 14;
		int32_t kinds = 0;
		for (int32_t attempt = 0; attempt < 2; ++attempt) {
			for (int32_t k = 0; k < 4; ++k) {
				const Place q = corner(k);
				terrains[k] = on_map(map, q) ? base_of(at_xy(map, q.x, q.y)) : Tile::coast;
			}
			for (int32_t k = 0; k < 14; ++k) counts[k] = 0;
			for (int32_t k = 0; k < 4; ++k) ++frame[terrains[k]];
			kinds = 0;
			for (int32_t k = 0; k < 14; ++k) kinds += counts[k] != 0;
			if (kinds < 4) break;
			if (attempt != 0) continue;

			const bool odd = (static_cast<uint32_t>(p.y) & 1) != 0;
			const Tile self = at_xy(map, p.x, p.y);
			const auto take = [&](const Place& q, bool match, gaddr<const char> message) {
				if (!on_map(map, q)) return false;
				if (match && (at_xy(map, q.x, q.y).is_water() != 0) != (self.is_water() != 0))
					return false;
				const Tile from = at_xy(map, q.x, q.y);
				set_terrain(tile(), base_of(from), x16, y16);
				if (message) platform::process::debug_output(civ3::host_text(message));
				return true;
			};
			if (take(wrapped(map, x16, y16, odd ? 1 : -1, -1), true, ::source_literals::str_fixed_1st_try.ptr())) continue;
			if (take(wrapped(map, x16, y16, odd ? -1 : 1, -1), true, ::source_literals::str_fixed_2nd_try.ptr())) continue;
			if (!take(wrapped(map, x16, y16, 0, -2), false, 0)) continue;
			found_again = true;
			const Place below = wrapped(map, x16, y16, 0, 2);
			if (on_map(map, below) && (at_xy(map, below.x, below.y).is_water() != 0))
				set_terrain(at_xy(map, below.x, below.y), Tile::coast, below.x, below.y);
			platform::process::debug_output(civ3::host_text(::source_literals::str_fixed_3rd_try.ptr()));
		}

		// The set (-1 for none) and the picture.
		int32_t set = -1;
		uint32_t picture = 0;
		// The picture of the four tiles' terrains: per tile, 0 for `zero`, 1
		// for `one`, else 2.
		const auto digits = [&](int32_t zero, int32_t one) {
			uint32_t v = 0;
			for (int32_t k = 0, weight = 1; k < 4; ++k, weight *= 3)
				if (terrains[k] != zero) v += terrains[k] == one ? weight : 2 * weight;
			return v;
		};
		const int32_t water = counts[Tile::coast] + counts[Tile::sea] + counts[Tile::ocean];
		const auto pick = [&](uint32_t limit) { return int32_t{draw(rng, limit)}; };
		if (kinds >= 4) {
			set = 6, picture = 0x50;
		} else if (water >= 4) {
			// Sea 1, ocean 2, coast (or other) 0; all ocean or all sea is one
			// of 81 pictures of sets 8 and 7.
			set = 6;
			for (int32_t k = 0, weight = 1; k < 4; ++k, weight *= 3)
				picture += terrains[k] == Tile::sea ? weight : terrains[k] == Tile::ocean ? 2 * weight : 0;
			if (static_cast<uint16_t>(picture) == 0x50) set = 8, picture = static_cast<uint32_t>(int32_t{draw(rng, 0x51)});
			else if (static_cast<uint16_t>(picture) == 0x28) set = 7, picture = static_cast<uint32_t>(int32_t{draw(rng, 0x51)});
		} else {
			bool by_digits = true;
			if (counts[Tile::tundra]) {
				set = 0;
			} else if (kinds == 3) {
				set = water <= 0 ? 4 : !counts[Tile::grassland] ? 3 : counts[Tile::desert] ? 2 : 1;
			} else if (kinds == 2) {
				if (counts[Tile::grassland]) {
					if (counts[Tile::desert]) {
						set = pick(2) * 2 + 2;
					} else if (counts[Tile::plains]) {
						set = pick(2) * 3 + 1;
					} else {
						// Grassland and one other: of the four tiles, water is
						// 2, and hills, mountains or a volcano 1; any other is
						// 1 where one of the nine around it (itself among them)
						// is neither coast nor grassland, which are 0 else, but
						// for one time in four (a generator of the tile's own).
						// Where one stayed 0, set 5, else a set drawn of three.
						uint8_t smooth = 0;
						const int32_t drawn = pick(3);
						int32_t rough[4] = {0, 0, 0, 0};
						for (int32_t k = 0; k < 4; ++k) {
							const Place q = corner(k);
							if (!on_map(map, q)) continue;
							if (terrains[k] >= Tile::coast) {
								rough[k] = 2;
								continue;
							}
							if (terrain_of(at_xy(map, q.x, q.y)) == Tile::hills ||
							    terrain_of(at_xy(map, q.x, q.y)) == Tile::mountains ||
							    terrain_of(at_xy(map, q.x, q.y)) == Tile::volcano) {
								rough[k] = 1;
								continue;
							}
							uint8_t plain = 1;
							for (int32_t n = 0; n < 9; ++n) {
								const Place o = offset_of(n, dx_at, dy_at);
								const Place r = wrapped(map, q.x, q.y, o.x, o.y);
								if (!on_map(map, r)) continue;
								const int32_t t = terrain_of(at_xy(map, r.x, r.y));
								if (t == Tile::coast) continue;
								if (base_of(at_xy(map, r.x, r.y)) != Tile::grassland || hilly(t)) {
									plain = 0;
									rough[k] = 1;
								}
							}
							rng2.state() = static_cast<uint32_t>(map.seed()) + static_cast<uint32_t>(civ3::map::tile_index(map, q.x, q.y)) * 101 + 0x1d9d3;
							step(rng2, 5);
							if (plain && draw(rng2, 4) == 0) {
								rough[k] = 1;
								plain = 0;
							}
							smooth |= plain;
						}
						if (smooth) {
							set = 5;
							picture = static_cast<uint32_t>(rough[0] + rough[1] * 3 + rough[2] * 9 + rough[3] * 27);
							by_digits = false;
						} else {
							set = drawn;
						}
					}
				} else if (counts[Tile::desert]) {
					set = counts[Tile::plains] ? pick(2) + 3 : pick(2) + 2;
				} else if (counts[Tile::plains]) {
					set = pick(2) * 2 + 1;
				}
			} else if (counts[Tile::grassland]) {
				set = 5;
				int32_t v = 0;
				for (int32_t k = 0, weight = 1; k < 4; ++k, weight *= 3)
					v += static_cast<int32_t>(random::draw(rng, 2u)) * weight;
				picture = static_cast<uint32_t>(v);
				by_digits = false;
			} else if (counts[Tile::desert]) {
				set = pick(3) + 2;
			} else if (counts[Tile::plains]) {
				set = pick(3) + 1;
				if (set >= 2) ++set;
			}
			if (by_digits && set < 5) {
				switch (set) {
				case 0: picture = digits(Tile::tundra, Tile::grassland); break;
				case 1: picture = digits(Tile::plains, Tile::grassland); break;
				case 3: picture = digits(Tile::desert, Tile::plains); break;
				default: picture = digits(Tile::desert, Tile::grassland); break;
				}
			}
		}
		tile().set_art((static_cast<uint32_t>(set) << 8) | (picture & 0xffff));
	}
	if (found_again) map.find_landmasses();
}

} // namespace civ3::map


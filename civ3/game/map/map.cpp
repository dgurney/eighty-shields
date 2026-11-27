// The map's coordinate and tile helpers, the game's most called functions:
// tile lookups, wrapping around the map's edges, bounds checks, distances,
// the tiles around a tile and the city on one. Coordinates are signed, and
// their arithmetic wraps, as the original's does. They leave in ecx and edx
// what their callers read of the original's (tools/tester/data/kept.toml).

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

namespace {

// How far apart two coordinates are on a map `size` tiles across: the
// difference, or where the map wraps and it is more than half the size
// (halved towards zero), the size less it.
int32_t span(bool wraps, int32_t size, int32_t a, int32_t b) {
	const int32_t d = civ3::wrapping_abs(a - b);
	return wraps && d > size / 2 ? size - d : d;
}

} // namespace

namespace civ3::map {

Tile tile(Map map, int32_t index) {
	if (!map.tiles() || index < 0) return dummy_tile();
	if (index >= map.tile_count()) return dummy_tile();
	return *map.tiles()[static_cast<uint32_t>(index)];
}

// A row holds width / 2 tiles, so the index is (width / 2) * y + x / 2; the
// original halves the width with an arithmetic shift and x's low word, and
// keeps the index's low word, whatever that makes of coordinates outside the
// map. (Only bit 31 tells the arithmetic shift from a logical one, and no bit
// of the product above 15 reaches the index.)
Tile tile_at(int32_t x, int32_t y) {
	const Map map = the_map();
	return tile(map, tile_index(map, x, y));
}

Tile tile_unchecked(Map map, int32_t index) { return *map.tiles()[static_cast<uint32_t>(index)]; }

// The original computes tile_at's index and calls the next slot.
Tile tile_xy(Map map, int32_t x, int32_t y) {
	return map.tile_unchecked(tile_index(map, x, y));
}

// Unchecked.
Continent continent_at(Map map, int32_t index) { return map.continents()[static_cast<uint32_t>(index)]; }

int32_t wrap_x(Map map, int32_t x) { return civ3::map::wrap_coord(x, map.width(), map.wrap_flags() & Map::wraps_x); }

// Its callers read the upper halves of what the original leaves in ecx and
// edx: y on a map that wraps, and the height where y is not negative.
int32_t wrap_y(Map map, int32_t y) {
	const bool wraps = map.wrap_flags() & Map::wraps_y;
	const int32_t height = map.height();
	return civ3::map::wrap_coord(y, height, wraps);
}

bool in_bounds(Map map, int32_t x, int32_t y) {
	return x >= 0 && x < map.width() && y >= 0 && y < map.height();
}

// Ring r is the 8r tiles r moves away, a diamond whose corners are 2r
// north, east, south and west, (0, -2r), (2r, 0), (0, 2r) and (-2r, 0). Its
// tiles go round it clockwise from the one after the north corner, p = 1:
// in the first ring through the corners, the last of the eight being the
// north one; in the others along the four sides only, and then the corners,
// north, east, south and west. A negative n gives (n, n). The original has
// paths that write nothing, for a p past 8r, which no n reaches.
void neighbor_offset(int32_t n, gaddr<int32_t> dx, gaddr<int32_t> dy) {
	const auto set = [&](int32_t x, int32_t y) {
		civ3::deref(dx) = x;
		civ3::deref(dy) = y;
	};
	// The smallest r with (2r + 1)^2 above n, 0 for an n below 1. The
	// square wraps, so that above 46339^2 - 1 the original never finds one.
	int32_t r = 0;
	if (n >= 1) {
		int32_t side = 1;
		do {
			side = side + 2;
			r = r + 1;
		} while (n >= side * side);
	}
	const int32_t inner = (r - 1) * 2 + 1;
	const int32_t p = n - inner * inner + 1;
	if (n == 0) return set(0, 0);
	const int32_t r2 = r * 2, r4 = r * 4, r6 = r * 6, r8 = r * 8;
	if (n < 9) {
		if (p <= r2) return set(p, p - r2);
		if (p <= r4) return set(r4 - p, p - r2);
		if (p <= r6) return set(r4 - p, r6 - p);
		if (p <= r8) return set(p - r8, r6 - p);
		return;
	}
	if (p <= r8 - 4) {
		if (p < r2) return set(p, p - r2);
		if (p < r4 - 1) return set(r4 - (p + 1), p + 1 - r2);
		if (p < r6 - 2) return set(r4 - (p + 2), r6 - (p + 2));
		return set(p + 3 - r8, r6 - (p + 3));
	}
	if (p == r8 - 3) return set(0, 0 - r2);
	if (p == r8 - 2) return set(r2, 0);
	if (p == r8 - 1) return set(0, r2);
	if (p == r8) return set(0 - r2, 0);
}

int32_t distance_x(Map map, int32_t x1, int32_t x2) {
	return span(map.wrap_flags() & Map::wraps_x, map.width(), x1, x2);
}

int32_t distance_y(Map map, int32_t y1, int32_t y2) {
	return span(map.wrap_flags() & Map::wraps_y, map.height(), y1, y2);
}

// A move goes one tile diagonally, which is 1 along both x and y, or 2 along
// one of them, so the distance is the larger difference less what the
// diagonal moves make up of the smaller: the larger, less half of the
// smaller, give or take the rounding of the original's halvings (towards
// zero). Each difference is made positive again after the wrap, which only
// a negative size leaves negative.
int32_t distance(Map map, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	const uint32_t wraps = map.wrap_flags();
	const int32_t dx = civ3::wrapping_abs(span(wraps & Map::wraps_x, map.width(), x1, x2));
	const int32_t dy = civ3::wrapping_abs(span(wraps & Map::wraps_y, map.height(), y1, y2));
	const int32_t longer = dx > dy ? dx : dy, shorter = dx < dy ? dx : dy;
	return longer - ((dx + dy) / 2 - shorter + 1) / 2;
}

// Half the sum of the two distances, each the short way round where the map
// wraps that way; the sum wraps, and halves towards zero.
int32_t distance_sum(Map map, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	const uint32_t wraps = map.wrap_flags();
	return (span(wraps & Map::wraps_x, map.width(), x1, x2) + span(wraps & Map::wraps_y, map.height(), y1, y2)) / 2;
}

// The offset taken the shorter way round, whether or not the map wraps
// that way, then its number among the first `limit`.
int32_t neighbor_index(Map map, int32_t x, int32_t y, int32_t x2, int32_t y2, int32_t limit) {
	const auto around = [](int32_t d, int32_t size) {
		if (d > size / 2) return d - size;
		if (d < -(size / 2)) return d + size;
		return d;
	};
	const int32_t dx = around(x2 - x, map.width());
	const int32_t dy = around(y2 - y, map.height());
	return neighbor_index_of_offset(dx, dy, limit);
}

// (x, y), wrapped once, on a picture `width` by `height` of the game's map:
// x by the map's width and y by its height less one, as the original
// divides them. Answers 1 for a place off the map, which writes nothing.
int32_t minimap_place(int32_t x, int32_t y, gaddr<int32_t> out_x, gaddr<int32_t> out_y, int32_t width, int32_t height) {
	const Map map = the_map();
	const uint32_t wraps = map.wrap_flags();
	x = civ3::map::wrap_coord(x, map.width(), wraps & Map::wraps_x);
	y = civ3::map::wrap_coord(y, map.height(), wraps & Map::wraps_y);
	if (!in_bounds(map, x, y)) return 1;
	civ3::deref(out_x) = (x * width) / map.width();
	// A map of one row divides by zero, as the original's idiv does.
	const int32_t rows = map.height() - 1;
	if (!rows) civ3::divide_error("map_minimap_place");
	civ3::deref(out_y) = (y * height) / rows;
	return 0;
}

// The tile at (px, py) of a picture `width` by `height` of the game's map,
// minimap_place's inverse: the picture's diagonal grid turned back to the
// map's, x wrapped once by the map's width, and where asked the remainders
// of the two sums (each of 2 * width * height, made not negative). Answers 1
// for a tile off the map, which it still writes. The original keeps the
// first quotient in width's slot, which no caller reads; it reads the
// results back from their pointers, as this does.
int32_t minimap_tile(int32_t px, int32_t py, gaddr<int32_t> out_x, gaddr<int32_t> out_y, int32_t width, int32_t height, gaddr<int32_t> rem_x, gaddr<int32_t> rem_y) {
	const Map map = the_map();
	const int32_t across = map.width() * px * height;
	const int32_t down = (map.height() - 1) * py * width;
	const int32_t d = width * height * 2;
	const int32_t half = d / 2;
	if (!d) civ3::divide_error("map_minimap_tile");
	const auto quotient = [&](int32_t v, gaddr<int32_t> rem) {
		if (rem) civ3::deref(rem) = v % d;
		if (v < 0) v = v - d;
		return v / d;
	};
	const int32_t a = quotient(across - down + half, rem_x);
	const int32_t b = quotient(down + across + half, rem_y);
	civ3::deref(out_x) = b + a;
	civ3::deref(out_y) = b - a;
	if (civ3::deref(out_x).get() >= map.width()) civ3::deref(out_x) = civ3::deref(out_x).get() - map.width();
	if (rem_x && civ3::deref(rem_x).get() < 0) civ3::deref(rem_x) = civ3::deref(rem_x).get() + d;
	if (rem_y && civ3::deref(rem_y).get() < 0) civ3::deref(rem_y) = civ3::deref(rem_y).get() + d;
	const int32_t x = civ3::deref(out_x).get(), y = civ3::deref(out_y).get();
	return x >= 0 && x < map.width() && y >= 0 && y < map.height() ? 0 : 1;
}

// The unit the tile units' list holds first at (x, y), its next in `next`
// where that is not null; -1 off the map, which writes nothing.
int32_t first_unit_at(int32_t x, int32_t y, gaddr<int32_t> next) {
	const Map map = the_map();
	if (!in_bounds(map, x, y)) return -1;
	const uint32_t half_width = static_cast<uint32_t>(map.width() >> 1);
	const uint32_t index = (half_width * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	const Tile t = tile(map, static_cast<int32_t>(index));
	const auto unit = static_cast<int32_t>(t.get_unit());
	return tile_units::get(the_tile_units(), unit, next);
}

// The original inlines tile_at, after checking the bounds, and the city
// list's lookup.
City city_at(int32_t x, int32_t y) {
	const Map map = the_map();
	if (!in_bounds(map, x, y)) return City::none();
	const uint32_t half_width = static_cast<uint32_t>(map.width() >> 1);
	const uint32_t index = (half_width * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	const Tile t = tile(map, static_cast<int32_t>(index));
	const int16_t id = static_cast<int16_t>(t.get_city());
	return find_city(the_city_list(), id);
}

} // namespace civ3::map

// neighbor_index_of_offset(dx, dy, count): the first n below count whose
// neighbor_offset is (dx, dy), or -1. The offsets go into the arguments'
// slots of count and dy, as the original's.
int32_t civ3::map::neighbor_index_of_offset(int32_t dx, int32_t dy, int32_t count) {
	int32_t count_slot_storage = count;
	int32_t dy_slot_storage = dy;
	const civ3::gaddr<int32_t> ox = civ3::local_view<int32_t>(count_slot_storage).ptr(), oy = civ3::local_view<int32_t>(dy_slot_storage).ptr();
	for (int32_t n = 0; n < count; ++n) {
		civ3::map::neighbor_offset(n, ox, oy);
		if (dx == civ3::deref(ox).get() && dy == civ3::deref(oy).get())
			return n;
	}
	return -1;
}

// direction_of_offset(dx, dy): the direction toward an offset, 1 to 8
// clockwise from the north-east as neighbor_offset's first ring: east (2)
// or west (6) where |dx| is more than 1.5 |dy|, south (4) or north (8)
// where |dy| is more than 1.5 |dx|, else the diagonal of the signs (0 as
// positive), as the machine's integers wrap. The original keeps the sign of
// dx in its argument's slot, which no caller reads.
int32_t civ3::map::direction_of_offset(int32_t dx, int32_t dy) {
	const int32_t ax = civ3::wrapping_abs(dx), ay = civ3::wrapping_abs(dy);
	const bool east = dx >= 0, south = dy >= 0;
	if (ax > ay) {
		if (ax * 2 > ay * 3) return east ? 2 : 6;
	} else if (ay * 2 > ax * 3) {
		return south ? 4 : 8;
	}
	if (east) return south ? 3 : 1;
	return south ? 5 : 7;
}

// neighbor_direction(n): the direction of the n-th tile around one,
// direction_of_offset's of its offset for the rings past the first, whose
// n is its direction. The offset goes into a local and the argument's slot.
int32_t civ3::map::neighbor_direction(int32_t n) {
	int32_t n_slot_storage = n;
	if (n < 9) return n;
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(n_slot_storage).ptr();
	civ3::map::neighbor_offset(n, dx, dy);
	return direction_of_offset(deref(dx), deref(dy));
}


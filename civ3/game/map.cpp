// The map's coordinate and tile helpers, the game's most called functions:
// tile lookups, wrapping around the map's edges, bounds checks, distances,
// the tiles around a tile and the city on one. Coordinates are signed, and
// their arithmetic wraps, as the original's does. They leave in ecx and edx
// what their callers read of the original's (tools/tester/data/kept.toml).

#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

CIV3_HAND_WRITTEN(neighbor_index_of_offset);

namespace {

// A coordinate wrapped around a map `size` tiles across, once, where `wraps`:
// a negative one by adding the size, one at or past the size by subtracting
// it, so twice the size or more stays outside.
int32_t wrap(bool wraps, int32_t size, int32_t v) {
	if (!wraps) return v;
	// The original's arithmetic wraps.
	if (v < 0) return static_cast<int32_t>(static_cast<uint32_t>(size) + static_cast<uint32_t>(v));
	return v >= size ? v - size : v;
}

int32_t add(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }
int32_t sub(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) - static_cast<uint32_t>(b)); }
int32_t mul(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) * static_cast<uint32_t>(b)); }
// As the original's cdq, xor, sub: INT32_MIN stays itself.
int32_t magnitude(int32_t v) { return v < 0 ? sub(0, v) : v; }

// How far apart two coordinates are on a map `size` tiles across: the
// difference, or where the map wraps and it is more than half the size
// (halved towards zero), the size less it.
int32_t span(bool wraps, int32_t size, int32_t a, int32_t b) {
	const int32_t d = magnitude(sub(a, b));
	return wraps && d > size / 2 ? sub(size, d) : d;
}

} // namespace

namespace civ3::map {

Tile tile(rc::Cpu& c, Map map, int32_t index) {
	if (!map.tiles() || index < 0) return dummy_tile(c);
	if (index >= map.tile_count()) return dummy_tile(c);
	return *map.tiles()[static_cast<uint32_t>(index)];
}

// A row holds width / 2 tiles, so the index is (width / 2) * y + x / 2; the
// original halves the width with an arithmetic shift and x's low word, and
// keeps the index's low word, whatever that makes of coordinates outside the
// map. (Only bit 31 tells the arithmetic shift from a logical one, and no bit
// of the product above 15 reaches the index.)
Tile tile_at(rc::Cpu& c, int32_t x, int32_t y) {
	const Map map = the_map(c);
	const uint32_t half_width = static_cast<uint32_t>(map.width() >> 1);
	const uint32_t index = (half_width * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	return civ3::direct<tile>(c, map, static_cast<int32_t>(index));
}

Tile tile_unchecked(rc::Cpu&, Map map, int32_t index) { return *map.tiles()[static_cast<uint32_t>(index)]; }

// The original computes tile_at's index and calls the next slot.
Tile tile_xy(rc::Cpu& c, Map map, int32_t x, int32_t y) {
	const uint32_t half_width = static_cast<uint32_t>(map.width() >> 1);
	const uint32_t index = (half_width * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	return {c, map.call_virtual(c, Map::tile_unchecked_slot, {index})};
}

// Unchecked.
Continent continent_at(rc::Cpu&, Map map, int32_t index) { return map.continents()[static_cast<uint32_t>(index)]; }

int32_t wrap_x(rc::Cpu&, Map map, int32_t x) { return wrap(map.wrap_flags() & Map::wraps_x, map.width(), x); }

// Its callers read the upper halves of what the original leaves in ecx and
// edx: y on a map that wraps, and the height where y is not negative.
int32_t wrap_y(rc::Cpu& c, Map map, int32_t y) {
	const bool wraps = map.wrap_flags() & Map::wraps_y;
	const int32_t height = map.height();
	if (wraps) {
		c.edx = static_cast<uint32_t>(y);
		if (y >= 0) c.ecx = static_cast<uint32_t>(height);
	}
	return wrap(wraps, height, y);
}

bool in_bounds(rc::Cpu&, Map map, int32_t x, int32_t y) {
	return x >= 0 && x < map.width() && y >= 0 && y < map.height();
}

// Ring r is the 8r tiles r moves away, a diamond whose corners are 2r
// north, east, south and west, (0, -2r), (2r, 0), (0, 2r) and (-2r, 0). Its
// tiles go round it clockwise from the one after the north corner, p = 1:
// in the first ring through the corners, the last of the eight being the
// north one; in the others along the four sides only, and then the corners,
// north, east, south and west. A negative n gives (n, n). The original has
// paths that write nothing, for a p past 8r, which no n reaches.
void neighbor_offset(rc::Cpu& c, int32_t n, gaddr<int32_t> dx, gaddr<int32_t> dy) {
	const auto set = [&](int32_t x, int32_t y) {
		rc::wr32(c.mem, dx.addr, static_cast<uint32_t>(x));
		rc::wr32(c.mem, dy.addr, static_cast<uint32_t>(y));
	};
	// The smallest r with (2r + 1)^2 above n, 0 for an n below 1. The
	// square wraps, so that above 46339^2 - 1 the original never finds one.
	int32_t r = 0;
	if (n >= 1) {
		int32_t side = 1;
		do {
			side = add(side, 2);
			r = add(r, 1);
		} while (n >= mul(side, side));
	}
	const int32_t inner = add(mul(sub(r, 1), 2), 1);
	const int32_t p = add(sub(n, mul(inner, inner)), 1);
	if (n == 0) return set(0, 0);
	const int32_t r2 = mul(r, 2), r4 = mul(r, 4), r6 = mul(r, 6), r8 = mul(r, 8);
	if (n < 9) {
		if (p <= r2) return set(p, sub(p, r2));
		if (p <= r4) return set(sub(r4, p), sub(p, r2));
		if (p <= r6) return set(sub(r4, p), sub(r6, p));
		if (p <= r8) return set(sub(p, r8), sub(r6, p));
		return;
	}
	if (p <= sub(r8, 4)) {
		if (p < r2) return set(p, sub(p, r2));
		if (p < sub(r4, 1)) return set(sub(r4, add(p, 1)), sub(add(p, 1), r2));
		if (p < sub(r6, 2)) return set(sub(r4, add(p, 2)), sub(r6, add(p, 2)));
		return set(sub(add(p, 3), r8), sub(r6, add(p, 3)));
	}
	if (p == sub(r8, 3)) return set(0, sub(0, r2));
	if (p == sub(r8, 2)) return set(r2, 0);
	if (p == sub(r8, 1)) return set(0, r2);
	if (p == r8) return set(sub(0, r2), 0);
}

int32_t distance_x(rc::Cpu&, Map map, int32_t x1, int32_t x2) {
	return span(map.wrap_flags() & Map::wraps_x, map.width(), x1, x2);
}

int32_t distance_y(rc::Cpu&, Map map, int32_t y1, int32_t y2) {
	return span(map.wrap_flags() & Map::wraps_y, map.height(), y1, y2);
}

// A move goes one tile diagonally, which is 1 along both x and y, or 2 along
// one of them, so the distance is the larger difference less what the
// diagonal moves make up of the smaller: the larger, less half of the
// smaller, give or take the rounding of the original's halvings (towards
// zero). Each difference is made positive again after the wrap, which only
// a negative size leaves negative.
int32_t distance(rc::Cpu&, Map map, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	const uint32_t wraps = map.wrap_flags();
	const int32_t dx = magnitude(span(wraps & Map::wraps_x, map.width(), x1, x2));
	const int32_t dy = magnitude(span(wraps & Map::wraps_y, map.height(), y1, y2));
	const int32_t longer = dx > dy ? dx : dy, shorter = dx < dy ? dx : dy;
	return sub(longer, add(sub(add(dx, dy) / 2, shorter), 1) / 2);
}

// Half the sum of the two distances, each the short way round where the map
// wraps that way; the sum wraps, and halves towards zero.
int32_t distance_sum(rc::Cpu&, Map map, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
	const uint32_t wraps = map.wrap_flags();
	return add(span(wraps & Map::wraps_x, map.width(), x1, x2), span(wraps & Map::wraps_y, map.height(), y1, y2)) / 2;
}

// The offset taken the shorter way round, whether or not the map wraps
// that way, then its number among the first `limit`.
int32_t neighbor_index(rc::Cpu& c, Map map, int32_t x, int32_t y, int32_t x2, int32_t y2, int32_t limit) {
	const auto around = [](int32_t d, int32_t size) {
		if (d > size / 2) return sub(d, size);
		if (d < -(size / 2)) return add(d, size);
		return d;
	};
	const int32_t dx = around(sub(x2, x), map.width());
	const int32_t dy = around(sub(y2, y), map.height());
	return static_cast<int32_t>(
		civ3::call(c, civ3_neighbor_index_of_offset, {static_cast<uint32_t>(dx), static_cast<uint32_t>(dy), static_cast<uint32_t>(limit)}));
}

// (x, y), wrapped once, on a picture `width` by `height` of the game's map:
// x by the map's width and y by its height less one, as the original
// divides them. Answers 1 for a place off the map, which writes nothing.
int32_t minimap_place(rc::Cpu& c, int32_t x, int32_t y, gaddr<int32_t> out_x, gaddr<int32_t> out_y, int32_t width,
                      int32_t height) {
	const Map map = the_map(c);
	const uint32_t wraps = map.wrap_flags();
	x = wrap(wraps & Map::wraps_x, map.width(), x);
	y = wrap(wraps & Map::wraps_y, map.height(), y);
	if (!in_bounds(c, map, x, y)) return 1;
	rc::wr32(c.mem, out_x.addr, static_cast<uint32_t>(mul(x, width) / map.width()));
	// A map of one row divides by zero, as the original's idiv does.
	const int32_t rows = sub(map.height(), 1);
	if (!rows) civ3::divide_error(c, "map_minimap_place");
	rc::wr32(c.mem, out_y.addr, static_cast<uint32_t>(mul(y, height) / rows));
	return 0;
}

// The tile at (px, py) of a picture `width` by `height` of the game's map,
// minimap_place's inverse: the picture's diagonal grid turned back to the
// map's, x wrapped once by the map's width, and where asked the remainders
// of the two sums (each of 2 * width * height, made not negative). Answers 1
// for a tile off the map, which it still writes. The original keeps the
// first quotient in width's slot, which no caller reads; it reads the
// results back from their pointers, as this does.
int32_t minimap_tile(rc::Cpu& c, int32_t px, int32_t py, gaddr<int32_t> out_x, gaddr<int32_t> out_y, int32_t width,
                     int32_t height, gaddr<int32_t> rem_x, gaddr<int32_t> rem_y) {
	const Map map = the_map(c);
	const int32_t across = mul(mul(map.width(), px), height);
	const int32_t down = mul(mul(sub(map.height(), 1), py), width);
	const int32_t d = mul(mul(width, height), 2);
	const int32_t half = d / 2;
	if (!d) civ3::divide_error(c, "map_minimap_tile");
	const auto quotient = [&](int32_t v, gaddr<int32_t> rem) {
		if (rem.addr) rc::wr32(c.mem, rem.addr, static_cast<uint32_t>(v % d));
		if (v < 0) v = sub(v, d);
		return v / d;
	};
	const int32_t a = quotient(add(sub(across, down), half), rem_x);
	const int32_t b = quotient(add(add(down, across), half), rem_y);
	rc::wr32(c.mem, out_x.addr, static_cast<uint32_t>(add(b, a)));
	rc::wr32(c.mem, out_y.addr, static_cast<uint32_t>(sub(b, a)));
	const auto rd = [&](uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, at)); };
	if (rd(out_x.addr) >= map.width()) rc::wr32(c.mem, out_x.addr, static_cast<uint32_t>(sub(rd(out_x.addr), map.width())));
	if (rem_x.addr && rd(rem_x.addr) < 0) rc::wr32(c.mem, rem_x.addr, static_cast<uint32_t>(add(rd(rem_x.addr), d)));
	if (rem_y.addr && rd(rem_y.addr) < 0) rc::wr32(c.mem, rem_y.addr, static_cast<uint32_t>(add(rd(rem_y.addr), d)));
	const int32_t x = rd(out_x.addr), y = rd(out_y.addr);
	return x >= 0 && x < map.width() && y >= 0 && y < map.height() ? 0 : 1;
}

// The unit the tile units' list holds first at (x, y), its next in `next`
// where that is not null; -1 off the map, which writes nothing.
int32_t first_unit_at(rc::Cpu& c, int32_t x, int32_t y, gaddr<int32_t> next) {
	const Map map = the_map(c);
	if (!in_bounds(c, map, x, y)) return -1;
	const uint32_t half_width = static_cast<uint32_t>(map.width() >> 1);
	const uint32_t index = (half_width * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	const Tile t = civ3::direct<tile>(c, map, static_cast<int32_t>(index));
	const auto unit = static_cast<int32_t>(t.call_virtual(c, Tile::get_unit_slot));
	return civ3::direct<tile_units::get>(c, the_tile_units(c), unit, next);
}

// The original inlines tile_at, after checking the bounds, and the city
// list's lookup.
City city_at(rc::Cpu& c, int32_t x, int32_t y) {
	const Map map = the_map(c);
	if (!in_bounds(c, map, x, y)) return {c, 0};
	const uint32_t half_width = static_cast<uint32_t>(map.width() >> 1);
	const uint32_t index = (half_width * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	const Tile t = civ3::direct<tile>(c, map, static_cast<int32_t>(index));
	const int16_t id = static_cast<int16_t>(t.call_virtual(c, Tile::get_city_slot));
	return find_city(the_city_list(c), id);
}

} // namespace civ3::map

CIV3_ADAPTER(map_tile, civ3::map::tile);
CIV3_ADAPTER(tile_at, civ3::map::tile_at);
CIV3_ADAPTER(map_tile_unchecked, civ3::map::tile_unchecked);
CIV3_ADAPTER(map_tile_xy, civ3::map::tile_xy);
CIV3_ADAPTER(map_continent, civ3::map::continent_at);
CIV3_ADAPTER(map_wrap_x, civ3::map::wrap_x);
CIV3_ADAPTER(map_wrap_y, civ3::map::wrap_y);
CIV3_ADAPTER(map_in_bounds, civ3::map::in_bounds);
CIV3_ADAPTER(neighbor_offset, civ3::map::neighbor_offset);
CIV3_ADAPTER(map_distance_x, civ3::map::distance_x);
CIV3_ADAPTER(map_distance_y, civ3::map::distance_y);
CIV3_ADAPTER(map_distance, civ3::map::distance);
CIV3_ADAPTER(city_at, civ3::map::city_at);
CIV3_ADAPTER(map_distance_sum, civ3::map::distance_sum);
CIV3_ADAPTER(map_neighbor_index, civ3::map::neighbor_index);
CIV3_ADAPTER(map_minimap_place, civ3::map::minimap_place);
CIV3_ADAPTER(map_minimap_tile, civ3::map::minimap_tile);
CIV3_ADAPTER(tile_first_unit_at, civ3::map::first_unit_at);

// neighbor_index_of_offset(dx, dy, count): the first n below count whose
// neighbor_offset is (dx, dy), or -1. The offsets go into the arguments'
// slots of count and dy, as the original's.
CIV3_CDECL(neighbor_index_of_offset) {
	constexpr uint32_t depth = 0x10;
	const int32_t dx = static_cast<int32_t>(A(0)), dy = static_cast<int32_t>(A(1)), count = static_cast<int32_t>(A(2));
	const civ3::gaddr<int32_t> ox(c.esp + 0xc), oy(c.esp + 8);
	for (int32_t n = 0; n < count; ++n) {
		civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, ox, oy);
		if (dx == static_cast<int32_t>(rc::rd32(c.mem, ox.addr)) && dy == static_cast<int32_t>(rc::rd32(c.mem, oy.addr)))
			return static_cast<uint32_t>(n);
	}
	return 0xffffffff;
}

// direction_of_offset(dx, dy): the direction toward an offset, 1 to 8
// clockwise from the north-east as neighbor_offset's first ring: east (2)
// or west (6) where |dx| is more than 1.5 |dy|, south (4) or north (8)
// where |dy| is more than 1.5 |dx|, else the diagonal of the signs (0 as
// positive), as the machine's integers wrap. The original keeps the sign of
// dx in its argument's slot, which no caller reads.
CIV3_CDECL(direction_of_offset) {
	const auto dx = static_cast<int32_t>(A(0)), dy = static_cast<int32_t>(A(1));
	const auto magnitude = [](int32_t v) {
		const uint32_t s = static_cast<uint32_t>(v >> 31);
		return static_cast<int32_t>((static_cast<uint32_t>(v) ^ s) - s);
	};
	const int32_t ax = magnitude(dx), ay = magnitude(dy);
	const auto times = [](int32_t v, uint32_t k) { return static_cast<int32_t>(static_cast<uint32_t>(v) * k); };
	const bool east = dx >= 0, south = dy >= 0;
	if (ax > ay) {
		if (times(ax, 2) > times(ay, 3)) return east ? 2 : 6;
	} else if (times(ay, 2) > times(ax, 3)) {
		return south ? 4 : 8;
	}
	if (east) return south ? 3 : 1;
	return south ? 5 : 7;
}

// neighbor_direction(n): the direction of the n-th tile around one,
// direction_of_offset's of its offset for the rings past the first, whose
// n is its direction. The offset goes into a local and the argument's slot.
CIV3_CDECL(neighbor_direction) {
	constexpr uint32_t depth = 4;
	const auto n = static_cast<int32_t>(A(0));
	if (n < 9) return static_cast<uint32_t>(n);
	const civ3::gaddr<int32_t> dx(c.esp - 4), dy(c.esp + 4);
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, dx, dy);
	return civ3::call_at(c, depth, civ3_direction_of_offset, {rc::rd32(c.mem, dx.addr), rc::rd32(c.mem, dy.addr)});
}

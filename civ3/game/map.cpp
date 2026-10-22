// The map's coordinate and tile helpers (docs/re/map.md, "The coordinate
// helpers"), the game's most called functions: tile lookups, wrapping around
// the map's edges and bounds checks. Coordinates are signed. They leave below
// the stack and in ecx and edx only what later code reads of the original's
// (tools/recomp/data/kept.json).

#include "civ3/game/map.h"
#include "civ3/override.h"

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

} // namespace

namespace civ3::map {

Tile tile(rc::Cpu& c, Map map, int32_t index) {
	if (!map.tiles() || index < 0) return dummy_tile(c);
	// The original saves esi there, to compare with the count through it.
	leave(c, -4, c.esi);
	if (index >= map.tile_count()) return dummy_tile(c);
	return *map.tiles()[static_cast<uint32_t>(index)];
}

// A row holds width / 2 tiles, so the index is (width / 2) * y + x / 2; the
// original halves the width with an arithmetic shift and x's low word, and
// keeps the index's low word, whatever that makes of coordinates outside the
// map. (Only bit 31 tells the arithmetic shift from a logical one, and no bit
// of the product above 15 reaches the index.) Later code reads Steam's
// return address of the call.
Tile tile_at(rc::Cpu& c, int32_t x, int32_t y) {
	const Map map = the_map(c);
	const uint32_t half_width = static_cast<uint32_t>(map.width() >> 1);
	const uint32_t index = (half_width * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	return direct_at<tile>(c, {0, entries::tile_at + 0x26}, map, static_cast<int32_t>(index));
}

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

} // namespace civ3::map

CIV3_ADAPTER(map_tile, civ3::map::tile);
CIV3_ADAPTER(tile_at, civ3::map::tile_at);
CIV3_ADAPTER(map_wrap_x, civ3::map::wrap_x);
CIV3_ADAPTER(map_wrap_y, civ3::map::wrap_y);
CIV3_ADAPTER(map_in_bounds, civ3::map::in_bounds);

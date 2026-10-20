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
uint32_t wrap(bool wraps, int32_t size, uint32_t v) {
	if (!wraps) return v;
	if (static_cast<int32_t>(v) < 0) return static_cast<uint32_t>(size) + v;
	return static_cast<int32_t>(v) >= size ? v - static_cast<uint32_t>(size) : v;
}

} // namespace

CIV3_HAND_WRITTEN(map_tile);

// map_tile(index): the tile at an index of the map's tiles, or the dummy
// tile for an index outside them, or for a map without its tiles.
CIV3_THISCALL(map_tile, 1) {
	const civ3::Map map(c, c.ecx);
	const auto index = static_cast<int32_t>(A(0));
	if (!map.tiles() || index < 0) return civ3::globals::dummy_tile;
	// The original saves esi there, to compare with the count through it.
	civ3::leave(c, -4, c.esi);
	if (index >= map.tile_count()) return civ3::globals::dummy_tile;
	return map.tiles()[static_cast<uint32_t>(index)].get();
}

// tile_at(x, y): the tile at (x, y) on the game's map. A row holds width / 2
// tiles, so the index is (width / 2) * y + x / 2; the original halves the
// width with an arithmetic shift and x's low word, and keeps the index's
// low word, whatever that makes of coordinates outside the map. (Only bit 31
// tells the arithmetic shift from a logical one, and no bit of the product
// above 15 reaches the index.) Later code reads Steam's return address of
// the call.
CIV3_CDECL(tile_at) {
	const civ3::Map map = civ3::the_map(c);
	const uint32_t half_width = static_cast<uint32_t>(map.width() >> 1);
	const uint32_t index = (half_width * A(1) + ((A(0) & 0xFFFF) >> 1)) & 0xFFFF;
	c.ecx = map.addr;
	return civ3::call(c, civ3_map_tile, {index}, civ3::entries::tile_at + 0x26);
}

// map_wrap_x(x): x wrapped around a map that wraps east to west.
CIV3_THISCALL(map_wrap_x, 1) {
	const civ3::Map map(c, c.ecx);
	return wrap(map.wrap_flags() & civ3::Map::wraps_x, map.width(), A(0));
}

// map_wrap_y(y): y wrapped around a map that wraps north to south. Its
// callers read the upper halves of what the original leaves in ecx and edx:
// y on a map that wraps, and the height where y is not negative.
CIV3_THISCALL(map_wrap_y, 1) {
	const civ3::Map map(c, c.ecx);
	const bool wraps = map.wrap_flags() & civ3::Map::wraps_y;
	const int32_t height = map.height();
	const uint32_t y = A(0);
	if (wraps) {
		c.edx = y;
		if (static_cast<int32_t>(y) >= 0) c.ecx = static_cast<uint32_t>(height);
	}
	return wrap(wraps, height, y);
}

// map_in_bounds(x, y): whether (x, y) is on the map, unwrapped.
CIV3_THISCALL(map_in_bounds, 2) {
	const civ3::Map map(c, c.ecx);
	const auto x = static_cast<int32_t>(A(0)), y = static_cast<int32_t>(A(1));
	return x >= 0 && x < map.width() && y >= 0 && y < map.height();
}

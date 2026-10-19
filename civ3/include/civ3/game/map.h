// The map and its tiles (docs/re/map.md). The map is part of the scenario
// (civ3/game/scenario.h), at the same offset in both releases, and the
// coordinate helpers (civ3/game/map.cpp) take it in ecx.
#pragma once

#include "civ3/view.h"

namespace civ3 {

// A tile. Its fields are not declared yet; its size is the constructor's and
// the static dummy tile's.
struct TileLayout {
	uint32_t vtable;                   // 0x00
	uint8_t pad0[0xdc - 0x04];
};
static_assert(sizeof(TileLayout) == 0xdc);

struct Tile : View<Tile, TileLayout> {
	using View::View;
	CIV3_FIELD(vtable)
};

// A row holds width / 2 tiles (tiles exist where x + y is even, most
// likely: Civ3's diamond map). The map is the scenario's from 0x3e64 to its end,
// 0x21104 to 0x21124 bytes; the fields are declared up to the wrap flags.
struct MapLayout {
	static constexpr bool partial = true;

	uint32_t vtable;                   // 0x000
	uint8_t pad0[0x040 - 0x004];
	uint16_t tile_count;               // 0x040, unsigned in every compare
	uint8_t pad1[0x148 - 0x042];
	gaddr<gaddr<Tile>> tiles;          // 0x148, tile_count of them, or null
	uint8_t pad2[0x154 - 0x14c];
	int32_t height;                    // 0x154
	uint8_t pad3[0x168 - 0x158];
	int32_t width;                     // 0x168
	uint8_t pad4[0x1f0 - 0x16c];
	uint32_t wrap_flags;               // 0x1f0, Map::wraps_x and wraps_y
};
static_assert(offsetof(MapLayout, tile_count) == 0x040);
static_assert(offsetof(MapLayout, tiles) == 0x148);
static_assert(offsetof(MapLayout, height) == 0x154);
static_assert(offsetof(MapLayout, width) == 0x168);
static_assert(offsetof(MapLayout, wrap_flags) == 0x1f0);
static_assert(sizeof(MapLayout) <= 0x21104);

struct Map : View<Map, MapLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(tile_count) CIV3_FIELD(tiles) CIV3_FIELD(height) CIV3_FIELD(width)
	CIV3_FIELD(wrap_flags)

	// wrap_flags: the map wraps around east to west, and north to south. The
	// constructor sets 5, so bit 2 is set too; what it means is not known.
	static constexpr uint32_t wraps_x = 1u << 0;
	static constexpr uint32_t wraps_y = 1u << 1;
};

// The game's map, and the tile that the lookups return for an index outside
// the map.
inline Map the_map(const rc::Cpu& c) { return {c, globals::map}; }
inline Tile dummy_tile(const rc::Cpu& c) { return {c, globals::dummy_tile}; }

} // namespace civ3

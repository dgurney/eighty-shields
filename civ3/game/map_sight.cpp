// The line of sight of a tile (the map's map_refresh_tile): which of the 25
// tiles around it (neighbor_offset's 0 to 24) a unit on it sees. Its eight
// neighbours always; a tile of the second ring where it lies beyond a water
// neighbour, beyond a neighbour lower than the tile's mountain or volcano
// (anything but a mountain or volcano) or than its hills (anything but those
// and forest and jungle), or where the second ring's tile is a mountain or
// volcano, or hills, and a first-ring tile between it and the centre is
// lower than it.

#include "civ3/game/map.h"
#include "civ3/game/map_sight.h"
#include "civ3/override.h"

namespace {

using civ3::Map;
using civ3::Tile;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }

struct Place {
	int32_t x, y;
	bool operator==(const Place&) const = default;
};

// The tile `d` from (x, y) (neighbor_offset's), wrapped where the map wraps.
Place step(Cpu& c, const Map& map, Place from, int32_t d) {
	const civ3::gaddr<int32_t> dx(c.esp - 4), dy(c.esp - 8);
	civ3::direct_at<civ3::map::neighbor_offset>(c, 8, d, dx, dy);
	int32_t x = plus(static_cast<int32_t>(rc::rd32(c.mem, dx.addr)), from.x);
	if (map.wrap_flags() & Map::wraps_x) {
		if (x < 0) x = plus(map.width(), x);
		else if (x >= map.width()) x = minus(x, map.width());
	}
	int32_t y = plus(static_cast<int32_t>(rc::rd32(c.mem, dy.addr)), from.y);
	if (map.wrap_flags() & Map::wraps_y) {
		if (y < 0) y = plus(map.height(), y);
		else if (y >= map.height()) y = minus(y, map.height());
	}
	return {x, y};
}

bool on_map(const Map& map, Place p) { return p.x >= 0 && p.x < map.width() && p.y >= 0 && p.y < map.height(); }

int32_t terrain(Cpu& c, const Map& map, Place p) {
	const Tile t(c, map.call_virtual(c, Map::tile_xy_slot, {u32(p.x), u32(p.y)}));
	return static_cast<int32_t>(t.call_virtual(c, Tile::terrain_type));
}

// The game's map's tile by tile_at's index, or the dummy tile beyond its
// tiles, as the original inlines it.
Tile tile_of(Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
	if (!map.tiles() || index >= map.tile_count()) return civ3::dummy_tile(c);
	return {c, map.tiles()[index].get()};
}

int32_t direction_previous(const Cpu& c, int32_t d) { return civ3::Field<int32_t>(c.mem, civ3::globals::direction_previous + u32(d) * 4); }
int32_t direction_next(const Cpu& c, int32_t d) { return civ3::Field<int32_t>(c.mem, civ3::globals::direction_next + u32(d) * 4); }
// The two directions of the first ring between the centre and the second
// ring's n-th tile (9 to 24), 0 for the centre itself.
int32_t between(const Cpu& c, int32_t n, uint32_t k) {
	return civ3::Field<int32_t>(c.mem, civ3::globals::ring2_between + (u32(n) - 9) * 8 + k * 4);
}

constexpr int32_t first_ring_end = 9, around = 25;

} // namespace

namespace civ3::map {

void refresh_tile(Cpu& c, Map map, int32_t x, int32_t y) {
	using T = Tile::Terrain;
	tile_of(c, x, y).sight_mask() = 0;
	const Place centre{x, y};
	for (int32_t n = 0; n < around; ++n) {
		const Place target = step(c, map, centre, n);
		if (!on_map(map, target)) continue;
		// Whether a first-ring tile `a` (direction d) has the target beyond
		// it, on either side.
		const auto beyond = [&](Place a, int32_t d) {
			return step(c, map, a, d) == target || step(c, map, a, direction_previous(c, d)) == target ||
			       step(c, map, a, direction_next(c, d)) == target;
		};
		const auto sees = [&] {
			if (n < first_ring_end) return true;
			for (int32_t d = 1; d < first_ring_end; ++d) {
				const Place a = step(c, map, centre, d);
				if (!on_map(map, a)) continue;
				const Tile t(c, map.call_virtual(c, Map::tile_xy_slot, {u32(a.x), u32(a.y)}));
				if (static_cast<uint8_t>(t.call_virtual(c, Tile::is_water)) && beyond(a, d)) return true;
			}
			if (terrain(c, map, centre) == T::mountains || terrain(c, map, centre) == T::volcano) {
				for (int32_t d = 1; d < first_ring_end; ++d) {
					const Place a = step(c, map, centre, d);
					if (!on_map(map, a) || terrain(c, map, a) == T::mountains || terrain(c, map, a) == T::volcano) continue;
					if (beyond(a, d)) return true;
				}
			}
			if (terrain(c, map, centre) == T::hills) {
				for (int32_t d = 1; d < first_ring_end; ++d) {
					const Place a = step(c, map, centre, d);
					if (!on_map(map, a) || terrain(c, map, a) == T::mountains || terrain(c, map, a) == T::volcano ||
					    terrain(c, map, a) == T::hills || terrain(c, map, a) == T::forest || terrain(c, map, a) == T::jungle)
						continue;
					if (beyond(a, d)) return true;
				}
			}
			if (terrain(c, map, target) == T::mountains || terrain(c, map, target) == T::volcano) {
				for (uint32_t k = 0; k < 2; ++k) {
					const Place a = step(c, map, centre, between(c, n, k));
					if (!on_map(map, a) || a == centre || terrain(c, map, a) == T::mountains) continue;
					if (terrain(c, map, a) != T::volcano) return true;
				}
			}
			if (terrain(c, map, target) != T::hills) return false;
			for (uint32_t k = 0; k < 2; ++k) {
				const Place a = step(c, map, centre, between(c, n, k));
				if (!on_map(map, a) || a == centre || terrain(c, map, a) == T::mountains || terrain(c, map, a) == T::hills ||
				    terrain(c, map, a) == T::volcano || terrain(c, map, a) == T::forest)
					continue;
				if (terrain(c, map, a) != T::jungle) return true;
			}
			return false;
		};
		if (sees()) tile_of(c, x, y).sight_mask() |= 1u << n;
	}
}

} // namespace civ3::map

CIV3_ADAPTER(map_refresh_tile, civ3::map::refresh_tile);

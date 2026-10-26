// Territory (civ3/include/civ3/game/territory.h, docs/re/map.md, "Territory"):
// the cities' claims on tiles and the borders' hole-filling pass. The code is
// the same in both releases but for the order of a few loads.
//
// The original keeps neighbor_offset's offsets in its frame and argument
// slots, where they stay, with the calls below them; it looks the tiles up
// through the map's vtable each time, and its culture totals at the first
// player's (players + 0x183c) indexed by the owner, unchecked.

#include "civ3/game/territory.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/override.h"

namespace {

using civ3::City;
using civ3::Field;
using civ3::gaddr;
using civ3::Map;
using civ3::Tile;
using rc::Cpu;

// The terrain the pass leaves alone, and whose tiles only the cities' work
// areas claim.
constexpr int32_t ocean = 13;
// The neighbours the pass looks at, in pairs facing each other: neighbor_offset's
// south-west and north-east, and south-east and north-west of the first ring.
constexpr int32_t first_pair[2] = {7, 3}, second_pair[2] = {1, 5};
// The tiles claimant_at looks at, neighbor_offset's 0 to 8.
constexpr int32_t around = 9;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

// A coordinate wrapped once where the map wraps that way, as the original
// inlines map_wrap_x and map_wrap_y.
int32_t wrapped(int32_t v, bool wraps, int32_t size) {
	if (!wraps) return v;
	if (v < 0) return plus(size, v);
	return v >= size ? v - size : v;
}

int32_t culture_total(const Cpu& c, uint32_t player) { return civ3::player(c, player).culture().total(); }

uint8_t territory_of(Cpu& c, const Tile& t) { return static_cast<uint8_t>(t.call_virtual(c, Tile::get_territory)); }
uint32_t features_of(Cpu& c, const Tile& t) { return t.call_virtual(c, Tile::get_features); }

// The tile `n` around (x, y) by neighbor_offset, whose offsets go to dx and
// dy below the calls' depth, wrapped (x first, as `y_first` is not).
struct Place {
	int32_t x, y;
};
Place neighbor(Cpu& c, const Map& map, uint32_t depth, gaddr<int32_t> dx, gaddr<int32_t> dy, int32_t n, int32_t x,
               int32_t y, bool y_first) {
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, dx, dy);
	const uint32_t wraps = map.wrap_flags();
	Place p{};
	const auto wrap_x = [&] { p.x = wrapped(plus(Field<int32_t>(c.mem, dx.addr), x), wraps & Map::wraps_x, map.width()); };
	const auto wrap_y = [&] {
		p.y = wrapped(plus(Field<int32_t>(c.mem, dy.addr), y), wraps & Map::wraps_y, map.height());
	};
	if (y_first) {
		wrap_y();
		wrap_x();
	} else {
		wrap_x();
		wrap_y();
	}
	return p;
}

bool on_map(const Map& map, const Place& p) {
	return p.x >= 0 && p.x < map.width() && p.y >= 0 && p.y < map.height();
}

} // namespace

namespace civ3::territory {

City stronger_claim(Cpu& c, Map, City a, City b) {
	const uint8_t owner_a = a.owner(), owner_b = b.owner();
	const int32_t culture_a = a.culture()[owner_a], culture_b = b.culture()[owner_b];
	if (culture_b < culture_a) return a;
	if (culture_a != culture_b) return b;
	switch (game::compare_founding(a.founded(), b.founded())) {
	case game::Order::earlier: return a;
	case game::Order::later: return b;
	case game::Order::same: break;
	}
	const int32_t total_a = culture_total(c, owner_a), total_b = culture_total(c, owner_b);
	if (total_b < total_a) return a;
	return total_a == total_b && owner_a < owner_b ? a : b;
}

// dx is kept in y's argument slot and dy in a local 4 below the entry esp.
int32_t claimant_at(Cpu& c, Map map, int32_t x, int32_t y) {
	constexpr uint32_t depth = 4;
	City best = direct_at<map::city_at>(c, depth, x, y);
	if (!best) {
		const gaddr<int32_t> dx(c.esp + 8), dy(c.esp - 4);
		for (int32_t n = 0; n < around; ++n) {
			const Place p = neighbor(c, map, depth, dx, dy, n, x, y, false);
			if (!on_map(map, p)) continue;
			const City city = direct_at<map::city_at>(c, depth, p.x, p.y);
			if (!city) continue;
			best = best ? direct_at<stronger_claim>(c, depth, map, best, city) : city;
		}
		if (!best) return 0;
	}
	return best.owner();
}

// The offsets are locals 0xc and 8 below the entry esp.
int32_t hole_owner(Cpu& c, Map map, int32_t x, int32_t y, int32_t index, int32_t owner) {
	constexpr uint32_t depth = 0xc;
	const gaddr<int32_t> dx(c.esp - 0xc), dy(c.esp - 8);
	bool previewed = false;
	if (index > 0) {
		const Place p = neighbor(c, map, depth, dx, dy, index, x, y, true);
		const int32_t claimant = direct_at<claimant_at>(c, depth, map, p.x, p.y);
		previewed = claimant == 0 || claimant == owner;
	}
	const Tile t = direct_at<map::tile_xy>(c, depth, map, x, y);
	if (t.terrain_of(c) == ocean) return 0;
	if (territory_of(c, t) && !(features_of(c, t) & unclaimed)) return 0;
	// A neighbour's territory, or none (false) off the map or marked.
	const auto side = [&](int32_t n, int32_t& v) {
		const Place p = neighbor(c, map, depth, dx, dy, n, x, y, false);
		if (!on_map(map, p)) return false;
		const Tile there = direct_at<map::tile_xy>(c, depth, map, p.x, p.y);
		if (features_of(c, there) & unclaimed) return false;
		v = previewed && index == n ? owner : territory_of(c, there);
		return true;
	};
	const auto pair = [&](const int32_t (&ns)[2]) {
		int32_t a = 0, b = 0;
		const bool has_a = side(ns[0], a);
		const bool has_b = side(ns[1], b);
		return has_a && has_b && a == b ? a : 0;
	};
	const int32_t first = pair(first_pair);
	const int32_t second = pair(second_pair);
	if (first <= 0) return second > 0 ? second : 0;
	if (second > 0 && first != second && culture_total(c, u32(first)) < culture_total(c, u32(second))) return second;
	return first;
}

} // namespace civ3::territory

CIV3_ADAPTER(map_stronger_claim, civ3::territory::stronger_claim);
CIV3_ADAPTER(map_claimant_at, civ3::territory::claimant_at);
CIV3_ADAPTER(map_hole_owner, civ3::territory::hole_owner);

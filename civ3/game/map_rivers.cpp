// Map generation's lakes and rivers (docs/re/map.md, "The lakes and the
// rivers"): a lake on each large landmass without fresh water, then the
// rivers, traced from the coast inland edge by edge, and the bits of the
// tiles' corners that they cross. The code is the same in both releases but
// for the compilers' arrangement of it.
//
// Each step seeds a random generator on the stack from the map's seed
// (docs/re/rand.md, "The map generator's seeds"), and so do the river's
// appeal of a tile and its forks, each from the map's seed and the tile's
// index, so that a tile or a corner draws the same wherever a course asks
// for it. The generators and the offsets that neighbor_offset writes are in
// guest memory below the entry esp, where their addresses are passed on,
// and the calls go below them. The lists of tiles that the original
// allocates are allocated too: a landmass's index that the tiles hold reads
// them as the original's does, past their ends where it is out of range.

#include <array>
#include <cstdlib>
#include <utility>

#include "civ3/crt/runtime.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/tile.h"
#include "civ3/override.h"

namespace {

using civ3::Map;
using civ3::Random;
using civ3::Tile;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }

// The steps along the four directions of a river's course on the grid of
// half tiles (map_generation.h): north-east, south-east, south-west and
// north-west. They are the landmasses' search's steps to the four tiles
// that share an edge with a tile (the image's 0x0068d600 / 0x0067055c and
// its dy at +0x10), which the original reads here too.
constexpr int32_t step_x[4] = {1, 1, -1, -1}, step_y[4] = {-1, 1, 1, -1};

// The direction a quarter turn to the left and to the right, as the
// original's signed remainders give them.
int32_t left_of(int32_t d) { return plus(d, 3) % 4; }
int32_t right_of(int32_t d) { return plus(d, 1) % 4; }

struct Place {
	int32_t x, y;
};

// A tile's place, by the low word of its index: rows of width / 2 tiles,
// whose x are even in even rows and odd in odd ones. The original divides
// with idiv.
Place place_of(Cpu& c, Map map, uint32_t index, const char* fn) {
	const int32_t half = map.width() >> 1;
	if (half == 0) civ3::divide_error(c, fn);
	const int32_t i = static_cast<int32_t>(index & 0xffff);
	const int32_t y = i / half;
	return {static_cast<int32_t>((u32(y) & 1) + u32(i % half) * 2), y};
}

// The index of the tile at a place, as a word: of the low word of x.
uint16_t index_of(Map map, int32_t x, int32_t y) {
	return static_cast<uint16_t>(u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1));
}

// (x, y) wrapped once where the map wraps that way.
Place wrapped(Map map, int32_t x, int32_t y) {
	const uint32_t wraps = map.wrap_flags();
	if (wraps & Map::wraps_x) {
		const int32_t width = map.width();
		if (x < 0) x = plus(width, x);
		else if (x >= width) x = minus(x, width);
	}
	if (wraps & Map::wraps_y) {
		const int32_t height = map.height();
		if (y < 0) y = plus(height, y);
		else if (y >= height) y = minus(y, height);
	}
	return {x, y};
}

bool on_map(Map map, int32_t x, int32_t y) { return x >= 0 && x < map.width() && y >= 0 && y < map.height(); }
bool on_map(Map map, Place p) { return on_map(map, p.x, p.y); }
// The same of the low words of a place, which the rivers' step compares.
bool low_words_on_map(Map map, Place p) {
	return static_cast<int32_t>(u32(p.x) & 0xffff) < map.width() && static_cast<int32_t>(u32(p.y) & 0xffff) < map.height();
}

// The offset of the n-th tile around one (neighbor_offset), through the
// dwords at dx_at and dy_at, which it writes.
Place offset_of(Cpu& c, uint32_t depth, int32_t n, uint32_t dx_at, uint32_t dy_at) {
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, civ3::gaddr<int32_t>(dx_at), civ3::gaddr<int32_t>(dy_at));
	return {static_cast<int32_t>(rc::rd32(c.mem, dx_at)), static_cast<int32_t>(rc::rd32(c.mem, dy_at))};
}

Tile tile_xy_of(Cpu& c, uint32_t depth, Map map, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::map::tile_xy>(c, depth, map, x, y);
}
Tile tile_xy_of(Cpu& c, uint32_t depth, Map map, Place p) { return tile_xy_of(c, depth, map, p.x, p.y); }
Tile tile_by_index(Cpu& c, uint32_t depth, Map map, uint32_t index) {
	return civ3::direct_at<civ3::map::tile_unchecked>(c, depth, map, static_cast<int32_t>(index));
}
bool is_water(Cpu& c, uint32_t depth, Tile t) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, Tile::is_water)) != 0;
}
bool has_river(Cpu& c, uint32_t depth, Tile t) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, Tile::has_river)) != 0;
}
uint8_t rivers_of(Cpu& c, uint32_t depth, Tile t) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, Tile::get_rivers));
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
int32_t draw(Cpu& c, uint32_t depth, Random rng, uint32_t limit) {
	return civ3::direct_at<civ3::random::draw>(c, depth, rng, limit) & 0xffff;
}
void steps(Cpu& c, uint32_t depth, Random rng, int n) {
	for (int k = 0; k < n; ++k) civ3::direct_at<civ3::random::step>(c, depth, rng);
}

// A tile's generator: the map's seed plus the tile's index times `factor`,
// stepped four times.
void seed_at(Cpu& c, uint32_t depth, Random rng, Map map, int32_t x, int32_t y, uint32_t factor) {
	rng.state() = u32(map.seed()) + index_of(map, x, y) * factor;
	steps(c, depth, rng, 4);
}

// The tile beside the place (x, y) on the grid of half tiles, a step of
// `direction` from it: the half of each coordinate, towards zero.
Place beside(int32_t x, int32_t y, int32_t direction, int32_t steps = 1) {
	return {plus(x, times(step_x[direction], steps)) / 2, plus(y, times(step_y[direction], steps)) / 2};
}

// The tile north of the corner (x, y) of the grid, where a river that ends
// there has its source: mountains, set without the map's check of the
// place.
void make_source(Cpu& c, Map map, int32_t x, int32_t y) {
	const Place p = wrapped(map, x / 2, minus(y / 2, 1));
	set_terrain(c, 0, tile_xy_of(c, 0, map, p), Tile::mountains);
}

// The four tiles around the corner south of the tile (x, y): it, the tiles
// south-west and south-east of it and the tile south of it.
Place around_corner(Map map, int32_t x, int32_t y, uint32_t k) {
	return wrapped(map, plus(x, static_cast<int32_t>(k >> 1) - static_cast<int32_t>(k & 1)),
	               plus(y, static_cast<int32_t>((k + 1) >> 1)));
}

// The TERR record of a tile's terrain (the map's scenario_record), of its
// base where its terrain_rule_70 is not -1. The lakes' step looks it up for
// each tile it tests, and reads nothing of it: the irrigation bonus that it
// tests looks the terrain up itself.
void look_up_terrain(Cpu& c, uint32_t depth, Map map, Place p, uint32_t record_at) {
	const bool by_base =
		static_cast<int32_t>(civ3::virtual_at(c, depth, tile_xy_of(c, depth, map, p).addr, Tile::terrain_rule_70)) != -1;
	const uint32_t terrain =
		civ3::virtual_at(c, depth, tile_xy_of(c, depth, map, p).addr, by_base ? Tile::base_terrain : Tile::terrain_type);
	civ3::virtual_at(c, depth, map.addr, Map::scenario_record, {0x52524554, terrain, record_at});
}

int32_t irrigation_bonus(Cpu& c, uint32_t depth, Tile t) {
	return civ3::direct_at<civ3::tile::irrigation_bonus>(c, depth, t);
}

} // namespace

namespace civ3::map {

// Phase one asks the landmass's tiles in their order whether they have fresh
// water; phases two and three take its tiles in a shuffled order (drawn once
// for the whole map) and stop at the first that suits.
void make_lakes(Cpu& c, Map map) {
	constexpr uint32_t depth = 16;
	const Random rng(c, c.esp - 4);
	const uint32_t dx_at = c.esp - 12, dy_at = c.esp - 8, record_at = c.esp - 16;
	const uint32_t order = direct_at<crt::operator_new>(c, depth, u32(map.tile_count()) * 4).addr;
	rng.state() = u32(map.seed()) + 0x7c0;
	steps(c, depth, rng, 3);
	for (uint32_t i = 0; static_cast<int32_t>(i) < int32_t{map.tile_count()}; ++i) rc::wr32(c.mem, order + i * 4, i);
	for (uint32_t i = 0; static_cast<int32_t>(i) < int32_t{map.tile_count()}; ++i) {
		const uint32_t j = draw(c, depth, rng, u32(map.tile_count()) - i) + i;
		if (j == i) continue;
		const uint32_t a = rc::rd32(c.mem, order + i * 4), b = rc::rd32(c.mem, order + j * 4);
		rc::wr32(c.mem, order + i * 4, b);
		rc::wr32(c.mem, order + j * 4, a);
	}

	// Whether every tile around the tile at the index (the tile and its eight
	// neighbours), of those on the map, passes.
	const auto all_around = [&](Place p, auto&& passes) {
		const int32_t x = p.x & 0xffff, y = p.y & 0xffff;
		for (int32_t n = 0; n < 9; ++n) {
			const Place d = offset_of(c, depth, n, dx_at, dy_at);
			const Place q = wrapped(map, plus(x, d.x), plus(y, d.y));
			if (on_map(map, q) && !passes(q)) return false;
		}
		return true;
	};
	// A lake at the first tile of the landmass in the shuffled order without
	// rivers whose tiles around pass.
	const auto lake = [&](int32_t landmass, auto&& passes) {
		for (uint32_t i = 0; static_cast<int32_t>(i) < int32_t{map.tile_count()}; ++i) {
			const Place p = place_of(c, map, rc::rd32(c.mem, order + i * 4), "map_make_lakes");
			if (landmass_of(c, depth, tile_xy_of(c, depth, map, p)) != landmass) continue;
			if (rivers_of(c, depth, tile_xy_of(c, depth, map, p))) continue;
			if (!all_around(p, passes)) continue;
			set_terrain(c, depth, tile_xy_of(c, depth, map, p), Tile::coast);
			return true;
		}
		return false;
	};

	for (int32_t k = 0; k < continent_count(map); ++k) {
		if (map.continents()[u32(k)].tile_count() < 75) continue;
		bool watered = false;
		for (uint32_t i = 0; static_cast<int32_t>(i) < int32_t{map.tile_count()}; ++i) {
			const Place p = place_of(c, map, i, "map_make_lakes");
			if (landmass_of(c, depth, tile_xy_of(c, depth, map, p)) != k) continue;
			if (!static_cast<uint8_t>(
					virtual_at(c, depth, map.addr, Map::has_fresh_water_slot, {u32(p.x) & 0xffff, u32(p.y) & 0xffff})))
				continue;
			look_up_terrain(c, depth, map, p, record_at);
			if (irrigation_bonus(c, depth, tile_xy_of(c, depth, map, p)) > 0) {
				watered = true;
				break;
			}
		}
		if (watered) continue;
		const bool made = lake(k, [&](Place q) {
			look_up_terrain(c, depth, map, q, record_at);
			return !is_water(c, depth, tile_xy_of(c, depth, map, q)) &&
			       irrigation_bonus(c, depth, tile_xy_of(c, depth, map, q)) != 0;
		});
		if (!made) lake(k, [&](Place q) { return !is_water(c, depth, tile_xy_of(c, depth, map, q)); });
	}
	virtual_at(c, depth, map.addr, Map::find_landmasses_slot);
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(order));
}

// The starts are kept in 256 slots, a run of them for each landmass (by its
// share, the runs in the landmasses' order) with their scores, the best
// first. A start takes the place after the first of its landmass's whose
// score is below its own, the slots after it moving down one and the last
// dropped: the original's search leaves its index one past the slot it
// found. A slot without a start holds tile 0, which the test of the starts'
// distance takes as one.
void make_rivers(Cpu& c, Map map) {
	constexpr uint32_t depth = 12;
	const Random rng(c, c.esp - 4);
	const uint32_t dx_at = c.esp - 12, dy_at = c.esp - 8;
	const uint32_t shares = direct_at<crt::operator_new>(c, depth, u32(continent_count(map))).addr;
	const uint32_t order = direct_at<crt::operator_new>(c, depth, u32(map.tile_count()) * 2).addr;
	const uint32_t tiles = map.tile_count();
	const int32_t rivers = static_cast<int32_t>(tiles * 75) / 5000;
	int32_t budget = rivers < 0 ? 0 : rivers > 256 ? 256 : rivers;
	rng.state() = u32(map.seed()) + 0x87b01;
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i)
		rc::wr16(c.mem, order + (i & 0xffff) * 2, static_cast<uint16_t>(i));
	std::array<uint16_t, 256> scores{}, starts{};
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		const uint32_t at = i & 0xffff;
		const uint32_t j = draw(c, depth, rng, u32(map.tile_count()) - i) + at;
		if (j == at) continue;
		const uint16_t a = rc::rd16(c.mem, order + at * 2), b = rc::rd16(c.mem, order + j * 2);
		rc::wr16(c.mem, order + at * 2, b);
		rc::wr16(c.mem, order + j * 2, a);
	}

	// The shares: one river for each landmass of 37 tiles or more, the
	// rest of the budget by the landmasses' sizes from the last but the
	// first, which gets what is left; then the end of each landmass's run
	// of slots, up to the first landmass without one.
	const auto share = [&](uint32_t k) { return rc::rd8(c.mem, shares + k); };
	const auto set_share = [&](uint32_t k, uint32_t v) { rc::wr8(c.mem, shares + k, static_cast<uint8_t>(v)); };
	int32_t total = 0;
	for (uint32_t k = 0; static_cast<int32_t>(k & 0xffff) < continent_count(map); ++k) {
		const int32_t size = map.continents()[k & 0xffff].tile_count();
		set_share(k & 0xffff, size >= 37);
		total = plus(total, size);
		budget = minus(budget, share(k & 0xffff));
	}
	const int32_t last = minus(continent_count(map), 1);
	if (static_cast<uint16_t>(last) >= 1) {
		for (uint32_t k = u32(last) & 0xffff; k; --k) {
			const int32_t size = map.continents()[k].tile_count();
			const int32_t divisor = static_cast<int32_t>(u32(total) & 0xffff);
			if (!divisor) divide_error(c, "map_make_rivers");
			const int32_t part = times(size, budget) / divisor;
			set_share(k, share(k) + u32(part));
			budget = minus(budget, part);
			total = minus(total, size);
		}
	}
	set_share(0, share(0) + u32(budget));
	for (uint32_t k = 1; static_cast<int32_t>(k & 0xffff) < continent_count(map); ++k) {
		const uint32_t v = share(k & 0xffff);
		if (!v) break;
		set_share(k & 0xffff, share((k & 0xffff) - 1) + v);
	}

	// The starts: corners where the coast meets the land (two of the four
	// tiles around it water, on one side), scored by the land of the
	// tile's landmass within 5 tiles of it, more for the nearer and for
	// jungles and marshes.
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		const uint32_t slot = order + (i & 0xffff) * 2;
		const auto landmass = [&] { return landmass_of(c, depth, tile_by_index(c, depth, map, rc::rd16(c.mem, slot))); };
		if (!share(u32(int32_t{landmass()}))) continue;
		const Place here = place_of(c, map, rc::rd16(c.mem, slot), "map_make_rivers");
		const int32_t x = here.x & 0xffff, y = here.y & 0xffff;
		bool water[4] = {};
		int32_t waters = 0, k = 0;
		for (; k < 4; ++k) {
			const Place q = around_corner(map, x, y, u32(k));
			if (!low_words_on_map(map, q)) break;
			if (is_water(c, depth, tile_xy_of(c, depth, map, q))) water[k] = true, ++waters;
		}
		if (k < 4 || waters != 2 || water[0] == water[3]) continue;

		int32_t score = 0;
		for (int32_t n = 0; n < 121; ++n) {
			const Place d = offset_of(c, depth, n, dx_at, dy_at);
			const Place q = wrapped(map, plus(x, d.x), plus(y, d.y));
			if (!low_words_on_map(map, q)) continue;
			if (static_cast<uint16_t>(landmass_of(c, depth, tile_xy_of(c, depth, map, q))) !=
			    static_cast<uint16_t>(landmass()))
				continue;
			score = plus(score, 8);
			const uint32_t terrain = u32(terrain_of(c, depth, tile_xy_of(c, depth, map, q)));
			if (terrain > Tile::volcano) continue;
			// Each ring nearer adds more: 25, 9 and 1 tiles are the rings
			// within 2 and 1 and the tile itself.
			int32_t near = 8, nearer = 16, at = 32;
			if (terrain == Tile::jungle) near = 16, nearer = 32, at = 64;
			else if (terrain == Tile::marsh) near = 32, nearer = 64, at = 64;
			else if (terrain == Tile::flood_plain) continue;
			if (n < 25) score = plus(score, near);
			if (n < 9) score = plus(score, nearer);
			if (n < 1) score = plus(score, at);
		}

		const int16_t lm = landmass();
		const uint32_t low = lm ? share(u32(lm - 1)) : 0, high = share(u32(int32_t{lm}));
		const uint16_t mine = static_cast<uint16_t>(score);
		uint32_t s = low;
		bool better = false;
		while (s < high) {
			better = mine > scores[s];
			++s;
			if (better) break;
		}
		if (!better) continue;
		bool apart = true;
		for (uint32_t m = low; m < high && apart; ++m) {
			const Place q = place_of(c, map, starts[m], "map_make_rivers");
			const int32_t gap_x = std::abs(minus(x, q.x & 0xffff)), gap_y = std::abs(minus(y, q.y & 0xffff));
			int32_t dx = gap_x, dy = gap_y;
			if ((map.wrap_flags() & Map::wraps_x) && dx > map.width() / 2) dx = minus(map.width(), dx);
			if ((map.wrap_flags() & Map::wraps_y) && dy > map.height() / 2) dy = minus(map.height(), dy);
			apart = plus(dx, dy) / 2 > 3;
		}
		if (!apart) continue;
		Place carried_at = here;
		uint16_t carried = mine;
		for (; s < high; ++s) {
			const Place q = place_of(c, map, starts[s], "map_make_rivers");
			starts[s] = index_of(map, carried_at.x, carried_at.y);
			std::swap(scores[s], carried);
			carried_at = q;
		}
	}

	// Each river from its start: from the middle of the edge between the
	// corner's two land tiles, away from the corner.
	for (const uint16_t start : starts) {
		if (!start) continue;
		const Place p = place_of(c, map, start, "map_make_rivers");
		const int32_t x = p.x & 0xffff, y = p.y & 0xffff;
		int32_t sum_x = 0, sum_y = 0;
		bool water[2] = {};
		for (uint32_t k = 0; k < 4; ++k) {
			const Place q = around_corner(map, x, y, k);
			if (!low_words_on_map(map, q)) continue;
			if (!is_water(c, depth, tile_xy_of(c, depth, map, q))) {
				sum_x = plus(sum_x, q.x & 0xffff);
				sum_y = plus(sum_y, q.y & 0xffff);
			} else if (k < 2) {
				water[k] = true;
			}
		}
		const int32_t direction = water[0] ? (water[1] ? 1 : 2) : (water[1] ? 0 : 3);
		direct_at<river_course>(c, depth, map, sum_x, sum_y, direction, 0, 0, 0, 0);
	}
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(order));

	// The corners' bits: north, east, south and west (neighbor_offset's 8,
	// 2, 4 and 6).
	for (uint32_t i = 0; static_cast<uint16_t>(i) < map.tile_count(); ++i) {
		const Place p = place_of(c, map, i, "map_make_rivers");
		const int32_t x = p.x & 0xffff, y = p.y & 0xffff;
		for (int32_t corner = 0; corner < 8; corner += 2) {
			const Place d = offset_of(c, depth, corner ? corner : 8, dx_at, dy_at);
			const Place q = wrapped(map, plus(x, d.x), plus(y, d.y));
			if (!low_words_on_map(map, q)) continue;
			if (direct_at<river_crosses>(c, depth, map, x, y, q.x & 0xffff, q.y & 0xffff))
				virtual_at(c, depth, tile_by_index(c, depth, map, i & 0xffff).addr, Tile::add_rivers,
				           {1u << corner});
		}
	}
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(shares));
}

bool river_course(Cpu& c, Map map, int32_t x, int32_t y, int32_t direction, int32_t length, int32_t since_fork,
                  int32_t turn, int32_t straight) {
	constexpr uint32_t depth = 12;
	const gaddr<int32_t> scores(c.esp - 12);
	if (length > 20) {
		make_source(c, map, minus(x, step_x[direction]), minus(y, step_y[direction]));
		return true;
	}
	const bool ne_sw = !(direction & 1);
	direct_at<add_river_edge>(c, depth, map, x, y, ne_sw);
	const int32_t cx = plus(x, step_x[direction]), cy = plus(y, step_y[direction]);
	const auto appeal = [&](int32_t d, int32_t divisor) {
		return direct_at<river_edge_appeal>(c, depth, map, plus(cx, step_x[d]), plus(cy, step_y[d]), d, length,
		                                    divisor);
	};
	const int32_t left = turn < -1 ? -1 : appeal(left_of(direction), turn >= 0 ? 0 : 2);
	rc::wr32(c.mem, scores.addr, u32(left));
	const int32_t ahead =
		appeal(direction, straight >= 2 ? static_cast<int32_t>(1u << ((u32(straight) - 1) & 31)) : 0);
	rc::wr32(c.mem, scores.addr + 4, u32(ahead));
	const int32_t right = turn > 1 ? -1 : appeal(right_of(direction), turn <= 0 ? 0 : 2);
	rc::wr32(c.mem, scores.addr + 8, u32(right));
	if (left < 0 && ahead < 0 && right < 0) {
		if (length >= 4 && since_fork >= 2) {
			const int32_t back = plus(direction, 2) % 4;
			make_source(c, map, minus(x, step_x[back]), minus(y, step_y[back]));
			return true;
		}
	} else if (direct_at<river_fork>(c, depth, map, cx, cy, direction, length, since_fork, turn, straight, scores)) {
		return true;
	}
	direct_at<clear_river_edge>(c, depth, map, x, y, ne_sw);
	return false;
}

// The order of the three by their scores, the first of the comparisons
// that holds (ties keep the earlier first): left, ahead, right or the
// others. A fork when the best is no more than an eighth above the second.
bool river_fork(Cpu& c, Map map, int32_t x, int32_t y, int32_t direction, int32_t length, int32_t since_fork,
                int32_t turn, int32_t straight, gaddr<int32_t> scores) {
	constexpr uint32_t depth = 4;
	const Random rng(c, c.esp - 4);
	seed_at(c, depth, rng, map, x, y, 42);
	const auto score = [&](int32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, scores.addr + u32(k) * 4)); };
	const int32_t s0 = score(0), s1 = score(1), s2 = score(2);
	int32_t order[3];
	if (s0 >= s1 && s1 >= s2) order[0] = 0, order[1] = 1, order[2] = 2;
	else if (s0 >= s2 && s2 >= s1) order[0] = 0, order[1] = 2, order[2] = 1;
	else if (s1 >= s0 && s0 >= s2) order[0] = 1, order[1] = 0, order[2] = 2;
	else if (s1 >= s2 && s2 >= s0) order[0] = 1, order[1] = 2, order[2] = 0;
	else if (s2 >= s0 && s0 >= s1) order[0] = 2, order[1] = 0, order[2] = 1;
	else order[0] = 2, order[1] = 1, order[2] = 0;
	int32_t ways = 1;
	if (since_fork >= 2) {
		const int32_t best = score(order[0]), next = score(order[1]);
		if (minus(best, next) > best >> 3) {
			if (next >= 0) ways = draw(c, depth, rng, 2) + 1;
		} else {
			ways = 2;
			if (score(order[2]) >= 0) ways = draw(c, depth, rng, 2) + 2;
		}
	}
	bool sourced = false;
	for (int32_t j = 0; j < ways; ++j) {
		int32_t d = direction, t = turn, s = 0;
		switch (order[j]) {
		case 0: d = left_of(direction), t = minus(turn, 1); break;
		case 1: s = plus(straight, 1); break;
		default: d = right_of(direction), t = plus(turn, 1); break;
		}
		const int32_t since = ways == 2 ? 0 : plus(since_fork, 1);
		if (direct_at<river_course>(c, depth, map, plus(x, step_x[d]), plus(y, step_y[d]), d, plus(length, 1),
		                            since, t, s))
			sourced = true;
	}
	return sourced;
}

int32_t river_edge_appeal(Cpu& c, Map map, int32_t x, int32_t y, int32_t direction, int32_t length,
                          int32_t divisor) {
	constexpr uint32_t depth = 8;
	const uint32_t dx_at = c.esp - 8, dy_at = c.esp - 4;
	// The sides of the edge: the directions to the tiles beside its middle.
	const int32_t side = ~direction & 1, other = side + 2;
	const auto land = [&](Place p) { return on_map(map, p) && !is_water(c, depth, tile_xy_of(c, depth, map, p)); };
	const auto dry = [&](Place p) { return on_map(map, p) && !has_river(c, depth, tile_xy_of(c, depth, map, p)); };
	if (!land(beside(x, y, side)) || !land(beside(x, y, other))) return -1;
	// The next edges ahead, whose tiles beside and beyond may have no river.
	for (int32_t ahead = 2; ahead <= 4; ahead += 2) {
		const int32_t ax = plus(x, times(step_x[direction], ahead)), ay = plus(y, times(step_y[direction], ahead));
		const bool near = ahead == 2;
		if (near && !land(beside(ax, ay, side))) return -1;
		if (!dry(beside(ax, ay, side))) return -1;
		if (!dry(beside(ax, ay, side, 3))) return -1;
		if (near && !land(beside(ax, ay, other))) return -1;
		if (!dry(beside(ax, ay, other))) return -1;
		if (!dry(beside(ax, ay, other, 3))) return -1;
	}
	const int32_t fx = plus(x, times(step_x[direction], 6)), fy = plus(y, times(step_y[direction], 6));
	const Place left = beside(fx, fy, side), right = beside(fx, fy, other);
	if (!on_map(map, left) || !on_map(map, right)) return -1;
	int32_t sum = 0;
	for (int32_t n = 0; n < 49; ++n) {
		const Place d = offset_of(c, depth, n, dx_at, dy_at);
		for (const Place p : {left, right}) {
			const int32_t tx = plus(p.x, d.x), ty = plus(p.y, d.y);
			if (on_map(map, tx, ty))
				sum = plus(sum, direct_at<river_tile_appeal>(c, depth, map, tx, ty, length, plus(n, 1)));
		}
	}
	return divisor > 0 ? sum / divisor : sum;
}

int32_t river_tile_appeal(Cpu& c, Map map, int32_t x, int32_t y, int32_t length, int32_t rank) {
	constexpr uint32_t depth = 4;
	const Random rng(c, c.esp - 4);
	seed_at(c, depth, rng, map, x, y, 666);
	if (!on_map(map, x, y) || is_water(c, depth, tile_xy_of(c, depth, map, x, y))) return -10;
	const bool early = length < 4, late = length >= 8;
	int32_t v;
	switch (u32(terrain_of(c, depth, tile_xy_of(c, depth, map, x, y)))) {
	case Tile::desert: v = early ? 2 : late ? -1 : 0; break;
	case Tile::plains:
	case Tile::forest:
	case Tile::jungle:
	case Tile::marsh: v = early ? 4 : late ? -1 : 2; break;
	case Tile::grassland: v = early ? 5 : late ? -1 : 2; break;
	case Tile::hills: v = early ? -3 : 5; break;
	case Tile::mountains: v = early ? -3 : late ? 15 : 10; break;
	case Tile::volcano: v = -5; break;
	default: v = early ? 0 : late ? -1 : 0; break;
	}
	v = v + draw(c, depth, rng, 11) - 5;
	if (rank <= 2) v *= 2;
	if (rank <= 1) v *= 2;
	return v + draw(c, depth, rng, 11) - 5;
}

void add_river_edge(Cpu& c, Map map, int32_t x, int32_t y, bool ne_sw) {
	const int32_t side = ne_sw;
	const Place a = beside(x, y, side), b = beside(x, y, side + 2);
	if (on_map(map, a)) virtual_at(c, 0, tile_xy_of(c, 0, map, a).addr, Tile::add_rivers, {ne_sw ? 0x80u : 0x20u});
	if (on_map(map, b)) virtual_at(c, 0, tile_xy_of(c, 0, map, b).addr, Tile::add_rivers, {ne_sw ? 0x08u : 0x02u});
}

void clear_river_edge(Cpu& c, Map map, int32_t x, int32_t y, bool ne_sw) {
	const int32_t side = ne_sw;
	const Place a = beside(x, y, side), b = beside(x, y, side + 2);
	if (on_map(map, a)) virtual_at(c, 0, tile_xy_of(c, 0, map, a).addr, Tile::clear_rivers, {ne_sw ? 0x80u : 0x20u});
	if (on_map(map, b)) virtual_at(c, 0, tile_xy_of(c, 0, map, b).addr, Tile::clear_rivers, {ne_sw ? 0x08u : 0x02u});
}

// The corner is between the directions before and after it round the tile
// (neighbor_offset's numbers modulo 8, the bits of `rivers`): on each side
// of it, the tile's edge there or the edge of the tile beside it that meets
// the corner.
bool river_crosses(Cpu& c, Map map, int32_t x, int32_t y, int32_t x2, int32_t y2) {
	constexpr uint32_t depth = 8;
	const uint32_t dx_at = c.esp - 8, dy_at = c.esp - 4;
	const int32_t n =
		static_cast<int32_t>(virtual_at(c, depth, map.addr, Map::neighbor_index_slot, {u32(x), u32(y), u32(x2), u32(y2), 9}));
	const int32_t before = plus(n, 7) % 8, after = plus(n, 1) % 8;
	const auto bit = [](int32_t i) { return static_cast<uint8_t>(1u << (u32(i) & 31)); };
	const auto neighbor = [&](int32_t k) {
		const Place d = offset_of(c, depth, k, dx_at, dy_at);
		return wrapped(map, plus(x, d.x), plus(y, d.y));
	};
	const Place p1 = neighbor(before), p2 = neighbor(after);
	const auto side = [&](Place p, int32_t mine, int32_t theirs) {
		return on_map(map, p) && ((bit(mine) & rivers_of(c, depth, tile_xy_of(c, depth, map, x, y))) ||
		                          (bit(theirs) & rivers_of(c, depth, tile_xy_of(c, depth, map, p))));
	};
	const bool first = side(p1, before, after);
	const bool second = side(p2, after, before);
	return first && second;
}

} // namespace civ3::map

CIV3_ADAPTER(map_make_lakes, civ3::map::make_lakes);
CIV3_ADAPTER(map_make_rivers, civ3::map::make_rivers);
CIV3_ADAPTER(map_river_course, civ3::map::river_course);
CIV3_ADAPTER(map_river_fork, civ3::map::river_fork);
CIV3_ADAPTER(map_river_edge_appeal, civ3::map::river_edge_appeal);
CIV3_ADAPTER(map_river_tile_appeal, civ3::map::river_tile_appeal);
CIV3_ADAPTER(map_add_river_edge, civ3::map::add_river_edge);
CIV3_ADAPTER(map_clear_river_edge, civ3::map::clear_river_edge);
CIV3_ADAPTER(map_river_crosses, civ3::map::river_crosses);

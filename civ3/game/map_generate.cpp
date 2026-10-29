// A generated map (docs/re/map.md, "Generation"): the map's slot 0x74, which
// calls the generation's steps in order, the new game's call of it under the
// busy cursor, and the chokepoints marked on the result. The code is the same
// in both releases but for the compilers' arrangement of it and the places of
// a few locals in the frames.
//
// The steps are hand-written (map_generation.cpp, map_terrain.cpp,
// map_rivers.cpp, map_placement.cpp) and called directly, but the two the
// original calls through the map's vtable (the reset, slot 0x78, and the
// terrain's fixes, slot 0x80), which stay calls through it as in the other
// steps; so does the progress dialog's step (slot 0xc), the interface's.
// Slot 0x74 and the call before it keep the original's frames' sizes, so
// that slot 0x80's Extras chore (map::fix_terrain) runs where the
// original's does: its explode work buffer, which the heap keeps after it,
// holds addresses of that frame.

#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/new_game.h"
#include "civ3/override.h"

CIV3_RECOMPILED(window_shown);
CIV3_RECOMPILED(cursor_refresh);
CIV3_RECOMPILED(game_resize_continents);
CIV3_RECOMPILED(map_refresh_tile);
CIV3_RECOMPILED(message_log_begin_progress);
CIV3_RECOMPILED(request_redraw);
CIV3_HAND_WRITTEN(is_multiplayer);

namespace {

using civ3::Field;
using civ3::Map;
using civ3::Tile;
using civ3::gaddr;
using rc::Cpu;
namespace globals = civ3::globals;
namespace map = civ3::map;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }

// The map's slots these call: the terrain's reset (map::reset_terrain),
// the landmasses' count and a landmass by its index.
constexpr uint32_t reset_terrain_slot = 0x078, continent_count_slot = 0x088, continent_slot = 0x084;
// The features' bit of a chokepoint, which mark_chokepoints sets, and bit 22,
// of a tile that the terrain's fixes keep, which the generation clears after
// them.
constexpr uint32_t chokepoint = 1u << 23, kept = 1u << 22;
// A part of a landmass that a chokepoint parts from the rest has more than
// this many tiles, and the rest too.
constexpr int32_t part_min = 25;
constexpr uint32_t idc_wait = 0x7f02;
// The progress dialog's steps of a generated map.
constexpr uint32_t generation_steps = 0x16;

// A tile's place by its index (the index's low word): its row by `idiv` of
// the half width, and twice the remainder plus the row's parity.
struct Place {
	int32_t x, y;
};
Place place_of(Cpu& c, const Map& map, uint32_t index, const char* fn) {
	const int32_t half = map.width() >> 1;
	if (half == 0) civ3::divide_error(c, fn);
	const int32_t i = static_cast<int32_t>(index & 0xffff);
	const int32_t y = i / half;
	return {plus(y & 1, (i % half) * 2), y};
}
// x + dx and y + dy, wrapped once where the map wraps that way.
Place wrapped(const Map& map, int32_t x, int32_t y, int32_t dx, int32_t dy) {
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
	return {nx, ny};
}
bool on_map(const Map& map, int32_t x, int32_t y) {
	return x >= 0 && x < map.width() && y >= 0 && y < map.height();
}
// The index of the tile at a place, as the map's tile_xy computes it, in a
// word.
uint32_t index_of(const Map& map, int32_t x, int32_t y) {
	return (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xffff) >> 1)) & 0xffff;
}

// The four tiles that share an edge with a tile, (dx, dy), as the table at
// 0x0068d600 / 0x0067055c has them.
constexpr int32_t edge_dx[] = {1, 1, -1, -1}, edge_dy[] = {-1, 1, 1, -1};

Tile at_xy(Cpu& c, uint32_t depth, const Map& map, int32_t x, int32_t y) {
	return civ3::direct_at<map::tile_xy>(c, depth, map, x, y);
}
Tile at_index(Cpu& c, uint32_t depth, const Map& map, uint32_t index) {
	return civ3::direct_at<map::tile_unchecked>(c, depth, map, static_cast<int32_t>(index));
}
int16_t landmass_of(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<int16_t>(civ3::virtual_at(c, depth, t.addr, Tile::get_landmass));
}
bool is_water(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, Tile::is_water)) != 0;
}
void progress(Cpu& c, uint32_t depth, const Map& map) { civ3::virtual_at(c, depth, map.addr, map::progress_slot); }

} // namespace

namespace civ3::map {

// For each tile whose landmass differs on two or more of the four tiles that
// share an edge with it (or they are off the map), but for pairs of them
// whose corner tile between is of its landmass: from each of its eight
// neighbours of its landmass in turn, the tiles of its kind (land by the
// eight neighbours, water by the four) reached without it, which the tiles
// reached from the neighbours before it have no part in. Where that part
// has more than 25 tiles and fewer than the landmass's less 25, the tile is
// a chokepoint.
//
// The offsets are locals at GOG's places (Steam's frame is 0x10 bytes
// deeper, its offsets lower).
void mark_chokepoints(Cpu& c, Map map) {
	constexpr uint32_t depth = 0x54;
	const uint32_t dx_at = c.esp - 0x18, dy_at = c.esp - 0x14;
	const uint32_t visited = direct_at<crt::operator_new>(c, depth, u32(map.tile_count())).addr;
	const uint32_t queue = direct_at<crt::operator_new>(c, depth, u32(map.tile_count()) << 1).addr;
	const auto offset = [&](int32_t n) {
		direct_at<map::neighbor_offset>(c, depth, n, gaddr<int32_t>(dx_at), gaddr<int32_t>(dy_at));
		return Place{static_cast<int32_t>(rc::rd32(c.mem, dx_at)), static_cast<int32_t>(rc::rd32(c.mem, dy_at))};
	};
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		const Place p = place_of(c, map, i, "map_mark_chokepoints");
		const int32_t landmass = landmass_of(c, depth, at_index(c, depth, map, i));
		const int32_t x = static_cast<int32_t>(u32(p.x) & 0xffff), y = static_cast<int32_t>(u32(p.y) & 0xffff);
		// The edges whose tile is off the map or of another landmass, the
		// places compared by their low words.
		bool apart[4];
		int32_t edges = 0;
		for (int k = 0; k < 4; ++k) {
			const Place n = wrapped(map, x, y, edge_dx[k], edge_dy[k]);
			const int32_t nx = static_cast<int32_t>(u32(n.x) & 0xffff), ny = static_cast<int32_t>(u32(n.y) & 0xffff);
			apart[k] = !(nx < map.width() && ny < map.height() &&
			             landmass_of(c, depth, at_xy(c, depth, map, nx, ny)) == landmass);
			if (apart[k]) ++edges;
		}
		if (edges < 2) continue;
		// Two such edges meet at a corner: east, south, west and north.
		const auto corner_apart = [&](int32_t cx, int32_t cy) {
			return !on_map(map, cx, cy) || landmass_of(c, depth, at_xy(c, depth, map, cx, cy)) != landmass;
		};
		if (apart[0] && apart[1] && corner_apart(x + 2, y)) --edges;
		if (apart[1] && apart[2] && corner_apart(x, y + 2)) --edges;
		if (apart[2] && apart[3] && corner_apart(x - 2, y)) --edges;
		if (apart[3] && apart[0] && corner_apart(x, y - 2)) --edges;
		if (edges < 2) continue;
		for (uint32_t k = 0; k < map.tile_count(); ++k) rc::wr8(c.mem, visited + k, 0);
		rc::wr8(c.mem, visited + i, 1);
		for (int32_t n = 1; n < 9; ++n) {
			const Place d = offset(n);
			const Place start = wrapped(map, x, y, d.x, d.y);
			if (!on_map(map, start.x, start.y)) continue;
			const Tile t = at_xy(c, depth, map, start.x, start.y);
			const uint16_t own = static_cast<uint16_t>(landmass_of(c, depth, at_index(c, depth, map, i)));
			if (static_cast<uint16_t>(landmass_of(c, depth, t)) != own) continue;
			const bool water = is_water(c, depth, at_index(c, depth, map, i));
			// A walk, breadth first, through a queue of tile indices from
			// the neighbour, which it takes whether it is visited or not.
			const uint32_t first = index_of(map, start.x, start.y);
			rc::wr16(c.mem, queue, static_cast<uint16_t>(first));
			rc::wr8(c.mem, visited + first, 1);
			int32_t head = 0, tail = 1, size = 1;
			const auto take = [&](int32_t qx, int32_t qy, bool want_water) {
				if (!on_map(map, qx, qy)) return;
				if (is_water(c, depth, at_xy(c, depth, map, qx, qy)) != want_water) return;
				const uint32_t at = index_of(map, qx, qy);
				if (rc::rd8(c.mem, visited + at)) return;
				rc::wr16(c.mem, queue + u32(tail) * 2, static_cast<uint16_t>(at));
				rc::wr8(c.mem, visited + at, 1);
				++size;
				++tail;
			};
			do {
				const Place q = place_of(c, map, rc::rd16(c.mem, queue + u32(head) * 2), "map_mark_chokepoints");
				++head;
				const int32_t qx = static_cast<int32_t>(u32(q.x) & 0xffff), qy = static_cast<int32_t>(u32(q.y) & 0xffff);
				if (water) {
					for (int k = 0; k < 4; ++k) {
						const Place e = wrapped(map, qx, qy, edge_dx[k], edge_dy[k]);
						take(e.x, e.y, true);
					}
				} else {
					for (int32_t m = 1; m < 9; ++m) {
						const Place o = offset(m);
						const Place e = wrapped(map, qx, qy, o.x, o.y);
						take(e.x, e.y, false);
					}
				}
			} while (tail > head);
			if (size <= part_min) continue;
			const int32_t lm = landmass_of(c, depth, at_index(c, depth, map, i));
			const Continent whole(c, virtual_at(c, depth, map.addr, continent_slot, {u32(lm)}));
			if (size < minus(whole.tile_count(), part_min)) {
				virtual_at(c, depth, at_index(c, depth, map, i).addr, Tile::set_flags,
				           {Tile::features, chokepoint, 0xffffffff, 0xffffffff});
				break;
			}
		}
	}
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(visited));
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(queue));
}

// Slot 0x74. The arrays per landmass and per tile that the regions use are
// the map's own, made here and freed after the climate's step; the seed is
// stored after the reset, which clears it.
void generate(Cpu& c, Map map, int32_t seed, bool several_people, int32_t seafaring) {
	constexpr uint32_t depth = 8;
	virtual_at(c, depth, map.addr, reset_terrain_slot, {u32(Tile::ocean), 0});
	map.seed() = seed;
	direct_at<finalize_settings>(c, depth, map);
	progress(c, depth, map);
	direct_at<make_land>(c, depth, map);
	if (map.world().final_landmass() == civ3::WorldCharacteristics::continents) direct_at<separate_continents>(c, depth, map);
	progress(c, depth, map);
	direct_at<make_coasts>(c, depth, map);
	progress(c, depth, map);
	direct_at<make_hills>(c, depth, map);
	progress(c, depth, map);
	if (virtual_at(c, depth, map.addr, continent_count_slot) != 0) {
		const uint32_t words = virtual_at(c, depth, map.addr, continent_count_slot) << 1;
		map.landmass_regions().set(direct_at<crt::operator_new>(c, depth, words).addr);
		const uint32_t bytes = virtual_at(c, depth, map.addr, continent_count_slot) << 1;
		for (uint32_t k = 0; k < bytes; ++k) rc::wr8(c.mem, map.landmass_regions().get() + k, 0);
	}
	if (map.tile_count() != 0) {
		const uint32_t bytes = u32(map.tile_count()) << 1;
		map.tile_regions().set(direct_at<crt::operator_new>(c, depth, bytes).addr);
		for (uint32_t k = 0; k < bytes; ++k) rc::wr8(c.mem, map.tile_regions().get() + k, 0xff);
	}
	progress(c, depth, map);
	direct_at<make_regions>(c, depth, map);
	progress(c, depth, map);
	direct_at<make_climate>(c, depth, map);
	progress(c, depth, map);
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(map.landmass_regions().get()));
	map.landmass_regions() = nullptr;
	direct_at<crt::operator_delete>(c, depth, gaddr<void>(map.tile_regions().get()));
	map.tile_regions() = nullptr;
	progress(c, depth, map);
	direct_at<make_lakes>(c, depth, map);
	progress(c, depth, map);
	direct_at<make_rivers>(c, depth, map);
	progress(c, depth, map);
	// Deserts with a river become flood plains.
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		if (!static_cast<uint8_t>(virtual_at(c, depth, direct_at<tile_unchecked>(c, depth, map, i).addr, Tile::has_river)))
			continue;
		if (virtual_at(c, depth, direct_at<tile_unchecked>(c, depth, map, i).addr, Tile::terrain_type) != Tile::desert)
			continue;
		virtual_at(c, depth, direct_at<tile_unchecked>(c, depth, map, i).addr, Tile::set_terrain_at,
		           {u32(Tile::flood_plain), 0xffffffff, 0xffffffff});
	}
	progress(c, depth, map);
	virtual_at(c, depth, map.addr, Map::fix_terrain_slot);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i)
		virtual_at(c, depth, direct_at<tile_unchecked>(c, depth, map, i).addr, Tile::clear_flags,
		           {Tile::features, kept, 0xffffffff, 0xffffffff});
	progress(c, depth, map);
	direct_at<place_resources>(c, depth, map, 1);
	progress(c, depth, map);
	direct_at<place_huts>(c, depth, map, 1);
	progress(c, depth, map);
	direct_at<add_bonus_grassland>(c, depth, map, 1);
	progress(c, depth, map);
	direct_at<place_start_locations>(c, depth, map, true, 0, several_people ? -1 : 1, !several_people, seafaring);
	progress(c, depth, map);
}

// The busy cursor, and the progress dialog of its steps started where no
// busy cursor was up, as the scenario's map (map::set_up_scenario) has them.
// A game of several people is a multiplayer game or a hotseat one.
void generate_world(Cpu& c, Map map, int32_t seed, int32_t seafaring) {
	constexpr uint32_t depth = 0x18;
	const uint32_t saved = import_at(c, depth, imports::GetCursor);
	import_at(c, depth, imports::SetCursor, {import_at(c, depth, imports::LoadCursorA, {0, idc_wait})});
	const bool started = Field<uint8_t>(c.mem, globals::cursor_busy_flag) == 0;
	if (started) method_at(c, depth, civ3_message_log_begin_progress, globals::message_log, {generation_steps, 1, 0});
	const bool several_people = static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer)) != 0 || the_game(c).is_offline_mp() != 0;
	if (seed == 0) seed = static_cast<int32_t>(import_at(c, depth, imports::timeGetTime));
	direct_at<generate>(c, depth, map, seed, several_people, seafaring);
	direct_at<mark_chokepoints>(c, depth, map);
	progress(c, depth, map);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Place p = place_of(c, map, u32(i), "map_generate_world");
		method_at(c, depth, civ3_map_refresh_tile, map.addr, {u32(p.x) & 0xffff, u32(p.y) & 0xffff});
	}
	progress(c, depth, map);
	call_at(c, depth, civ3_request_redraw);
	const uint32_t landmasses = virtual_at(c, depth, map.addr, continent_count_slot);
	method_at(c, depth, civ3_game_resize_continents, globals::game, {landmasses});
	progress(c, depth, map);
	if (started) {
		Field<uint8_t> busy{c.mem, globals::cursor_busy_flag};
		if (busy || method_at(c, depth, civ3_window_shown, globals::cursor_object) != 0) {
			import_at(c, depth, imports::SetCursor, {Field<uint32_t>(c.mem, globals::cursor_handle)});
			busy = 0;
		}
		method_at(c, depth, civ3_cursor_refresh, globals::cursor_object);
	}
	import_at(c, depth, imports::SetCursor, {saved});
}

} // namespace civ3::map

CIV3_ADAPTER(map_mark_chokepoints, civ3::map::mark_chokepoints);
CIV3_ADAPTER(map_generate, civ3::map::generate);
CIV3_ADAPTER(map_generate_world, civ3::map::generate_world);

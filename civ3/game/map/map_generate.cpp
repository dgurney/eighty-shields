// A generated map: the map's slot 0x74, which
// calls the generation's steps in order, the new game's call of it under the
// busy cursor, and the chokepoints marked on the result.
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

#include "civ3/engine/window.h"
#include "civ3/globals.h"
#include "platform/timer.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/map.h"
#include "civ3/game/map_sight.h"
#include "civ3/game/interface.h"
#include "platform/input.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/new_game.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::Map;
using civ3::Tile;
namespace map = civ3::map;

// The features' bit of a chokepoint, which mark_chokepoints sets, and bit 22,
// of a tile that the terrain's fixes keep, which the generation clears after
// them.
constexpr uint32_t chokepoint = 1u << 23, kept = 1u << 22;
// A part of a landmass that a chokepoint parts from the rest has more than
// this many tiles, and the rest too.
constexpr int32_t part_min = 25;
constexpr platform::input::SystemCursor idc_wait = platform::input::SystemCursor::wait;
// The progress dialog's steps of a generated map.
constexpr uint32_t generation_steps = 0x16;

// A tile's place by its index (the index's low word): its row by `idiv` of
// the half width, and twice the remainder plus the row's parity.
using Place = civ3::map::TileCoords;
// x + dx and y + dy, wrapped once where the map wraps that way.
Place wrapped(Map* map, int32_t x, int32_t y, int32_t dx, int32_t dy) {
	const uint32_t wraps = map->wrap_flags;
	int32_t nx = x + dx, ny = y + dy;
	if (wraps & Map::wraps_x) {
		const int32_t width = map->width;
		if (nx < 0) nx = width + nx;
		else if (nx >= width) nx = nx - width;
	}
	if (wraps & Map::wraps_y) {
		const int32_t height = map->height;
		if (ny < 0) ny = height + ny;
		else if (ny >= height) ny = ny - height;
	}
	return {nx, ny};
}
// The index of the tile at a place, as the map's tile_xy computes it, in a
// word.

// The four tiles that share an edge with a tile, (dx, dy), as the table at
// 0x0067055c has them.
constexpr int32_t edge_dx[] = {1, 1, -1, -1}, edge_dy[] = {-1, 1, 1, -1};

Tile* at_xy(Map* map, int32_t x, int32_t y) {
	return map->tile_xy(x, y);
}
Tile* at_index(Map* map, uint32_t index) {
	return map->tile_unchecked(static_cast<int32_t>(index));
}

} // namespace

// For each tile whose landmass differs on two or more of the four tiles that
// share an edge with it (or they are off the map), but for pairs of them
// whose corner tile between is of its landmass: from each of its eight
// neighbours of its landmass in turn, the tiles of its kind (land by the
// eight neighbours, water by the four) reached without it, which the tiles
// reached from the neighbours before it have no part in. Where that part
// has more than 25 tiles and fewer than the landmass's less 25, the tile is
// a chokepoint.
//
// The offsets are locals at the original's places.
void civ3::Map::mark_chokepoints(civ3::GameState& rules_state) {
	Map* map = this;
	int32_t dx_at{};
	int32_t dy_at{};
	const auto visited = static_cast<uint8_t*>(crt::operator_new(static_cast<uint32_t>(map->tile_count)));
	const auto queue = static_cast<uint16_t*>(crt::operator_new(static_cast<uint32_t>(map->tile_count) << 1));
	const auto seen = visited;
	const auto queued = queue;
	const auto offset = [&](int32_t n) {
		map::neighbor_offset(n, &dx_at, &dy_at);
		return Place{dx_at, dy_at};
	};
	for (uint32_t i = 0; i < map->tile_count; ++i) {
		const Place p = map->tile_coords(i, "map_mark_chokepoints");
		const int32_t landmass = at_index(map, i)->get_landmass();
		const int32_t x = static_cast<int32_t>(static_cast<uint32_t>(p.x) & 0xffff), y = static_cast<int32_t>(static_cast<uint32_t>(p.y) & 0xffff);
		// The edges whose tile is off the map or of another landmass, the
		// places compared by their low words.
		bool apart[4];
		int32_t edges = 0;
		for (int k = 0; k < 4; ++k) {
			const Place n = wrapped(map, x, y, edge_dx[k], edge_dy[k]);
			const int32_t nx = static_cast<int32_t>(static_cast<uint32_t>(n.x) & 0xffff), ny = static_cast<int32_t>(static_cast<uint32_t>(n.y) & 0xffff);
			apart[k] = !(nx < map->width && ny < map->height &&
			             at_xy(map, nx, ny)->get_landmass() == landmass);
			if (apart[k]) ++edges;
		}
		if (edges < 2) continue;
		// Two such edges meet at a corner: east, south, west and north.
		const auto corner_apart = [&](int32_t cx, int32_t cy) {
			return !map->in_bounds(cx, cy) || at_xy(map, cx, cy)->get_landmass() != landmass;
		};
		if (apart[0] && apart[1] && corner_apart(x + 2, y)) --edges;
		if (apart[1] && apart[2] && corner_apart(x, y + 2)) --edges;
		if (apart[2] && apart[3] && corner_apart(x - 2, y)) --edges;
		if (apart[3] && apart[0] && corner_apart(x, y - 2)) --edges;
		if (edges < 2) continue;
		for (uint32_t k = 0; k < map->tile_count; ++k) seen[k] = 0;
		seen[i] = 1;
		for (int32_t n = 1; n < 9; ++n) {
			const Place d = offset(n);
			const Place start = wrapped(map, x, y, d.x, d.y);
			if (!map->in_bounds(start.x, start.y)) continue;
			Tile* t = at_xy(map, start.x, start.y);
			const uint16_t own = static_cast<uint16_t>(at_index(map, i)->get_landmass());
			if (static_cast<uint16_t>(t->get_landmass()) != own) continue;
			const bool water = (at_index(map, i)->is_water() != 0);
			// A walk, breadth first, through a queue of tile indices from
			// the neighbour, which it takes whether it is visited or not.
			const uint32_t first = static_cast<uint32_t>(map->tile_index(start.x, start.y));
			queued[0] = static_cast<uint16_t>(first);
			seen[static_cast<int32_t>(first)] = 1;
			int32_t head = 0, tail = 1, size = 1;
			const auto take = [&](int32_t qx, int32_t qy, bool want_water) {
				if (!map->in_bounds(qx, qy)) return;
				if ((at_xy(map, qx, qy)->is_water() != 0) != want_water) return;
				const uint32_t at = static_cast<uint32_t>(map->tile_index(qx, qy));
				if (seen[static_cast<int32_t>(at)]) return;
				queued[tail] = static_cast<uint16_t>(at);
				seen[static_cast<int32_t>(at)] = 1;
				++size;
				++tail;
			};
			do {
				const Place q = map->tile_coords(queued[head], "map_mark_chokepoints");
				++head;
				const int32_t qx = static_cast<int32_t>(static_cast<uint32_t>(q.x) & 0xffff), qy = static_cast<int32_t>(static_cast<uint32_t>(q.y) & 0xffff);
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
			const int32_t lm = at_index(map, i)->get_landmass();
			Continent* whole = map->continent(lm);
			if (size < whole->tile_count - part_min) {
				at_index(map, i)->set_flags(rules_state, static_cast<int32_t>(Tile::features), chokepoint, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
				break;
			}
		}
	}
	crt::operator_delete(static_cast<void*>(visited));
	crt::operator_delete(static_cast<void*>(queue));
}

// Slot 0x74. The arrays per landmass and per tile that the regions use are
// the map's own, made here and freed after the climate's step; the seed is
// stored after the reset, which clears it.
void civ3::Map::generate(civ3::GameState& rules_state, int32_t seed, bool several_people, int32_t seafaring) {
	Map* map = this;
	map->reset_terrain(rules_state, static_cast<uint32_t>(Tile::ocean), 0);
	map->seed = seed;
	map->finalize_settings();
	map->progress();
	map->make_land(rules_state);
	if (map->world.final_landmass == civ3::WorldCharacteristics::continents) map->separate_continents(rules_state);
	map->progress();
	map->make_coasts(rules_state);
	map->progress();
	map->make_hills(rules_state);
	map->progress();
	if (map->continent_count() != 0) {
		const uint32_t words = static_cast<uint32_t>(map->continent_count()) << 1;
		map->landmass_regions = static_cast<uint16_t*>(crt::operator_new(words));
		const uint32_t bytes = static_cast<uint32_t>(map->continent_count()) << 1;
		for (uint32_t k = 0; k < bytes; ++k) (reinterpret_cast<uint8_t*>(map->landmass_regions))[k] = 0;
	}
	if (map->tile_count != 0) {
		const uint32_t bytes = static_cast<uint32_t>(map->tile_count) << 1;
		map->tile_regions = static_cast<uint16_t*>(crt::operator_new(bytes));
		for (uint32_t k = 0; k < bytes; ++k) (reinterpret_cast<uint8_t*>(map->tile_regions))[k] = 0xff;
	}
	map->progress();
	map->make_regions();
	map->progress();
	map->make_climate(rules_state);
	map->progress();
	crt::operator_delete(static_cast<void*>(map->landmass_regions));
	map->landmass_regions = nullptr;
	crt::operator_delete(static_cast<void*>(map->tile_regions));
	map->tile_regions = nullptr;
	map->progress();
	map->make_lakes(rules_state);
	map->progress();
	map->make_rivers(rules_state);
	map->progress();
	// Deserts with a river become flood plains.
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		if (!static_cast<uint8_t>(map->tile_unchecked(i)->has_river()))
			continue;
		if (static_cast<uint32_t>(map->tile_unchecked(i)->terrain_type()) != Tile::desert)
			continue;
		map->tile_unchecked(i)->set_terrain_at(rules_state, Tile::flood_plain, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
	}
	map->progress();
	map->fix_terrain(rules_state);
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i)
		map->tile_unchecked(i)->clear_flags(rules_state, static_cast<int32_t>(Tile::features), kept, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
	map->progress();
	map->place_resources(rules_state, 1);
	map->progress();
	map->place_huts(rules_state, 1);
	map->progress();
	map->add_bonus_grassland(rules_state, 1);
	map->progress();
	map->place_start_locations(rules_state, true, 0, several_people ? -1 : 1, !several_people, seafaring);
	map->progress();
}

// The busy cursor, and the progress dialog of its steps started where no
// busy cursor was up, as the scenario's map (map::set_up_scenario) has them.
// A game of several people is a multiplayer game or a hotseat one.
void civ3::Map::generate_world(civ3::GameState& rules_state, int32_t seed, int32_t seafaring) {
	Map* map = this;
	const platform::input::SystemCursor saved = platform::input::cursor();
	platform::input::set_cursor(idc_wait);
	const bool started = !civ3::game::the_interface().busy();
	if (started) civ3::game::the_interface().progress_begin(generation_steps);
	const bool several_people = static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0 || rules_state.game.is_offline_mp != 0;
	if (seed == 0) seed = static_cast<int32_t>(platform::timer::milliseconds());
	map->generate(rules_state, seed, several_people, seafaring);
	map->mark_chokepoints(rules_state);
	map->progress();
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		const Place p = map->tile_coords(static_cast<uint32_t>(i), "map_generate_world");
		map->refresh_tile(rules_state, static_cast<int32_t>(static_cast<uint32_t>(p.x) & 0xffff), static_cast<int32_t>(static_cast<uint32_t>(p.y) & 0xffff));
	}
	map->progress();
	civ3::game::the_interface().redraw_screen();
	const uint32_t landmasses = map->continent_count();
	rules_state.game.resize_continents(static_cast<int32_t>(landmasses));
	map->progress();
	if (started) civ3::game::the_interface().end_busy();
	platform::input::set_cursor(saved);
}


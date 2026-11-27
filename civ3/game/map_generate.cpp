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

#include "civ3/engine/native/form.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/controls.h"
#include "civ3/guest/frame.h"
#include "platform/timer.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/continents.h"
#include "civ3/game/map_sight.h"
#include "civ3/ui/main_screen.h"
#include "platform/input.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/game.h"
#include "civ3/game/map_generation.h"
#include "civ3/game/map_placement.h"
#include "civ3/game/new_game.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Field;
using civ3::Map;
using civ3::Tile;
using civ3::gaddr;
namespace map = civ3::map;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }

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
Place place_of(const Map& map, uint32_t index, const char* fn) {
	const int32_t half = map.width() >> 1;
	if (half == 0) civ3::divide_error(fn);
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
// 0x0067055c has them.
constexpr int32_t edge_dx[] = {1, 1, -1, -1}, edge_dy[] = {-1, 1, 1, -1};

Tile at_xy(const Map& map, int32_t x, int32_t y) {
	return map::tile_xy(map, x, y);
}
Tile at_index(const Map& map, uint32_t index) {
	return map::tile_unchecked(map, static_cast<int32_t>(index));
}
int16_t landmass_of(const Tile& t) {
	return static_cast<int16_t>(t.get_landmass());
}
bool is_water(const Tile& t) {
	return static_cast<uint8_t>(t.is_water()) != 0;
}
void progress(const Map& map) { map.progress(); }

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
// The offsets are locals at the original's places.
void mark_chokepoints(Map map) {
	civ3::storage_t<int32_t> dx_at_storage{};
	civ3::Local<int32_t> dx_at = civ3::local_view<int32_t>(dx_at_storage);
	civ3::storage_t<int32_t> dy_at_storage{};
	civ3::Local<int32_t> dy_at = civ3::local_view<int32_t>(dy_at_storage);
	const auto visited = crt::operator_new(u32(map.tile_count())).as<uint8_t>();
	const auto queue = crt::operator_new(u32(map.tile_count()) << 1).as<uint16_t>();
	const auto seen = elements(visited);
	const auto queued = elements(queue);
	const auto offset = [&](int32_t n) {
		map::neighbor_offset(n, dx_at.ptr(), dy_at.ptr());
		return Place{dx_at.get(), dy_at.get()};
	};
	for (uint32_t i = 0; i < map.tile_count(); ++i) {
		const Place p = place_of(map, i, "map_mark_chokepoints");
		const int32_t landmass = landmass_of(at_index(map, i));
		const int32_t x = static_cast<int32_t>(u32(p.x) & 0xffff), y = static_cast<int32_t>(u32(p.y) & 0xffff);
		// The edges whose tile is off the map or of another landmass, the
		// places compared by their low words.
		bool apart[4];
		int32_t edges = 0;
		for (int k = 0; k < 4; ++k) {
			const Place n = wrapped(map, x, y, edge_dx[k], edge_dy[k]);
			const int32_t nx = static_cast<int32_t>(u32(n.x) & 0xffff), ny = static_cast<int32_t>(u32(n.y) & 0xffff);
			apart[k] = !(nx < map.width() && ny < map.height() &&
			             landmass_of(at_xy(map, nx, ny)) == landmass);
			if (apart[k]) ++edges;
		}
		if (edges < 2) continue;
		// Two such edges meet at a corner: east, south, west and north.
		const auto corner_apart = [&](int32_t cx, int32_t cy) {
			return !on_map(map, cx, cy) || landmass_of(at_xy(map, cx, cy)) != landmass;
		};
		if (apart[0] && apart[1] && corner_apart(x + 2, y)) --edges;
		if (apart[1] && apart[2] && corner_apart(x, y + 2)) --edges;
		if (apart[2] && apart[3] && corner_apart(x - 2, y)) --edges;
		if (apart[3] && apart[0] && corner_apart(x, y - 2)) --edges;
		if (edges < 2) continue;
		for (uint32_t k = 0; k < map.tile_count(); ++k) seen[k] = 0;
		seen[i] = 1;
		for (int32_t n = 1; n < 9; ++n) {
			const Place d = offset(n);
			const Place start = wrapped(map, x, y, d.x, d.y);
			if (!on_map(map, start.x, start.y)) continue;
			const Tile t = at_xy(map, start.x, start.y);
			const uint16_t own = static_cast<uint16_t>(landmass_of(at_index(map, i)));
			if (static_cast<uint16_t>(landmass_of(t)) != own) continue;
			const bool water = is_water(at_index(map, i));
			// A walk, breadth first, through a queue of tile indices from
			// the neighbour, which it takes whether it is visited or not.
			const uint32_t first = index_of(map, start.x, start.y);
			queued[0] = static_cast<uint16_t>(first);
			seen[first] = 1;
			int32_t head = 0, tail = 1, size = 1;
			const auto take = [&](int32_t qx, int32_t qy, bool want_water) {
				if (!on_map(map, qx, qy)) return;
				if (is_water(at_xy(map, qx, qy)) != want_water) return;
				const uint32_t at = index_of(map, qx, qy);
				if (seen[at].get()) return;
				queued[u32(tail)] = static_cast<uint16_t>(at);
				seen[at] = 1;
				++size;
				++tail;
			};
			do {
				const Place q = place_of(map, queued[u32(head)].get(), "map_mark_chokepoints");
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
			const int32_t lm = landmass_of(at_index(map, i));
			const Continent whole = map.continent(lm);
			if (size < minus(whole.tile_count(), part_min)) {
				at_index(map, i).set_flags(static_cast<int32_t>(Tile::features), chokepoint, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
				break;
			}
		}
	}
	crt::operator_delete(visited.as<void>());
	crt::operator_delete(queue.as<void>());
}

// Slot 0x74. The arrays per landmass and per tile that the regions use are
// the map's own, made here and freed after the climate's step; the seed is
// stored after the reset, which clears it.
void generate(Map map, int32_t seed, bool several_people, int32_t seafaring) {
	map.reset_terrain(u32(Tile::ocean), 0);
	map.seed() = seed;
	finalize_settings(map);
	progress(map);
	make_land(map);
	if (map.world().final_landmass() == civ3::WorldCharacteristics::continents) separate_continents(map);
	progress(map);
	make_coasts(map);
	progress(map);
	make_hills(map);
	progress(map);
	if (map.continent_count() != 0) {
		const uint32_t words = u32(map.continent_count()) << 1;
		map.landmass_regions().set(crt::operator_new(words).as<uint16_t>());
		const uint32_t bytes = u32(map.continent_count()) << 1;
		for (uint32_t k = 0; k < bytes; ++k) civ3::elements(map.landmass_regions().get().as<uint8_t>())[k] = 0;
	}
	if (map.tile_count() != 0) {
		const uint32_t bytes = u32(map.tile_count()) << 1;
		map.tile_regions().set(crt::operator_new(bytes).as<uint16_t>());
		for (uint32_t k = 0; k < bytes; ++k) civ3::elements(map.tile_regions().get().as<uint8_t>())[k] = 0xff;
	}
	progress(map);
	make_regions(map);
	progress(map);
	make_climate(map);
	progress(map);
	crt::operator_delete(gaddr<void>(map.landmass_regions().get()));
	map.landmass_regions() = nullptr;
	crt::operator_delete(gaddr<void>(map.tile_regions().get()));
	map.tile_regions() = nullptr;
	progress(map);
	make_lakes(map);
	progress(map);
	make_rivers(map);
	progress(map);
	// Deserts with a river become flood plains.
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		if (!static_cast<uint8_t>(tile_unchecked(map, i).has_river()))
			continue;
		if (static_cast<uint32_t>(tile_unchecked(map, i).terrain_type()) != Tile::desert)
			continue;
		tile_unchecked(map, i).set_terrain_at(Tile::flood_plain, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
	}
	progress(map);
	map.fix_terrain();
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i)
		tile_unchecked(map, i).clear_flags(static_cast<int32_t>(Tile::features), kept, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
	progress(map);
	place_resources(map, 1);
	progress(map);
	place_huts(map, 1);
	progress(map);
	add_bonus_grassland(map, 1);
	progress(map);
	place_start_locations(map, true, 0, several_people ? -1 : 1, !several_people, seafaring);
	progress(map);
}

// The busy cursor, and the progress dialog of its steps started where no
// busy cursor was up, as the scenario's map (map::set_up_scenario) has them.
// A game of several people is a multiplayer game or a hotseat one.
void generate_world(Map map, int32_t seed, int32_t seafaring) {
	const uint32_t saved = platform::input::cursor();
	platform::input::set_cursor(platform::input::load_cursor(0, idc_wait));
	const bool started = civ3::the_main_screen().cursor_busy_flag() == 0;
	if (started) civ3::ui::message_log_begin_progress(civ3::the_main_gui(), generation_steps, 1, civ3::DrawingFont::none());
	const bool several_people = static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0 || the_game().is_offline_mp() != 0;
	if (seed == 0) seed = static_cast<int32_t>(platform::timer::milliseconds());
	generate(map, seed, several_people, seafaring);
	mark_chokepoints(map);
	progress(map);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Place p = place_of(map, u32(i), "map_generate_world");
		civ3::map::refresh_tile(map, static_cast<int32_t>(u32(p.x) & 0xffff), static_cast<int32_t>(u32(p.y) & 0xffff));
	}
	progress(map);
	civ3::ui::request_redraw();
	const uint32_t landmasses = map.continent_count();
	civ3::game::resize_continents(civ3::the_game(), static_cast<int32_t>(landmasses));
	progress(map);
	if (started) {
		Field<uint8_t> busy = civ3::the_main_screen().cursor_busy_flag();
		if (busy || civ3::engine::window_shown(civ3::cast<civ3::Window>(civ3::the_main_screen().cursor_object())) != 0) {
			platform::input::set_cursor(civ3::the_main_screen().cursor_handle());
			busy = 0;
		}
		civ3::engine::form_reset(civ3::cast<civ3::Form>(civ3::the_main_screen().cursor_object()));
	}
	platform::input::set_cursor(saved);
}

} // namespace civ3::map


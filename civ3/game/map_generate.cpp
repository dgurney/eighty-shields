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
using rc::Cpu;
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
// 0x0067055c has them.
constexpr int32_t edge_dx[] = {1, 1, -1, -1}, edge_dy[] = {-1, 1, 1, -1};

Tile at_xy(Cpu& c, uint32_t depth, const Map& map, int32_t x, int32_t y) {
	return civ3::direct_at<map::tile_xy>(c, depth, map, x, y);
}
Tile at_index(Cpu& c, uint32_t depth, const Map& map, uint32_t index) {
	return civ3::direct_at<map::tile_unchecked>(c, depth, map, static_cast<int32_t>(index));
}
int16_t landmass_of(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<int16_t>(t.get_landmass_at(c, depth));
}
bool is_water(Cpu& c, uint32_t depth, const Tile& t) {
	return static_cast<uint8_t>(t.is_water_at(c, depth)) != 0;
}
void progress(Cpu& c, uint32_t depth, const Map& map) { map.progress_at(c, depth); }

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
void mark_chokepoints(Cpu& c, Map map) {
	constexpr uint32_t depth = 0x54;
	civ3::storage_t<int32_t> dx_at_storage{};
	civ3::Local<int32_t> dx_at = civ3::local_view<int32_t>(dx_at_storage);
	civ3::storage_t<int32_t> dy_at_storage{};
	civ3::Local<int32_t> dy_at = civ3::local_view<int32_t>(dy_at_storage);
	const auto visited = direct_at<crt::operator_new>(c, depth, u32(map.tile_count())).as<uint8_t>();
	const auto queue = direct_at<crt::operator_new>(c, depth, u32(map.tile_count()) << 1).as<uint16_t>();
	const auto seen = elements(c, visited);
	const auto queued = elements(c, queue);
	const auto offset = [&](int32_t n) {
		direct_at<map::neighbor_offset>(c, depth, n, dx_at.ptr(), dy_at.ptr());
		return Place{dx_at.get(), dy_at.get()};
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
		for (uint32_t k = 0; k < map.tile_count(); ++k) seen[k] = 0;
		seen[i] = 1;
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
			queued[0] = static_cast<uint16_t>(first);
			seen[first] = 1;
			int32_t head = 0, tail = 1, size = 1;
			const auto take = [&](int32_t qx, int32_t qy, bool want_water) {
				if (!on_map(map, qx, qy)) return;
				if (is_water(c, depth, at_xy(c, depth, map, qx, qy)) != want_water) return;
				const uint32_t at = index_of(map, qx, qy);
				if (seen[at].get()) return;
				queued[u32(tail)] = static_cast<uint16_t>(at);
				seen[at] = 1;
				++size;
				++tail;
			};
			do {
				const Place q = place_of(c, map, queued[u32(head)].get(), "map_mark_chokepoints");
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
			const Continent whole = map.continent_at(c, depth, lm);
			if (size < minus(whole.tile_count(), part_min)) {
				at_index(c, depth, map, i).set_flags_at(c, depth, static_cast<int32_t>(Tile::features), chokepoint, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
				break;
			}
		}
	}
	direct_at<crt::operator_delete>(c, depth, visited.as<void>());
	direct_at<crt::operator_delete>(c, depth, queue.as<void>());
}

// Slot 0x74. The arrays per landmass and per tile that the regions use are
// the map's own, made here and freed after the climate's step; the seed is
// stored after the reset, which clears it.
void generate(Cpu& c, Map map, int32_t seed, bool several_people, int32_t seafaring) {
	constexpr uint32_t depth = 8;
	map.reset_terrain_at(c, depth, u32(Tile::ocean), 0);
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
	if (map.continent_count_at(c, depth) != 0) {
		const uint32_t words = u32(map.continent_count_at(c, depth)) << 1;
		map.landmass_regions().set(direct_at<crt::operator_new>(c, depth, words).as<uint16_t>());
		const uint32_t bytes = u32(map.continent_count_at(c, depth)) << 1;
		for (uint32_t k = 0; k < bytes; ++k) civ3::elements(c, map.landmass_regions().get().as<uint8_t>())[k] = 0;
	}
	if (map.tile_count() != 0) {
		const uint32_t bytes = u32(map.tile_count()) << 1;
		map.tile_regions().set(direct_at<crt::operator_new>(c, depth, bytes).as<uint16_t>());
		for (uint32_t k = 0; k < bytes; ++k) civ3::elements(c, map.tile_regions().get().as<uint8_t>())[k] = 0xff;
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
		if (!static_cast<uint8_t>(direct_at<tile_unchecked>(c, depth, map, i).has_river_at(c, depth)))
			continue;
		if (static_cast<uint32_t>(direct_at<tile_unchecked>(c, depth, map, i).terrain_type_at(c, depth)) != Tile::desert)
			continue;
		direct_at<tile_unchecked>(c, depth, map, i).set_terrain_at_at(c, depth, Tile::flood_plain, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
	}
	progress(c, depth, map);
	map.fix_terrain_at(c, depth);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i)
		direct_at<tile_unchecked>(c, depth, map, i).clear_flags_at(c, depth, static_cast<int32_t>(Tile::features), kept, static_cast<int32_t>(0xffffffff), static_cast<int32_t>(0xffffffff));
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
	const uint32_t saved = civ3::platform_at<platform::input::cursor>(c, depth);
	civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::platform_at<platform::input::load_cursor>(c, depth, 0, idc_wait));
	const bool started = civ3::the_main_screen(c).cursor_busy_flag() == 0;
	if (started) civ3::direct_at<civ3::ui::message_log_begin_progress>(c, depth,
		civ3::the_main_gui(c), generation_steps, 1, civ3::DrawingFont::none(c));
	const bool several_people = static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0 || the_game(c).is_offline_mp() != 0;
	if (seed == 0) seed = static_cast<int32_t>(civ3::platform_at<platform::timer::milliseconds>(c, depth));
	direct_at<generate>(c, depth, map, seed, several_people, seafaring);
	direct_at<mark_chokepoints>(c, depth, map);
	progress(c, depth, map);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Place p = place_of(c, map, u32(i), "map_generate_world");
		civ3::direct_at<civ3::map::refresh_tile>(c, depth, map,
			static_cast<int32_t>(u32(p.x) & 0xffff), static_cast<int32_t>(u32(p.y) & 0xffff));
	}
	progress(c, depth, map);
	civ3::direct_at<civ3::ui::request_redraw>(c, depth);
	const uint32_t landmasses = map.continent_count_at(c, depth);
	civ3::direct_at<civ3::game::resize_continents>(c, depth, civ3::the_game(c),
		static_cast<int32_t>(landmasses));
	progress(c, depth, map);
	if (started) {
		Field<uint8_t> busy = civ3::the_main_screen(c).cursor_busy_flag();
		if (busy || civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::cast<civ3::Window>(c, civ3::the_main_screen(c).cursor_object())) != 0) {
			civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::the_main_screen(c).cursor_handle());
			busy = 0;
		}
		civ3::direct_at<civ3::engine::form_reset>(c, depth, civ3::cast<civ3::Form>(c, civ3::the_main_screen(c).cursor_object()));
	}
	civ3::platform_at<platform::input::set_cursor>(c, depth, saved);
}

} // namespace civ3::map

CIV3_ADAPTER(map_mark_chokepoints, civ3::map::mark_chokepoints);
CIV3_ADAPTER(map_generate, civ3::map::generate);
CIV3_ADAPTER(map_generate_world, civ3::map::generate_world);

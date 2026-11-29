// The removals of the colonies, airbases, radar towers and outposts, an
// airbase's change of owner and the makers of the last three
// (civ3/include/civ3/game/tile.h).
//
// The original reads the owners' counts through the players_ globals,
// indexed by the owner, where it removes a building, and through the
// player's address where it makes one, and the owner's sight through its
// address; the hand-written code does the same, as the tester keeps the two
// apart.
// neighbor_offset's offsets stay where the original's frame has them, and
// the calls are below them.

#include "civ3/game/interface.h"
#include "civ3/engine/dataio.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/map_life.h"
#include "civ3/game/source_literals.h"
#include "civ3/guest/view.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/guest/override.h"
#include "civ3/game/state.h"

namespace {

using civ3::Field;
using civ3::gaddr;
using civ3::IdList;
using civ3::Map;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Tile;
// The tile's overlay bits of the roads, the airfield, the radar tower and
// the outpost (Tile::overlays).
constexpr uint32_t road_bit = 1, railroad_bit = 2, airfield_bit = 0x20000000, radar_bit = 0x40000000,
                   outpost_bit = 0x80000000;
// The worker jobs (TFRM) of the road and the railroad.
constexpr uint32_t road_job = 3, railroad_job = 4;
// The tiles around a building whose sight it gives: the 9 around a colony
// or an airfield, the 25 around a radar tower; an outpost's by its terrain.
constexpr int32_t colony_tiles = 9, radar_tiles = 25;
// The terrains (Tile::terrain_type_slot) that widen an outpost's sight: the
// hills a ring, the mountains and the volcanoes two.
constexpr int32_t hills = 5, mountains = 6, volcano = 0xa;

// The neighbour k of (x, y), by the offsets at dx and dy, wrapped.
std::pair<int32_t, int32_t> neighbour(civ3::Local<int32_t> dx, civ3::Local<int32_t> dy, int32_t k, int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	civ3::map::neighbor_offset(k, dx.ptr(), dy.ptr());
	return {civ3::map::wrap_x(map, dx.get() + x),
	        civ3::map::wrap_y(map, dy.get() + y)};
}

// The owner's sight of a tile taken away where none of its buildings sees it.
void unsee(const Player& p, int32_t x, int32_t y) {
	if (!civ3::players::building_sees_tile(p, x, y, false))
		civ3::players::unsee_by_buildings(p, x, y);
}

// The building's slot of its list freed: its object handed to the deferred
// deletion and the slot put first on the free list.
void free_slot(const IdList& list, int32_t id) {
	if (!list.slots().get() || id < 0 || id > list.last() || !list.slots()[id].item()) return;
	civ3::id_list::deferred_delete(list.slots()[id].item());
	list.slots()[id].item() = nullptr;
	list.slots()[id].next_free() = list.free_head();
	list.free_head() = id;
	list.free_count() += 1;
}

void clear_overlay(const Tile& t, uint32_t bit, int32_t x, int32_t y) {
	t.clear_flags(0, bit, x, y);
}

// What the airbase's removal shares with its transfer to player 0.
void airbase_gone(civ3::Local<int32_t> dx, civ3::Local<int32_t> dy, const MapBuilding& b, bool recompute) {
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	civ3::map::tile_at(x, y).set_building(-1);
	civ3::player(owner).airbase_count() -= 1;
	civ3::the_game().airbase_count() -= 1;
	free_slot(civ3::the_airbase_list(), id);
	clear_overlay(civ3::map::tile_at(x, y), airfield_bit, x, y);
	if (recompute) civ3::trade_net::recompute_resources(civ3::the_trade_net(), false);
	const Map map = civ3::the_map();
	for (int32_t k = 0; k < colony_tiles; ++k) {
		const auto [nx, ny] = neighbour(dx, dy, k, x, y);
		if (civ3::map::in_bounds(map, nx, ny)) unsee(civ3::player(owner), nx, ny);
	}
	civ3::game::the_interface().redraw_map();
}

// The makers' new object in its list (id_list::insert), constructed by
// `construct`.
template <auto construct>
MapBuilding insert(const IdList& list, int32_t& id) {
	return list.at_address<MapBuilding>(civ3::id_list::insert(list, id, [&]() -> gaddr<void> {
		const MapBuilding mem(civ3::crt::operator_new(sizeof(civ3::MapBuildingLayout)).as<MapBuilding>());
		return mem ? construct(mem).ptr() : nullptr;
	}));
}

// The tile's building id of the new one.
void set_building(int32_t x, int32_t y, int32_t id) {
	const Map map = civ3::the_map();
	const auto index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
	civ3::map::tile(map, index).set_building(static_cast<uint32_t>(id));
}
Tile tile_for_building(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	const auto index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::map::tile(map, index);
}

// The makers' frames: their calls are 0x1c below the entry esp.
} // namespace

namespace civ3::buildings {

MapBuilding add_airbase(Player p, int32_t x, int32_t y, int32_t id, bool recompute) {
	if (tile_for_building(x, y).has_airfield(0)) return MapBuilding::none();
	const MapBuilding obj = insert<game::airfield_construct>(civ3::the_airbase_list(), id);
	if (!obj) return MapBuilding::none();
	p.airbase_count() += 1;
	the_game().airbase_count() += 1;
	set_building(x, y, id);
	place_airbase(obj, id, x, y, p.id(), recompute);
	return obj;
}

void add_radar_tower(Player p, int32_t x, int32_t y, int32_t id) {
	if (tile_for_building(x, y).has_radar(0)) return;
	const MapBuilding obj = insert<game::radar_tower_construct>(the_radar_tower_list(), id);
	if (!obj) return;
	p.radar_tower_count() += 1;
	the_game().radar_tower_count() += 1;
	set_building(x, y, id);
	civ3::buildings::place_radar_tower(obj, id, x, y, p.id());
}

void add_outpost(Player p, int32_t x, int32_t y, int32_t id) {
	if (tile_for_building(x, y).has_outpost(0)) return;
	const MapBuilding obj = insert<game::outpost_construct>(the_outpost_list(), id);
	if (!obj) return;
	p.outpost_count() += 1;
	the_game().outpost_count() += 1;
	set_building(x, y, id);
	civ3::buildings::place_outpost(obj, id, x, y, p.id());
}

// The colony's place in its list as the airbases' (insert, with the
// object in the `id` argument's slot), the counts of the owner and the game,
// the tile's building, and the colony placed (colony_place).
MapBuilding add_colony(Player p, int32_t x, int32_t y, int32_t id, bool recompute) {
	const Map map = the_map();
	const auto index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
	if (tile::has_colony(map::tile(map, index))) return MapBuilding::none();
	const MapBuilding obj = the_colony_list().at_address<MapBuilding>(id_list::insert(civ3::the_colony_list(), id, [&]() -> gaddr<void> {
		const MapBuilding mem(civ3::crt::operator_new(sizeof(civ3::MapBuildingLayout)).as<MapBuilding>());
		return mem ? civ3::game::colony_construct(mem).ptr() : nullptr;
	}));
	if (!obj) return MapBuilding::none();
	p.colony_count() += 1;
	the_game().colony_count() += 1;
	set_building(x, y, id);
	place_colony(obj, id, x, y, p.id(), recompute);
	return obj;
}

// The tile's look-ups are the original's inlined ones (the dummy tile off
// the map), by the place's words; the neighbours' offsets go to the `id`
// and `owner` arguments' slots.
void place_colony(MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute) {
	int32_t id_slot_storage = id;
	int32_t owner_slot_storage = owner;
	const Map map = the_map();
	b.id() = id;
	b.x_word() = x;
	b.y_word() = y;
	b.owner_word() = owner;
	const auto tile = [&](int16_t tx, int16_t ty) {
		const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(int32_t{ty}) + (static_cast<uint16_t>(tx) >> 1)) & 0xFFFF;
		if (!map.tiles().get() || index >= (map.tile_count() & 0xFFFF)) return dummy_tile();
		return *map.tiles()[index];
	};
	const auto sx = static_cast<int16_t>(x), sy = static_cast<int16_t>(y);
	tile(sx, sy).set_flags(0, road_bit | railroad_bit, sx, sy);
	const int16_t bx = b.x(), by = b.y();
	tile(bx, by).clear_flags(0, airfield_bit | radar_bit | outpost_bit, bx, by);
	if (recompute) civ3::trade_net::recompute_resources(civ3::the_trade_net(), false);
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(id_slot_storage).ptr(), dy = civ3::local_view<int32_t>(owner_slot_storage).ptr();
	for (int32_t k = 0; k < colony_tiles; ++k) {
		map::neighbor_offset(k, dx, dy);
		int32_t nx = civ3::deref(dx).get() + x;
		if (map.wrap_flags() & Map::wraps_x) nx = nx < 0 ? nx + map.width() : nx >= map.width() ? nx - map.width() : nx;
		int32_t ny = civ3::deref(dy).get() + y;
		if (map.wrap_flags() & Map::wraps_y) ny = ny < 0 ? ny + map.height() : ny >= map.height() ? ny - map.height() : ny;
		if (civ3::map::in_bounds(map, nx, ny)) players::see_by_buildings(civ3::player(owner), nx, ny);
	}
}

namespace {

// What the airbase's, radar tower's and outpost's placement share: the
// building's place and owner written as dwords, the tile at its place by
// the original's inlined look-up (the dummy tile off the map), and the
// owner's sight of each of the first `tiles` around it, the neighbours'
// offsets at `dx` and `dy` and the calls `depth` below.
void write_place(const MapBuilding& b, int32_t id, int32_t x, int32_t y, int32_t owner) {
	b.id() = id;
	b.x_word() = x;
	b.y_word() = y;
	b.owner_word() = owner;
}
Tile inline_tile(int32_t x, int32_t y) {
	const Map map = the_map();
	const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	if (!map.tiles().get() || index >= (map.tile_count() & 0xFFFF)) return dummy_tile();
	return *map.tiles()[index];
}
template <class F>
void around(gaddr<int32_t> dx, gaddr<int32_t> dy, int32_t tiles, int32_t x, int32_t y, F f) {
	const Map map = the_map();
	for (int32_t k = 0; k < tiles; ++k) {
		map::neighbor_offset(k, dx, dy);
		int32_t nx = civ3::deref(dx).get() + x;
		if (map.wrap_flags() & Map::wraps_x) nx = nx < 0 ? nx + map.width() : nx >= map.width() ? nx - map.width() : nx;
		int32_t ny = civ3::deref(dy).get() + y;
		if (map.wrap_flags() & Map::wraps_y) ny = ny < 0 ? ny + map.height() : ny >= map.height() ? ny - map.height() : ny;
		if (civ3::map::in_bounds(map, nx, ny)) f(nx, ny);
	}
}

} // namespace

// Its airlift of the turn none; the tile's airfield overlay; the trade
// network's resources recomputed where `recompute`; and the owner's sight
// of the 9 around it. The offsets go to the id and x arguments' slots.
void place_airbase(MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute) {
	int32_t id_slot_storage = id;
	int32_t x_slot_storage = x;
	write_place(b, id, x, y, owner);
	b.airlifted() = 0;
	inline_tile(x, y).set_flags(0, airfield_bit, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	if (recompute) trade_net::recompute_resources(civ3::the_trade_net(), false);
	const Player p = civ3::player(owner);
	around(civ3::local_view<int32_t>(id_slot_storage).ptr(), civ3::local_view<int32_t>(x_slot_storage).ptr(), colony_tiles, x, y, [&](int32_t nx, int32_t ny) { players::see_by_buildings(p, nx, ny); });
}

// The tile's outpost overlay, and the owner's sight of the tiles around it
// by its terrain: two rings on a mountain or a volcano, else one more on
// hills (each asked of the terrain again). The offsets go to the id
// argument's slot and the frame's top.
void place_outpost(MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner) {
	civ3::storage_t<int32_t> result_storage{};
	int32_t id_slot_storage = id;
	write_place(b, id, x, y, owner);
	const auto terrain = [&] { return static_cast<int32_t>(inline_tile(x, y).terrain_type()); };
	const int32_t t = terrain();
	const bool high = t == mountains || t == volcano;
	inline_tile(x, y).set_flags(0, outpost_bit, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	int32_t rings_x, rings_y;
	if (high) {
		rings_x = rings_y = 2;
	} else {
		rings_y = terrain() == hills;
		rings_x = terrain() == hills;
	}
	const Player p = civ3::player(owner);
	around(civ3::local_view<int32_t>(id_slot_storage).ptr(), civ3::local_view<int32_t>(result_storage).ptr(), (2 * rings_x + 3) * (2 * rings_y + 3), x, y, [&](int32_t nx, int32_t ny) { players::see_by_buildings(p, nx, ny); });
}

// The tile's radar overlay, and the owner's radar cover and sight of the 25
// around it. The offsets go to the owner argument's slot and the frame's
// top.
void place_radar_tower(MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner) {
	civ3::storage_t<int32_t> result_storage{};
	int32_t owner_slot_storage = owner;
	write_place(b, id, x, y, owner);
	inline_tile(x, y).set_flags(0, radar_bit, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	const Player p = civ3::player(owner);
	around(civ3::local_view<int32_t>(owner_slot_storage).ptr(), civ3::local_view<int32_t>(result_storage).ptr(), radar_tiles, x, y, [&](int32_t nx, int32_t ny) {
		players::set_radar_cover(p, nx, ny);
		players::see_by_buildings(p, nx, ny);
	});
}

// The victory location's place: its id, its place as dwords, and -1 after.
void place_victory_location(MapBuilding b, int32_t id, int32_t x, int32_t y) {
	write_place(b, id, x, y, -1);
}

// The offsets are the frame's top locals.
void remove_colony(MapBuilding b, bool recompute) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	civ3::map::tile_at(x, y).set_building(-1);
	civ3::player(owner).colony_count() -= 1;
	the_game().colony_count() -= 1;
	free_slot(civ3::the_colony_list(), id);
	const Player p = civ3::player(owner);
	const auto jobs = civ3::the_scenario().worker_jobs();
	if (!players::has_tech(p, jobs[road_job].required_tech()))
		clear_overlay(civ3::map::tile_at(x, y), road_bit, x, y);
	if (!players::has_tech(p, jobs[railroad_job].required_tech()))
		clear_overlay(civ3::map::tile_at(x, y), railroad_bit, x, y);
	if (recompute) civ3::trade_net::recompute_resources(civ3::the_trade_net(), false);
	const Map map = the_map();
	for (int32_t k = 0; k < colony_tiles; ++k) {
		const auto [nx, ny] = neighbour(dx, dy, k, x, y);
		if (civ3::map::in_bounds(map, nx, ny)) unsee(p, nx, ny);
	}
	civ3::game::the_interface().redraw_map();
}

// The offsets are locals near the top of the frame, at the original's
// places.
void remove_airbase(MapBuilding b, bool recompute) {
	civ3::storage_t<int32_t> result_storage{};
	civ3::storage_t<int32_t> result_value{};

	airbase_gone(civ3::local_view<int32_t>(result_storage), civ3::local_view<int32_t>(result_value), b, recompute);
}

// The offsets are locals of the frame; the loop's count, the player's
// argument slot, which nothing reads after it. The calls are below a frame
// 4 bytes shorter than the original's.
void transfer_airbase(MapBuilding b, int32_t player) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	if (player == 0) {
		// Called before the frame saves its registers.
		civ3::buildings::remove_airbase(b, true);
		return;
	}
	const int32_t old = b.owner(), x = b.x(), y = b.y();
	civ3::player(old).airbase_count() -= 1;
	civ3::player(player).airbase_count() += 1;
	// The owner's byte written as a dword.
	b.owner_word() = static_cast<uint8_t>(player);
	civ3::trade_net::recompute_resources(civ3::the_trade_net(), false);
	const Map map = the_map();
	for (int32_t k = 0; k < colony_tiles; ++k) {
		map::neighbor_offset(k, dx.ptr(), dy.ptr());
		const int32_t nx = map::wrap_x(map, dx.get() + x);
		const int32_t ny = map::wrap_y(map, dy.get() + y);
		if (!civ3::map::in_bounds(map, nx, ny)) continue;
		players::see_by_buildings(civ3::player(player), nx, ny);
		unsee(civ3::player(old), nx, ny);
	}
}

// The offsets are the frame's locals at 0x24 below the entry esp.
void remove_radar_tower(MapBuilding b) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	civ3::map::tile_at(x, y).set_building(-1);
	civ3::player(owner).radar_tower_count() -= 1;
	the_game().radar_tower_count() -= 1;
	free_slot(the_radar_tower_list(), id);
	clear_overlay(civ3::map::tile_at(x, y), radar_bit, x, y);
	const Map map = the_map();
	const Player p = civ3::player(owner);
	for (int32_t k = 0; k < radar_tiles; ++k) {
		const auto [tx, ty] = neighbour(dx, dy, k, x, y);
		if (!civ3::map::in_bounds(map, tx, ty)) continue;
		// Another radar tower of the owner's within 2 of the tile keeps its
		// cover; the tower's own row and column count for none.
		bool covered = false;
		for (int32_t n = 1; n < radar_tiles; ++n) {
			const auto [nx, ny] = neighbour(dx, dy, n, tx, ty);
			if (!civ3::map::in_bounds(map, nx, ny) || nx == x || ny == y) continue;
			const Tile t = civ3::map::tile_at(nx, ny);
			if (static_cast<uint8_t>(t.has_radar(0)) &&
			    static_cast<int32_t>(civ3::map::tile_at(nx, ny).building_owner()) == owner)
				covered = true;
		}
		if (!covered) players::clear_radar_cover(p, tx, ty);
		unsee(p, tx, ty);
	}
	civ3::game::the_interface().redraw_map();
}

// The offsets are the frame's locals at 0xc below the entry esp; the calls
// are below a frame 4 bytes shorter than the original's.
void remove_outpost(MapBuilding b) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	civ3::map::tile_at(x, y).set_building(-1);
	civ3::player(owner).outpost_count() -= 1;
	the_game().outpost_count() -= 1;
	free_slot(the_outpost_list(), id);
	clear_overlay(civ3::map::tile_at(x, y), outpost_bit, x, y);
	const auto terrain = [&] {
		return static_cast<int32_t>(civ3::map::tile_at(x, y).terrain_type());
	};
	int32_t rings_x, rings_y;
	const int32_t t = terrain();
	if (t == mountains || t == volcano) {
		rings_x = rings_y = 2;
	} else {
		rings_y = terrain() == hills;
		rings_x = terrain() == hills;
	}
	const int32_t tiles = (2 * rings_x + 3) * (2 * rings_y + 3);
	const Map map = the_map();
	const Player p = civ3::player(owner);
	for (int32_t k = 0; k < tiles; ++k) {
		const auto [nx, ny] = neighbour(dx, dy, k, x, y);
		if (civ3::map::in_bounds(map, nx, ny)) unsee(p, nx, ny);
	}
	civ3::game::the_interface().redraw_map();
}

} // namespace civ3::buildings

namespace civ3::map {

namespace {

// The building of the tile at (x, y) in a list, where the tile has its
// overlay.
MapBuilding building_at(int32_t x, int32_t y, IdList list) {
	const auto id = static_cast<int16_t>(civ3::map::tile_at(x, y).get_building());
	return {list.object(id).as<MapBuilding>()};
}

} // namespace

// A victory location's object made at `id` (or for -1 the list's first
// free slot or a new one; none where `id` names one already), constructed
// (for an id, by the constructor inlined), counted, its id given to the
// tile, and placed. The list's calls are 0x1c below the entry esp.
MapBuilding add_victory_location(Map, int32_t x, int32_t y, int32_t id) {
	const IdList list = the_victory_location_list();
	const bool given = id >= 0;
	const MapBuilding obj = list.at_address<MapBuilding>(id_list::insert(list, id, [&]() -> gaddr<void> {
		const MapBuilding mem(civ3::crt::operator_new(sizeof(civ3::MapBuildingLayout)).as<MapBuilding>());
		if (!mem) return nullptr;
		const MapBuilding building = mem;
		if (!given) return game::victory_location_construct(building).ptr();
		const DataIO io = building.io();
		engine::dataio_construct(io);
		building.item_vtable() = CIV3_VTABLE(list_item_vtable);
		io.vtable() = CIV3_VTABLE(victory_location_vtable);
		building.item_vtable() = CIV3_VTABLE(victory_location_item_vtable);
		building.owner_word() = -1;
		io.fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_vloc.get()), true);
		io.set_block(mem, map_building_block);
		return mem.ptr();
	}));
	if (!obj) return MapBuilding::none();
	the_game().victory_location_count() += 1;
	const Map map = the_map();
	const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	tile(map, static_cast<int32_t>(index)).set_victory_location(static_cast<uint32_t>(id));
	civ3::buildings::place_victory_location(obj, id, x, y);
	return obj;
}

void remove_radar_tower(Map, int32_t x, int32_t y) {
	if (!civ3::map::tile_at(x, y).has_radar(0)) return;
	if (const MapBuilding b = building_at(x, y, the_radar_tower_list()))
		civ3::buildings::remove_radar_tower(b);
}

void remove_outpost(Map, int32_t x, int32_t y) {
	if (!civ3::map::tile_at(x, y).has_outpost(0)) return;
	if (const MapBuilding b = building_at(x, y, the_outpost_list()))
		civ3::buildings::remove_outpost(b);
}

} // namespace civ3::map

// An airbase's airlift of the turn cleared, at its owner's turn
// (civ3/game/player_government.cpp).
void civ3::buildings::reset_airlift(MapBuilding building) {
	building.airlifted() = 0;
}

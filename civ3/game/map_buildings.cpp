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

#include "civ3/ui/animator.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/native/map_object_constructs.h"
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

namespace {

using civ3::Field;
using civ3::gaddr;
using civ3::IdList;
using civ3::Map;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Tile;
using rc::Cpu;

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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
Tile tile_at(Cpu& c, uint32_t depth, int32_t x, int32_t y) { return civ3::direct_at<civ3::map::tile_at>(c, depth, x, y); }
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }

// The neighbour k of (x, y), by the offsets at dx and dy, wrapped.
std::pair<int32_t, int32_t> neighbour(Cpu& c, uint32_t depth, civ3::Local<int32_t> dx, civ3::Local<int32_t> dy,
                                      int32_t k, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
	return {civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(dx.get(), x)),
	        civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(dy.get(), y))};
}

// The owner's sight of a tile taken away where none of its buildings sees it.
void unsee(Cpu& c, uint32_t depth, const Player& p, int32_t x, int32_t y) {
	if (!civ3::direct_at<civ3::players::building_sees_tile>(c, depth, p, x, y, false))
		civ3::direct_at<civ3::players::unsee_by_buildings>(c, depth, p, x, y);
}

// The building's slot of its list freed: its object handed to the deferred
// deletion and the slot put first on the free list.
void free_slot(Cpu& c, uint32_t depth, const IdList& list, int32_t id) {
	if (!list.slots().get() || id < 0 || id > list.last() || !list.slots()[u32(id)].item()) return;
	civ3::direct_at<civ3::id_list::deferred_delete>(c, depth, list.slots()[u32(id)].item());
	list.slots()[u32(id)].item() = nullptr;
	list.slots()[u32(id)].next_free() = list.free_head();
	list.free_head() = id;
	list.free_count() += 1;
}

void clear_overlay(Cpu& c, uint32_t depth, const Tile& t, uint32_t bit, int32_t x, int32_t y) {
	t.clear_flags_at(c, depth, 0, bit, x, y);
}

// What the airbase's removal shares with its transfer to player 0.
void airbase_gone(Cpu& c, uint32_t depth, civ3::Local<int32_t> dx, civ3::Local<int32_t> dy,
                 const MapBuilding& b, bool recompute) {
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	tile_at(c, depth, x, y).set_building_at(c, depth, -1);
	civ3::player(c, owner).airbase_count() -= 1;
	civ3::the_game(c).airbase_count() -= 1;
	free_slot(c, depth, civ3::airbases(c), id);
	clear_overlay(c, depth, tile_at(c, depth, x, y), airfield_bit, x, y);
	if (recompute) civ3::direct_at<civ3::trade_net::recompute_resources>(c, depth,
		civ3::the_trade_net(c), false);
	const Map map = civ3::the_map(c);
	for (int32_t k = 0; k < colony_tiles; ++k) {
		const auto [nx, ny] = neighbour(c, depth, dx, dy, k, x, y);
		if (on_map(map, nx, ny)) unsee(c, depth, player_of(c, owner), nx, ny);
	}
	civ3::the_animator(c).map_redraw() = 1;
}

// The makers' new object in its list (id_list::insert), constructed by
// `construct`.
template <auto construct>
MapBuilding insert(Cpu& c, uint32_t depth, const IdList& list, int32_t& id) {
	return list.at_address<MapBuilding>(civ3::id_list::insert(c, depth, list, id, [&]() -> gaddr<void> {
		const MapBuilding mem(c, civ3::direct_at<civ3::crt::operator_new>(c, depth, sizeof(civ3::MapBuildingLayout)).as<MapBuilding>());
		return mem ? civ3::direct_at<construct>(c, depth, mem).ptr() : nullptr;
	}));
}

// The tile's building id of the new one.
void set_building(Cpu& c, uint32_t depth, int32_t x, int32_t y, int32_t id) {
	const Map map = civ3::the_map(c);
	const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	civ3::direct_at<civ3::map::tile>(c, depth, map, index).set_building_at(c, depth, u32(id));
}
Tile tile_for_building(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, index);
}

// The makers' frames: their calls are 0x1c below the entry esp.
constexpr uint32_t maker_depth = 0x1c;
} // namespace

namespace civ3::buildings {

MapBuilding add_airbase(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t id, bool recompute) {
	constexpr uint32_t depth = maker_depth;
	if (tile_for_building(c, depth, x, y).has_airfield_at(c, depth, 0)) return MapBuilding::none(c);
	const MapBuilding obj = insert<game::airfield_construct>(c, depth, civ3::airbases(c), id);
	if (!obj) return MapBuilding::none(c);
	p.airbase_count() += 1;
	the_game(c).airbase_count() += 1;
	set_building(c, depth, x, y, id);
	direct_at<place_airbase>(c, depth, obj, id, x, y, p.id(), recompute);
	return obj;
}

void add_radar_tower(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t id) {
	constexpr uint32_t depth = maker_depth;
	if (tile_for_building(c, depth, x, y).has_radar_at(c, depth, 0)) return;
	const MapBuilding obj = insert<game::radar_tower_construct>(c, depth, civ3::radar_towers(c), id);
	if (!obj) return;
	p.radar_tower_count() += 1;
	the_game(c).radar_tower_count() += 1;
	set_building(c, depth, x, y, id);
	civ3::direct_at<civ3::buildings::place_radar_tower>(c, depth, obj, id, x, y, p.id());
}

void add_outpost(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t id) {
	constexpr uint32_t depth = maker_depth;
	if (tile_for_building(c, depth, x, y).has_outpost_at(c, depth, 0)) return;
	const MapBuilding obj = insert<game::outpost_construct>(c, depth, civ3::outposts(c), id);
	if (!obj) return;
	p.outpost_count() += 1;
	the_game(c).outpost_count() += 1;
	set_building(c, depth, x, y, id);
	civ3::direct_at<civ3::buildings::place_outpost>(c, depth, obj, id, x, y, p.id());
}

// The colony's place in its list as the airbases' (insert, with the
// object in the `id` argument's slot), the counts of the owner and the game,
// the tile's building, and the colony placed (colony_place).
MapBuilding add_colony(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t id, bool recompute) {
	constexpr uint32_t depth = maker_depth;
	const Map map = the_map(c);
	const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	if (direct_at<tile::has_colony>(c, depth, direct_at<map::tile>(c, depth, map, index))) return MapBuilding::none(c);
	const MapBuilding obj = colonies(c).at_address<MapBuilding>(id_list::insert(c, depth, civ3::colonies(c), id, [&]() -> gaddr<void> {
		const MapBuilding mem(c, civ3::direct_at<civ3::crt::operator_new>(c, depth, sizeof(civ3::MapBuildingLayout)).as<MapBuilding>());
		return mem ? civ3::direct_at<civ3::game::colony_construct>(c, depth, mem).ptr() : nullptr;
	}));
	if (!obj) return MapBuilding::none(c);
	p.colony_count() += 1;
	the_game(c).colony_count() += 1;
	set_building(c, depth, x, y, id);
	direct_at<place_colony>(c, depth, obj, id, x, y, p.id(), recompute);
	return obj;
}

// The tile's look-ups are the original's inlined ones (the dummy tile off
// the map), by the place's words; the neighbours' offsets go to the `id`
// and `owner` arguments' slots.
void place_colony(rc::Cpu& c, MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute) {
	int32_t id_slot_storage = id;
	int32_t owner_slot_storage = owner;
	constexpr uint32_t depth = 0x10;
	const Map map = the_map(c);
	b.id() = id;
	b.x_word() = x;
	b.y_word() = y;
	b.owner_word() = owner;
	const auto tile = [&](int16_t tx, int16_t ty) {
		const uint32_t index = (u32(map.width() >> 1) * u32(int32_t{ty}) + (static_cast<uint16_t>(tx) >> 1)) & 0xFFFF;
		if (!map.tiles().get() || index >= (map.tile_count() & 0xFFFF)) return dummy_tile(c);
		return *map.tiles()[index];
	};
	const auto sx = static_cast<int16_t>(x), sy = static_cast<int16_t>(y);
	tile(sx, sy).set_flags_at(c, depth, 0, road_bit | railroad_bit, sx, sy);
	const int16_t bx = b.x(), by = b.y();
	tile(bx, by).clear_flags_at(c, depth, 0, airfield_bit | radar_bit | outpost_bit, bx, by);
	if (recompute) civ3::direct_at<civ3::trade_net::recompute_resources>(c, depth,
		civ3::the_trade_net(c), false);
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(id_slot_storage).ptr(), dy = civ3::local_view<int32_t>(owner_slot_storage).ptr();
	for (int32_t k = 0; k < colony_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx, dy);
		int32_t nx = plus(civ3::deref(c, dx).get(), x);
		if (map.wrap_flags() & Map::wraps_x) nx = nx < 0 ? plus(nx, map.width()) : nx >= map.width() ? nx - map.width() : nx;
		int32_t ny = plus(civ3::deref(c, dy).get(), y);
		if (map.wrap_flags() & Map::wraps_y) ny = ny < 0 ? plus(ny, map.height()) : ny >= map.height() ? ny - map.height() : ny;
		if (on_map(map, nx, ny)) direct_at<players::see_by_buildings>(c, depth, player_of(c, owner), nx, ny);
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
Tile inline_tile(rc::Cpu& c, int32_t x, int32_t y) {
	const Map map = the_map(c);
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
	if (!map.tiles().get() || index >= (map.tile_count() & 0xFFFF)) return dummy_tile(c);
	return *map.tiles()[index];
}
template <class F>
void around(rc::Cpu& c, uint32_t depth, gaddr<int32_t> dx, gaddr<int32_t> dy, int32_t tiles, int32_t x, int32_t y, F f) {
	const Map map = the_map(c);
	for (int32_t k = 0; k < tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx, dy);
		int32_t nx = plus(civ3::deref(c, dx).get(), x);
		if (map.wrap_flags() & Map::wraps_x) nx = nx < 0 ? plus(nx, map.width()) : nx >= map.width() ? nx - map.width() : nx;
		int32_t ny = plus(civ3::deref(c, dy).get(), y);
		if (map.wrap_flags() & Map::wraps_y) ny = ny < 0 ? plus(ny, map.height()) : ny >= map.height() ? ny - map.height() : ny;
		if (on_map(map, nx, ny)) f(nx, ny);
	}
}

} // namespace

// Its airlift of the turn none; the tile's airfield overlay; the trade
// network's resources recomputed where `recompute`; and the owner's sight
// of the 9 around it. The offsets go to the id and x arguments' slots.
void place_airbase(rc::Cpu& c, MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute) {
	int32_t id_slot_storage = id;
	int32_t x_slot_storage = x;
	constexpr uint32_t depth = 0x10;
	write_place(b, id, x, y, owner);
	b.airlifted() = 0;
	inline_tile(c, x, y).set_flags_at(c, depth, 0, airfield_bit, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	if (recompute) direct_at<trade_net::recompute_resources>(c, depth, civ3::the_trade_net(c), false);
	const Player p = player_of(c, owner);
	around(c, depth, civ3::local_view<int32_t>(id_slot_storage).ptr(), civ3::local_view<int32_t>(x_slot_storage).ptr(), colony_tiles, x, y,
	       [&](int32_t nx, int32_t ny) { direct_at<players::see_by_buildings>(c, depth, p, nx, ny); });
}

// The tile's outpost overlay, and the owner's sight of the tiles around it
// by its terrain: two rings on a mountain or a volcano, else one more on
// hills (each asked of the terrain again). The offsets go to the id
// argument's slot and the frame's top.
void place_outpost(rc::Cpu& c, MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner) {
	civ3::storage_t<int32_t> result_storage{};
	int32_t id_slot_storage = id;
	constexpr uint32_t depth = 0x14;
	write_place(b, id, x, y, owner);
	const auto terrain = [&] { return static_cast<int32_t>(inline_tile(c, x, y).terrain_type_at(c, depth)); };
	const int32_t t = terrain();
	const bool high = t == mountains || t == volcano;
	inline_tile(c, x, y).set_flags_at(c, depth, 0, outpost_bit, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	int32_t rings_x, rings_y;
	if (high) {
		rings_x = rings_y = 2;
	} else {
		rings_y = terrain() == hills;
		rings_x = terrain() == hills;
	}
	const Player p = player_of(c, owner);
	around(c, depth, civ3::local_view<int32_t>(id_slot_storage).ptr(), civ3::local_view<int32_t>(result_storage).ptr(), (2 * rings_x + 3) * (2 * rings_y + 3), x, y,
	       [&](int32_t nx, int32_t ny) { direct_at<players::see_by_buildings>(c, depth, p, nx, ny); });
}

// The tile's radar overlay, and the owner's radar cover and sight of the 25
// around it. The offsets go to the owner argument's slot and the frame's
// top.
void place_radar_tower(rc::Cpu& c, MapBuilding b, int32_t id, int32_t x, int32_t y, int32_t owner) {
	civ3::storage_t<int32_t> result_storage{};
	int32_t owner_slot_storage = owner;
	constexpr uint32_t depth = 0x14;
	write_place(b, id, x, y, owner);
	inline_tile(c, x, y).set_flags_at(c, depth, 0, radar_bit, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	const Player p = player_of(c, owner);
	around(c, depth, civ3::local_view<int32_t>(owner_slot_storage).ptr(), civ3::local_view<int32_t>(result_storage).ptr(), radar_tiles, x, y, [&](int32_t nx, int32_t ny) {
		direct_at<players::set_radar_cover>(c, depth, p, nx, ny);
		direct_at<players::see_by_buildings>(c, depth, p, nx, ny);
	});
}

// The victory location's place: its id, its place as dwords, and -1 after.
void place_victory_location(rc::Cpu&, MapBuilding b, int32_t id, int32_t x, int32_t y) {
	write_place(b, id, x, y, -1);
}

// The offsets are the frame's top locals.
void remove_colony(rc::Cpu& c, MapBuilding b, bool recompute) {
	constexpr uint32_t depth = 0x20;

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	tile_at(c, depth, x, y).set_building_at(c, depth, -1);
	civ3::player(c, owner).colony_count() -= 1;
	the_game(c).colony_count() -= 1;
	free_slot(c, depth, civ3::colonies(c), id);
	const Player p = player_of(c, owner);
	const auto jobs = civ3::the_scenario(c).worker_jobs();
	if (!direct_at<players::has_tech>(c, depth, p, jobs[road_job].required_tech()))
		clear_overlay(c, depth, tile_at(c, depth, x, y), road_bit, x, y);
	if (!direct_at<players::has_tech>(c, depth, p, jobs[railroad_job].required_tech()))
		clear_overlay(c, depth, tile_at(c, depth, x, y), railroad_bit, x, y);
	if (recompute) civ3::direct_at<civ3::trade_net::recompute_resources>(c, depth,
		civ3::the_trade_net(c), false);
	const Map map = the_map(c);
	for (int32_t k = 0; k < colony_tiles; ++k) {
		const auto [nx, ny] = neighbour(c, depth, dx, dy, k, x, y);
		if (on_map(map, nx, ny)) unsee(c, depth, p, nx, ny);
	}
	civ3::the_animator(c).map_redraw() = 1;
}

// The offsets are locals near the top of the frame, at the original's
// places.
void remove_airbase(rc::Cpu& c, MapBuilding b, bool recompute) {
	civ3::storage_t<int32_t> result_storage{};
	civ3::storage_t<int32_t> result_value{};

	airbase_gone(c, 0x24, civ3::local_view<int32_t>(result_storage), civ3::local_view<int32_t>(result_value), b, recompute);
}

// The offsets are locals of the frame; the loop's count, the player's
// argument slot, which nothing reads after it. The calls are below a frame
// 4 bytes shorter than the original's.
void transfer_airbase(rc::Cpu& c, MapBuilding b, int32_t player) {
	constexpr uint32_t depth = 0x24;

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	if (player == 0) {
		// Called before the frame saves its registers.
		civ3::direct_at<civ3::buildings::remove_airbase>(c, 0x14, b, true);
		return;
	}
	const int32_t old = b.owner(), x = b.x(), y = b.y();
	civ3::player(c, old).airbase_count() -= 1;
	civ3::player(c, player).airbase_count() += 1;
	// The owner's byte written as a dword.
	b.owner_word() = static_cast<uint8_t>(player);
	civ3::direct_at<civ3::trade_net::recompute_resources>(c, depth, civ3::the_trade_net(c), false);
	const Map map = the_map(c);
	for (int32_t k = 0; k < colony_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(dx.get(), x));
		const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(dy.get(), y));
		if (!on_map(map, nx, ny)) continue;
		direct_at<players::see_by_buildings>(c, depth, player_of(c, player), nx, ny);
		unsee(c, depth, player_of(c, old), nx, ny);
	}
}

// The offsets are the frame's locals at 0x24 below the entry esp.
void remove_radar_tower(rc::Cpu& c, MapBuilding b) {
	constexpr uint32_t depth = 0x38;

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	tile_at(c, depth, x, y).set_building_at(c, depth, -1);
	civ3::player(c, owner).radar_tower_count() -= 1;
	the_game(c).radar_tower_count() -= 1;
	free_slot(c, depth, civ3::radar_towers(c), id);
	clear_overlay(c, depth, tile_at(c, depth, x, y), radar_bit, x, y);
	const Map map = the_map(c);
	const Player p = player_of(c, owner);
	for (int32_t k = 0; k < radar_tiles; ++k) {
		const auto [tx, ty] = neighbour(c, depth, dx, dy, k, x, y);
		if (!on_map(map, tx, ty)) continue;
		// Another radar tower of the owner's within 2 of the tile keeps its
		// cover; the tower's own row and column count for none.
		bool covered = false;
		for (int32_t n = 1; n < radar_tiles; ++n) {
			const auto [nx, ny] = neighbour(c, depth, dx, dy, n, tx, ty);
			if (!on_map(map, nx, ny) || nx == x || ny == y) continue;
			const Tile t = tile_at(c, depth, nx, ny);
			if (static_cast<uint8_t>(t.has_radar_at(c, depth, 0)) &&
			    static_cast<int32_t>(tile_at(c, depth, nx, ny).building_owner_at(c, depth)) == owner)
				covered = true;
		}
		if (!covered) direct_at<players::clear_radar_cover>(c, depth, p, tx, ty);
		unsee(c, depth, p, tx, ty);
	}
	civ3::the_animator(c).map_redraw() = 1;
}

// The offsets are the frame's locals at 0xc below the entry esp; the calls
// are below a frame 4 bytes shorter than the original's.
void remove_outpost(rc::Cpu& c, MapBuilding b) {
	constexpr uint32_t depth = 0x28;

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	tile_at(c, depth, x, y).set_building_at(c, depth, -1);
	civ3::player(c, owner).outpost_count() -= 1;
	the_game(c).outpost_count() -= 1;
	free_slot(c, depth, civ3::outposts(c), id);
	clear_overlay(c, depth, tile_at(c, depth, x, y), outpost_bit, x, y);
	const auto terrain = [&] {
		return static_cast<int32_t>(tile_at(c, depth, x, y).terrain_type_at(c, depth));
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
	const Map map = the_map(c);
	const Player p = player_of(c, owner);
	for (int32_t k = 0; k < tiles; ++k) {
		const auto [nx, ny] = neighbour(c, depth, dx, dy, k, x, y);
		if (on_map(map, nx, ny)) unsee(c, depth, p, nx, ny);
	}
	civ3::the_animator(c).map_redraw() = 1;
}

} // namespace civ3::buildings

namespace civ3::map {

namespace {

// The building of the tile at (x, y) in a list, where the tile has its
// overlay.
MapBuilding building_at(rc::Cpu& c, int32_t x, int32_t y, IdList list) {
	const auto id = static_cast<int16_t>(civ3::direct<tile_at>(c, x, y).get_building_at(c, 0));
	return {c, list.object(id).as<MapBuilding>()};
}

} // namespace

// A victory location's object made at `id` (or for -1 the list's first
// free slot or a new one; none where `id` names one already), constructed
// (for an id, by the constructor inlined), counted, its id given to the
// tile, and placed. The list's calls are 0x1c below the entry esp.
MapBuilding add_victory_location(rc::Cpu& c, Map, int32_t x, int32_t y, int32_t id) {
	constexpr uint32_t depth = 0x1c;
	const IdList list = victory_locations(c);
	const bool given = id >= 0;
	const MapBuilding obj = list.at_address<MapBuilding>(id_list::insert(c, depth, list, id, [&]() -> gaddr<void> {
		const MapBuilding mem(c, civ3::direct_at<civ3::crt::operator_new>(c, depth, sizeof(civ3::MapBuildingLayout)).as<MapBuilding>());
		if (!mem) return nullptr;
		const MapBuilding building = mem;
		if (!given) return direct_at<game::victory_location_construct>(c, depth, building).ptr();
		const DataIO io = building.io();
		direct_at<engine::dataio_construct>(c, depth, io);
		building.item_vtable() = CIV3_VTABLE(list_item_vtable);
		io.vtable() = CIV3_VTABLE(victory_location_vtable);
		building.item_vtable() = CIV3_VTABLE(victory_location_item_vtable);
		building.owner_word() = -1;
		io.fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::civ3::source_literals::str_vloc.get()), true);
		io.set_block(c, mem, map_building_block);
		return mem.ptr();
	}));
	if (!obj) return MapBuilding::none(c);
	the_game(c).victory_location_count() += 1;
	const Map map = the_map(c);
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
	direct_at<tile>(c, depth, map, static_cast<int32_t>(index)).set_victory_location_at(c, depth, u32(id));
	civ3::direct_at<civ3::buildings::place_victory_location>(c, depth, obj, id, x, y);
	return obj;
}

void remove_radar_tower(rc::Cpu& c, Map, int32_t x, int32_t y) {
	if (!direct<tile_at>(c, x, y).has_radar(c, 0)) return;
	if (const MapBuilding b = building_at(c, x, y, radar_towers(c)))
		civ3::direct<civ3::buildings::remove_radar_tower>(c, b);
}

void remove_outpost(rc::Cpu& c, Map, int32_t x, int32_t y) {
	if (!direct<tile_at>(c, x, y).has_outpost(c, 0)) return;
	if (const MapBuilding b = building_at(c, x, y, outposts(c)))
		civ3::direct<civ3::buildings::remove_outpost>(c, b);
}

} // namespace civ3::map

CIV3_ADAPTER(colony_remove, civ3::buildings::remove_colony);
CIV3_ADAPTER(airfield_place, civ3::buildings::place_airbase);
CIV3_ADAPTER(outpost_place, civ3::buildings::place_outpost);
CIV3_ADAPTER(radar_tower_place, civ3::buildings::place_radar_tower);
CIV3_ADAPTER(victory_location_place, civ3::buildings::place_victory_location);
CIV3_ADAPTER(map_add_victory_location, civ3::map::add_victory_location);
CIV3_ADAPTER(airfield_remove, civ3::buildings::remove_airbase);
CIV3_ADAPTER(player_add_colony, civ3::buildings::add_colony);
CIV3_ADAPTER(colony_place, civ3::buildings::place_colony);

// An airbase's airlift of the turn cleared, at its owner's turn
// (civ3/game/player_government.cpp).
void civ3::buildings::reset_airlift(rc::Cpu&, MapBuilding building) {
	building.airlifted() = 0;
}
CIV3_ADAPTER(airbase_reset_airlift, civ3::buildings::reset_airlift);
CIV3_ADAPTER(airfield_transfer, civ3::buildings::transfer_airbase);
CIV3_ADAPTER(radar_tower_remove, civ3::buildings::remove_radar_tower);
CIV3_ADAPTER(outpost_remove, civ3::buildings::remove_outpost);
CIV3_ADAPTER(map_remove_radar_tower, civ3::map::remove_radar_tower);
CIV3_ADAPTER(map_remove_outpost, civ3::map::remove_outpost);
CIV3_ADAPTER(player_add_airbase, civ3::buildings::add_airbase);
CIV3_ADAPTER(player_add_radar_tower, civ3::buildings::add_radar_tower);
CIV3_ADAPTER(player_add_outpost, civ3::buildings::add_outpost);

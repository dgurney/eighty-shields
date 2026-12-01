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
#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/map_life.h"
#include "civ3/game/source_literals.h"
#include "civ3/classes.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/game/trade_net.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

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
std::pair<int32_t, int32_t> neighbour(civ3::GameState& rules_state, int32_t& dx, int32_t& dy, int32_t k, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	civ3::map::neighbor_offset(k, &dx, &dy);
	return {map->wrap_x(dx + x),
	        map->wrap_y(dy + y)};
}

// The owner's sight of a tile taken away where none of its buildings sees it.
void unsee(civ3::GameState& rules_state, Player* p, int32_t x, int32_t y) {
	if (!p->building_sees_tile(rules_state, x, y, false))
		p->unsee_by_buildings(rules_state, x, y);
}

// The building's slot of its list freed: its object handed to the deferred
// deletion and the slot put first on the free list.
void free_slot(civ3::GameState& rules_state, IdList* list, int32_t id) {
	if (!list->slots || id < 0 || id > list->last || !list->slots[id].item) return;
	civ3::id_list::deferred_delete(rules_state, list->slots[id].item);
	list->slots[id].item = nullptr;
	list->slots[id].next_free = list->free_head;
	list->free_head = id;
	list->free_count += 1;
}

void clear_overlay(civ3::GameState& rules_state, Tile* t, uint32_t bit, int32_t x, int32_t y) {
	t->clear_flags(rules_state, 0, bit, x, y);
}

// What the airbase's removal shares with its transfer to player 0.
void airbase_gone(civ3::GameState& rules_state, int32_t& dx, int32_t& dy, MapBuilding* b, bool recompute) {
	const int32_t owner = b->owner, x = b->x, y = b->y, id = b->id;
	civ3::map::tile_at(rules_state, x, y)->set_building(-1);
	civ3::player(rules_state, owner)->airbase_count -= 1;
	rules_state.game.airbase_count -= 1;
	free_slot(rules_state, &rules_state.airbase_list, id);
	clear_overlay(rules_state, civ3::map::tile_at(rules_state, x, y), airfield_bit, x, y);
	if (recompute) rules_state.trade_net.recompute_resources(rules_state, false);
	Map* map = &rules_state.scenario.map;
	for (int32_t k = 0; k < colony_tiles; ++k) {
		const auto [nx, ny] = neighbour(rules_state, dx, dy, k, x, y);
		if (map->in_bounds(nx, ny)) unsee(rules_state, civ3::player(rules_state, owner), nx, ny);
	}
	civ3::game::the_interface().redraw_map();
}

// The makers' new object in its list (id_list::insert), constructed by
// `construct`.
template <auto construct>
MapBuilding* insert(civ3::GameState& rules_state, IdList* list, int32_t& id) {
	return static_cast<MapBuilding*>(list->insert(rules_state, id, [&]() -> void* {
		MapBuilding* mem(static_cast<MapBuilding*>(civ3::crt::operator_new(sizeof(civ3::MapBuilding))));
		return mem ? construct(mem) : nullptr;
	}));
}

// The tile's building id of the new one.
void set_building(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t id) {
	Map* map = &rules_state.scenario.map;
	const auto index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
	map->tile(rules_state, index)->set_building(static_cast<uint32_t>(id));
}
Tile* tile_for_building(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	const auto index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return map->tile(rules_state, index);
}

// The makers' frames: their calls are 0x1c below the entry esp.
} // namespace

MapBuilding* civ3::Player::add_airbase(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t id, bool recompute) {
	Player* p = this;
	if (tile_for_building(rules_state, x, y)->has_airfield(0)) return nullptr;
	MapBuilding* obj = insert<game::airfield_construct>(rules_state, &rules_state.airbase_list, id);
	if (!obj) return nullptr;
	p->airbase_count += 1;
	rules_state.game.airbase_count += 1;
	set_building(rules_state, x, y, id);
	obj->place_airbase(rules_state, id, x, y, p->id, recompute);
	return obj;
}

void civ3::Player::add_radar_tower(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t id) {
	Player* p = this;
	if (tile_for_building(rules_state, x, y)->has_radar(0)) return;
	MapBuilding* obj = insert<game::radar_tower_construct>(rules_state, &rules_state.radar_tower_list, id);
	if (!obj) return;
	p->radar_tower_count += 1;
	rules_state.game.radar_tower_count += 1;
	set_building(rules_state, x, y, id);
	obj->place_radar_tower(rules_state, id, x, y, p->id);
}

void civ3::Player::add_outpost(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t id) {
	Player* p = this;
	if (tile_for_building(rules_state, x, y)->has_outpost(0)) return;
	MapBuilding* obj = insert<game::outpost_construct>(rules_state, &rules_state.outpost_list, id);
	if (!obj) return;
	p->outpost_count += 1;
	rules_state.game.outpost_count += 1;
	set_building(rules_state, x, y, id);
	obj->place_outpost(rules_state, id, x, y, p->id);
}

// The colony's place in its list as the airbases' (insert, with the
// object in the `id` argument's slot), the counts of the owner and the game,
// the tile's building, and the colony placed (colony_place).
MapBuilding* civ3::Player::add_colony(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t id, bool recompute) {
	Player* p = this;
	Map* map = &rules_state.scenario.map;
	const auto index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
	if (map->tile(rules_state, index)->has_colony()) return nullptr;
	MapBuilding* obj = static_cast<MapBuilding*>(rules_state.colony_list.insert(rules_state, id, [&]() -> void* {
		MapBuilding* mem(static_cast<MapBuilding*>(civ3::crt::operator_new(sizeof(civ3::MapBuilding))));
		return mem ? civ3::game::colony_construct(mem) : nullptr;
	}));
	if (!obj) return nullptr;
	p->colony_count += 1;
	rules_state.game.colony_count += 1;
	set_building(rules_state, x, y, id);
	obj->place_colony(rules_state, id, x, y, p->id, recompute);
	return obj;
}

// The tile's look-ups are the original's inlined ones (the dummy tile off
// the map), by the place's words; the neighbours' offsets go to the `id`
// and `owner` arguments' slots.
void civ3::MapBuilding::place_colony(civ3::GameState& rules_state, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute) {
	MapBuilding* b = this;
	int32_t id_slot_storage = id;
	int32_t owner_slot_storage = owner;
	Map* map = &rules_state.scenario.map;
	b->id = id;
	b->x_word = x;
	b->y_word = y;
	b->owner_word = owner;
	const auto tile = [&](int16_t tx, int16_t ty) -> Tile* {
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(int32_t{ty}) + (static_cast<uint16_t>(tx) >> 1)) & 0xFFFF;
		if (!map->tiles || index >= (map->tile_count & 0xFFFF)) return &rules_state.dummy_tile;
		return map->tiles[static_cast<int32_t>(index)];
	};
	const auto sx = static_cast<int16_t>(x), sy = static_cast<int16_t>(y);
	tile(sx, sy)->set_flags(rules_state, 0, road_bit | railroad_bit, sx, sy);
	const int16_t bx = b->x, by = b->y;
	tile(bx, by)->clear_flags(rules_state, 0, airfield_bit | radar_bit | outpost_bit, bx, by);
	if (recompute) rules_state.trade_net.recompute_resources(rules_state, false);
	int32_t* const dx = &id_slot_storage, *dy = &owner_slot_storage;
	for (int32_t k = 0; k < colony_tiles; ++k) {
		map::neighbor_offset(k, dx, dy);
		int32_t nx = (*dx) + x;
		if (map->wrap_flags & Map::wraps_x) nx = nx < 0 ? nx + map->width : nx >= map->width ? nx - map->width : nx;
		int32_t ny = (*dy) + y;
		if (map->wrap_flags & Map::wraps_y) ny = ny < 0 ? ny + map->height : ny >= map->height ? ny - map->height : ny;
		if (map->in_bounds(nx, ny)) civ3::player(rules_state, owner)->see_by_buildings(rules_state, nx, ny);
	}
}

namespace civ3::buildings {

namespace {

// What the airbase's, radar tower's and outpost's placement share: the
// building's place and owner written as dwords, the tile at its place by
// the original's inlined look-up (the dummy tile off the map), and the
// owner's sight of each of the first `tiles` around it, the neighbours'
// offsets at `dx` and `dy` and the calls `depth` below.
void write_place(MapBuilding* b, int32_t id, int32_t x, int32_t y, int32_t owner) {
	b->id = id;
	b->x_word = x;
	b->y_word = y;
	b->owner_word = owner;
}
Tile* inline_tile(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	if (!map->tiles || index >= (map->tile_count & 0xFFFF)) return &rules_state.dummy_tile;
	return map->tiles[static_cast<int32_t>(index)];
}
template <class F>
void around(civ3::GameState& rules_state, int32_t* dx, int32_t* dy, int32_t tiles, int32_t x, int32_t y, F f) {
	Map* map = &rules_state.scenario.map;
	for (int32_t k = 0; k < tiles; ++k) {
		map::neighbor_offset(k, dx, dy);
		int32_t nx = (*dx) + x;
		if (map->wrap_flags & Map::wraps_x) nx = nx < 0 ? nx + map->width : nx >= map->width ? nx - map->width : nx;
		int32_t ny = (*dy) + y;
		if (map->wrap_flags & Map::wraps_y) ny = ny < 0 ? ny + map->height : ny >= map->height ? ny - map->height : ny;
		if (map->in_bounds(nx, ny)) f(nx, ny);
	}
}

} // namespace

} // namespace civ3::buildings

// Its airlift of the turn none; the tile's airfield overlay; the trade
// network's resources recomputed where `recompute`; and the owner's sight
// of the 9 around it. The offsets go to the id and x arguments' slots.
void civ3::MapBuilding::place_airbase(civ3::GameState& rules_state, int32_t id, int32_t x, int32_t y, int32_t owner, bool recompute) {
	MapBuilding* b = this;
	int32_t id_slot_storage = id;
	int32_t x_slot_storage = x;
	buildings::write_place(b, id, x, y, owner);
	b->airlifted = 0;
	buildings::inline_tile(rules_state, x, y)->set_flags(rules_state, 0, airfield_bit, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	if (recompute) rules_state.trade_net.recompute_resources(rules_state, false);
	Player* p = civ3::player(rules_state, owner);
	buildings::around(rules_state, &id_slot_storage, &x_slot_storage, colony_tiles, x, y, [&](int32_t nx, int32_t ny) { p->see_by_buildings(rules_state, nx, ny); });
}

// The tile's outpost overlay, and the owner's sight of the tiles around it
// by its terrain: two rings on a mountain or a volcano, else one more on
// hills (each asked of the terrain again). The offsets go to the id
// argument's slot and the frame's top.
void civ3::MapBuilding::place_outpost(civ3::GameState& rules_state, int32_t id, int32_t x, int32_t y, int32_t owner) {
	MapBuilding* b = this;
	int32_t result_storage{};
	int32_t id_slot_storage = id;
	buildings::write_place(b, id, x, y, owner);
	const auto terrain = [&] { return static_cast<int32_t>(buildings::inline_tile(rules_state, x, y)->terrain_type()); };
	const int32_t t = terrain();
	const bool high = t == mountains || t == volcano;
	buildings::inline_tile(rules_state, x, y)->set_flags(rules_state, 0, outpost_bit, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	int32_t rings_x, rings_y;
	if (high) {
		rings_x = rings_y = 2;
	} else {
		rings_y = terrain() == hills;
		rings_x = terrain() == hills;
	}
	Player* p = civ3::player(rules_state, owner);
	buildings::around(rules_state, &id_slot_storage, &result_storage, (2 * rings_x + 3) * (2 * rings_y + 3), x, y, [&](int32_t nx, int32_t ny) { p->see_by_buildings(rules_state, nx, ny); });
}

// The tile's radar overlay, and the owner's radar cover and sight of the 25
// around it. The offsets go to the owner argument's slot and the frame's
// top.
void civ3::MapBuilding::place_radar_tower(civ3::GameState& rules_state, int32_t id, int32_t x, int32_t y, int32_t owner) {
	MapBuilding* b = this;
	int32_t result_storage{};
	int32_t owner_slot_storage = owner;
	buildings::write_place(b, id, x, y, owner);
	buildings::inline_tile(rules_state, x, y)->set_flags(rules_state, 0, radar_bit, static_cast<int32_t>(~0u), static_cast<int32_t>(~0u));
	Player* p = civ3::player(rules_state, owner);
	buildings::around(rules_state, &owner_slot_storage, &result_storage, radar_tiles, x, y, [&](int32_t nx, int32_t ny) {
		p->set_radar_cover(rules_state, nx, ny);
		p->see_by_buildings(rules_state, nx, ny);
	});
}

// The victory location's place: its id, its place as dwords, and -1 after.
void civ3::MapBuilding::place_victory_location(int32_t id, int32_t x, int32_t y) {
	MapBuilding* b = this;
	buildings::write_place(b, id, x, y, -1);
}

// The offsets are the frame's top locals.
void civ3::MapBuilding::remove_colony(civ3::GameState& rules_state, bool recompute) {
	MapBuilding* b = this;

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	const int32_t owner = b->owner, x = b->x, y = b->y, id = b->id;
	civ3::map::tile_at(rules_state, x, y)->set_building(-1);
	civ3::player(rules_state, owner)->colony_count -= 1;
	rules_state.game.colony_count -= 1;
	free_slot(rules_state, &rules_state.colony_list, id);
	Player* p = civ3::player(rules_state, owner);
	const auto jobs = rules_state.scenario.worker_jobs;
	if (!p->has_tech(rules_state, jobs[road_job].required_tech))
		clear_overlay(rules_state, civ3::map::tile_at(rules_state, x, y), road_bit, x, y);
	if (!p->has_tech(rules_state, jobs[railroad_job].required_tech))
		clear_overlay(rules_state, civ3::map::tile_at(rules_state, x, y), railroad_bit, x, y);
	if (recompute) rules_state.trade_net.recompute_resources(rules_state, false);
	Map* map = &rules_state.scenario.map;
	for (int32_t k = 0; k < colony_tiles; ++k) {
		const auto [nx, ny] = neighbour(rules_state, dx, dy, k, x, y);
		if (map->in_bounds(nx, ny)) unsee(rules_state, p, nx, ny);
	}
	civ3::game::the_interface().redraw_map();
}

// The offsets are locals near the top of the frame, at the original's
// places.
void civ3::MapBuilding::remove_airbase(civ3::GameState& rules_state, bool recompute) {
	MapBuilding* b = this;
	int32_t result_storage{};
	int32_t result_value{};

	airbase_gone(rules_state, result_storage, result_value, b, recompute);
}

// The offsets are locals of the frame; the loop's count, the player's
// argument slot, which nothing reads after it. The calls are below a frame
// 4 bytes shorter than the original's.
void civ3::MapBuilding::transfer_airbase(civ3::GameState& rules_state, int32_t player) {
	MapBuilding* b = this;

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	if (player == 0) {
		// Called before the frame saves its registers.
		b->remove_airbase(rules_state, true);
		return;
	}
	const int32_t old = b->owner, x = b->x, y = b->y;
	civ3::player(rules_state, old)->airbase_count -= 1;
	civ3::player(rules_state, player)->airbase_count += 1;
	// The owner's byte written as a dword.
	b->owner_word = static_cast<uint8_t>(player);
	rules_state.trade_net.recompute_resources(rules_state, false);
	Map* map = &rules_state.scenario.map;
	for (int32_t k = 0; k < colony_tiles; ++k) {
		map::neighbor_offset(k, &dx, &dy);
		const int32_t nx = map->wrap_x(dx + x);
		const int32_t ny = map->wrap_y(dy + y);
		if (!map->in_bounds(nx, ny)) continue;
		civ3::player(rules_state, player)->see_by_buildings(rules_state, nx, ny);
		unsee(rules_state, civ3::player(rules_state, old), nx, ny);
	}
}

// The offsets are the frame's locals at 0x24 below the entry esp.
void civ3::MapBuilding::remove_radar_tower(civ3::GameState& rules_state) {
	MapBuilding* b = this;

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	const int32_t owner = b->owner, x = b->x, y = b->y, id = b->id;
	civ3::map::tile_at(rules_state, x, y)->set_building(-1);
	civ3::player(rules_state, owner)->radar_tower_count -= 1;
	rules_state.game.radar_tower_count -= 1;
	free_slot(rules_state, &rules_state.radar_tower_list, id);
	clear_overlay(rules_state, civ3::map::tile_at(rules_state, x, y), radar_bit, x, y);
	Map* map = &rules_state.scenario.map;
	Player* p = civ3::player(rules_state, owner);
	for (int32_t k = 0; k < radar_tiles; ++k) {
		const auto [tx, ty] = neighbour(rules_state, dx, dy, k, x, y);
		if (!map->in_bounds(tx, ty)) continue;
		// Another radar tower of the owner's within 2 of the tile keeps its
		// cover; the tower's own row and column count for none.
		bool covered = false;
		for (int32_t n = 1; n < radar_tiles; ++n) {
			const auto [nx, ny] = neighbour(rules_state, dx, dy, n, tx, ty);
			if (!map->in_bounds(nx, ny) || nx == x || ny == y) continue;
			Tile* t = civ3::map::tile_at(rules_state, nx, ny);
			if (static_cast<uint8_t>(t->has_radar(0)) &&
			    static_cast<int32_t>(civ3::map::tile_at(rules_state, nx, ny)->building_owner(rules_state)) == owner)
				covered = true;
		}
		if (!covered) p->clear_radar_cover(rules_state, tx, ty);
		unsee(rules_state, p, tx, ty);
	}
	civ3::game::the_interface().redraw_map();
}

// The offsets are the frame's locals at 0xc below the entry esp; the calls
// are below a frame 4 bytes shorter than the original's.
void civ3::MapBuilding::remove_outpost(civ3::GameState& rules_state) {
	MapBuilding* b = this;

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	const int32_t owner = b->owner, x = b->x, y = b->y, id = b->id;
	civ3::map::tile_at(rules_state, x, y)->set_building(-1);
	civ3::player(rules_state, owner)->outpost_count -= 1;
	rules_state.game.outpost_count -= 1;
	free_slot(rules_state, &rules_state.outpost_list, id);
	clear_overlay(rules_state, civ3::map::tile_at(rules_state, x, y), outpost_bit, x, y);
	const auto terrain = [&] {
		return static_cast<int32_t>(civ3::map::tile_at(rules_state, x, y)->terrain_type());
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
	Map* map = &rules_state.scenario.map;
	Player* p = civ3::player(rules_state, owner);
	for (int32_t k = 0; k < tiles; ++k) {
		const auto [nx, ny] = neighbour(rules_state, dx, dy, k, x, y);
		if (map->in_bounds(nx, ny)) unsee(rules_state, p, nx, ny);
	}
	civ3::game::the_interface().redraw_map();
}

namespace civ3::map {

namespace {

// The building of the tile at (x, y) in a list, where the tile has its
// overlay.
MapBuilding* building_at(civ3::GameState& rules_state, int32_t x, int32_t y, IdList* list) {
	const auto id = static_cast<int16_t>(civ3::map::tile_at(rules_state, x, y)->get_building());
	return static_cast<MapBuilding*>(list->object(id));
}

} // namespace

} // namespace civ3::map

// A victory location's object made at `id` (or for -1 the list's first
// free slot or a new one; none where `id` names one already), constructed
// (for an id, by the constructor inlined), counted, its id given to the
// tile, and placed. The list's calls are 0x1c below the entry esp.
MapBuilding* civ3::Map::add_victory_location(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t id) {
	IdList* list = &rules_state.victory_location_list;
	MapBuilding* obj = static_cast<MapBuilding*>(list->insert(rules_state, id, [&]() -> void* {
		MapBuilding* mem(static_cast<MapBuilding*>(civ3::crt::operator_new(sizeof(civ3::MapBuilding))));
		if (!mem) return nullptr;
		return game::victory_location_construct(mem);
	}));
	if (!obj) return nullptr;
	rules_state.game.victory_location_count += 1;
	Map* map = &rules_state.scenario.map;
	const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	map->tile(rules_state, static_cast<int32_t>(index))->set_victory_location(static_cast<uint32_t>(id));
	obj->place_victory_location(id, x, y);
	return obj;
}

void civ3::Map::remove_radar_tower(civ3::GameState& rules_state, int32_t x, int32_t y) {
	if (!civ3::map::tile_at(rules_state, x, y)->has_radar(0)) return;
	if (MapBuilding* b = map::building_at(rules_state, x, y, &rules_state.radar_tower_list))
		b->remove_radar_tower(rules_state);
}

void civ3::Map::remove_outpost(civ3::GameState& rules_state, int32_t x, int32_t y) {
	if (!civ3::map::tile_at(rules_state, x, y)->has_outpost(0)) return;
	if (MapBuilding* b = map::building_at(rules_state, x, y, &rules_state.outpost_list))
		b->remove_outpost(rules_state);
}

// An airbase's airlift of the turn cleared, at its owner's turn
// (civ3/game/player_government.cpp).
void civ3::MapBuilding::reset_airlift() {
	MapBuilding* building = this;
	building->airlifted = 0;
}

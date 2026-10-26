// The removals of the colonies, airbases, radar towers and outposts, an
// airbase's change of owner and the makers of the last three
// (civ3/include/civ3/game/tile.h, docs/re/map.md, "The buildings' removals"
// and "The buildings' makers"). The code is the same in both releases but
// for the frames below.
//
// The original reads the owners' counts through the players_ globals,
// indexed by the owner, where it removes a building, and through the
// player's address where it makes one, and the owner's sight through its
// address; the hand-written code does the same, as the tester keeps the two
// apart.
// neighbor_offset's offsets stay where the original's frame has them, and
// the calls are below them.

#include "civ3/game/biq/worker_job.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/sight.h"
#include "civ3/game/tile.h"
#include "civ3/override.h"

CIV3_RECOMPILED(deferred_delete);
CIV3_RECOMPILED(trade_net_recompute_resources);
CIV3_RECOMPILED(id_list_reset);
CIV3_RECOMPILED(id_list_grow);
CIV3_RECOMPILED(airfield_construct);
CIV3_RECOMPILED(airfield_place);
CIV3_RECOMPILED(radar_tower_construct);
CIV3_RECOMPILED(radar_tower_place);
CIV3_RECOMPILED(outpost_construct);
CIV3_RECOMPILED(outpost_place);
CIV3_HAND_WRITTEN(operator_new);
CIV3_HAND_WRITTEN(airfield_remove);
CIV3_HAND_WRITTEN(radar_tower_remove);
CIV3_HAND_WRITTEN(outpost_remove);

namespace {

using civ3::Field;
using civ3::gaddr;
using civ3::IdList;
using civ3::Map;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Tile;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(Player::Layout);
// The tile's building id of none.
constexpr uint32_t none_building = 0xFFFFFFFFu;
// The tile's overlay bits of the roads, the airfield, the radar tower and
// the outpost (Tile::overlays).
constexpr uint32_t road_bit = 1, railroad_bit = 2, airfield_bit = 0x20000000, radar_bit = 0x40000000,
                   outpost_bit = 0x80000000;
// The worker jobs (TFRM) of the road and the railroad.
constexpr uint32_t road_job = 3, railroad_job = 4;
// The tiles around a building whose sight it gives: the 9 around a colony
// or an airfield, the 25 around a radar tower; an outpost's by its terrain.
constexpr int32_t colony_tiles = 9, radar_tiles = 25;
// The terrains (Tile::terrain_type) that widen an outpost's sight: the
// hills a ring, the mountains and the volcanoes two.
constexpr int32_t hills = 5, mountains = 6, volcano = 0xa;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
template <class T> Field<T> of_player(const Cpu& c, uint32_t first, int32_t p) {
	return {c.mem, first + u32(p) * player_size};
}

Tile tile_at(Cpu& c, uint32_t depth, int32_t x, int32_t y) { return civ3::direct_at<civ3::map::tile_at>(c, depth, x, y); }
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }

// The neighbour k of (x, y), by the offsets at dx and dy, wrapped.
std::pair<int32_t, int32_t> neighbour(Cpu& c, uint32_t depth, uint32_t dx, int32_t k, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dx + 4));
	return {civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(static_cast<int32_t>(rc::rd32(c.mem, dx)), x)),
	        civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(static_cast<int32_t>(rc::rd32(c.mem, dx + 4)), y))};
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
	civ3::method_at(c, depth, civ3_deferred_delete, list.slots()[u32(id)].item());
	list.slots()[u32(id)].item() = 0;
	list.slots()[u32(id)].next_free() = list.free_head();
	list.free_head() = id;
	list.free_count() += 1;
}

void clear_overlay(Cpu& c, uint32_t depth, const Tile& t, uint32_t bit, int32_t x, int32_t y) {
	civ3::virtual_at(c, depth, t.addr, Tile::clear_flags, {0, bit, u32(x), u32(y)});
}

// What the airbase's removal shares with its transfer to player 0.
void airbase_gone(Cpu& c, uint32_t depth, uint32_t dx, const MapBuilding& b, bool recompute) {
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	civ3::virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::set_building, {none_building});
	of_player<int32_t>(c, civ3::globals::players_airbase_count, owner) -= 1;
	civ3::the_game(c).airbase_count() -= 1;
	free_slot(c, depth, IdList(c, civ3::globals::airbase_list), id);
	clear_overlay(c, depth, tile_at(c, depth, x, y), airfield_bit, x, y);
	if (recompute) civ3::method_at(c, depth, civ3_trade_net_recompute_resources, civ3::globals::trade_net, {0});
	const Map map = civ3::the_map(c);
	for (int32_t k = 0; k < colony_tiles; ++k) {
		const auto [nx, ny] = neighbour(c, depth, dx, k, x, y);
		if (on_map(map, nx, ny)) unsee(c, depth, player_of(c, owner), nx, ny);
	}
	Field<uint8_t>(c.mem, civ3::globals::map_redraw) = 1;
}

// The makers' new object in its list, at `id`, or for -1 in the first free
// slot or a new one, as the original inlines the list's insert: none where
// `id` names an object already or without memory. A slot below `last` that
// holds the base's address alone (an object at 0) has it handed to the
// deferred deletion.
constexpr int32_t list_capacity = 100;
uint32_t insert(Cpu& c, uint32_t depth, const IdList& list, int32_t& id, uint32_t size, rc::HostFn construct) {
	const auto make = [&]() -> uint32_t {
		const uint32_t mem = civ3::call_at(c, depth, civ3_operator_new, {size});
		return mem ? civ3::method_at(c, depth, construct, mem) : 0;
	};
	const auto reset = [&] {
		if (!list.slots().get()) civ3::method_at(c, depth, civ3_id_list_reset, list.addr, {list_capacity});
	};
	if (id < 0) {
		reset();
		if (list.last() == list.capacity() - 1 && list.free_count() == 0)
			civ3::method_at(c, depth, civ3_id_list_grow, list.addr);
		if (list.free_count() > 0) {
			id = list.free_head();
			list.free_head() = list.slots()[u32(id)].next_free();
			list.free_count() -= 1;
		} else {
			id = list.last() += 1;
		}
		const uint32_t obj = make();
		list.slots()[u32(id)].item() = obj ? obj + IdList::item_base : 0;
		list.slots()[u32(id)].next_free() = -1;
		const uint32_t item = list.slots()[u32(id)].item();
		return item ? item - IdList::item_base : 0;
	}
	if (list.object(id)) return 0;
	const uint32_t obj = make();
	if (!obj) return 0;
	reset();
	const uint32_t item = obj + IdList::item_base;
	if (id <= list.last() && list.slots()[u32(id)].item()) {
		civ3::method_at(c, depth, civ3_deferred_delete, list.slots()[u32(id)].item());
		list.slots()[u32(id)].item() = item;
		return obj;
	}
	while (id > list.capacity() - 1) civ3::method_at(c, depth, civ3_id_list_grow, list.addr);
	// The slots between the last and this one become free.
	if (id > list.last()) {
		for (int32_t free = list.last() + 1; free != id; ++free) {
			list.last() = free;
			list.slots()[u32(free)].next_free() = list.free_head();
			list.free_count() += 1;
			list.free_head() = free;
		}
		list.last() = id;
	}
	const civ3::IdSlot slot = list.slots()[u32(id)];
	slot.item() = item;
	// Taken off the free list if it is on it.
	if (list.free_head() != -1) {
		if (list.free_head() == id) {
			list.free_head() = slot.next_free();
			list.free_count() -= 1;
		} else {
			for (int32_t at = list.free_head(); at != -1;) {
				const civ3::IdSlot before = list.slots()[u32(at)];
				if (before.next_free() == id) {
					before.next_free() = slot.next_free();
					list.free_count() -= 1;
					break;
				}
				at = before.next_free();
			}
		}
	}
	slot.next_free() = -1;
	return obj;
}

// The tile's building id of the new one.
void set_building(Cpu& c, uint32_t depth, int32_t x, int32_t y, int32_t id) {
	const Map map = civ3::the_map(c);
	const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	civ3::virtual_at(c, depth, civ3::direct_at<civ3::map::tile>(c, depth, map, index).addr, Tile::set_building, {u32(id)});
}
bool tile_has(Cpu& c, uint32_t depth, int32_t x, int32_t y, uint32_t slot) {
	const Map map = civ3::the_map(c);
	const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
	return static_cast<uint8_t>(
		civ3::virtual_at(c, depth, civ3::direct_at<civ3::map::tile>(c, depth, map, index).addr, slot, {0})) != 0;
}

// The makers' frames: their calls are 0x1c below the entry esp in both
// releases.
constexpr uint32_t maker_depth = 0x1c;

} // namespace

namespace civ3::buildings {

MapBuilding add_airbase(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t id, bool recompute) {
	constexpr uint32_t depth = maker_depth;
	if (tile_has(c, depth, x, y, Tile::has_airfield)) return {c.mem, 0};
	const uint32_t obj = insert(c, depth, IdList(c, globals::airbase_list), id, 0x34, civ3_airfield_construct);
	if (!obj) return {c.mem, 0};
	p.airbase_count() += 1;
	the_game(c).airbase_count() += 1;
	set_building(c, depth, x, y, id);
	method_at(c, depth, civ3_airfield_place, obj, {u32(id), u32(x), u32(y), u32(p.id()), recompute});
	return {c.mem, obj};
}

void add_radar_tower(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t id) {
	constexpr uint32_t depth = maker_depth;
	if (tile_has(c, depth, x, y, Tile::has_radar)) return;
	const uint32_t obj = insert(c, depth, IdList(c, globals::radar_tower_list), id, 0x30, civ3_radar_tower_construct);
	if (!obj) return;
	p.radar_tower_count() += 1;
	the_game(c).radar_tower_count() += 1;
	set_building(c, depth, x, y, id);
	method_at(c, depth, civ3_radar_tower_place, obj, {u32(id), u32(x), u32(y), u32(p.id())});
}

void add_outpost(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t id) {
	constexpr uint32_t depth = maker_depth;
	if (tile_has(c, depth, x, y, Tile::has_outpost)) return;
	const uint32_t obj = insert(c, depth, IdList(c, globals::outpost_list), id, 0x30, civ3_outpost_construct);
	if (!obj) return;
	p.outpost_count() += 1;
	the_game(c).outpost_count() += 1;
	set_building(c, depth, x, y, id);
	method_at(c, depth, civ3_outpost_place, obj, {u32(id), u32(x), u32(y), u32(p.id())});
}

// The offsets are the frame's top locals in both releases.
void remove_colony(rc::Cpu& c, MapBuilding b, bool recompute) {
	constexpr uint32_t depth = 0x20;
	const uint32_t dx = c.esp - 8;
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::set_building, {none_building});
	of_player<int32_t>(c, globals::players_colony_count, owner) -= 1;
	the_game(c).colony_count() -= 1;
	free_slot(c, depth, IdList(c, globals::colony_list), id);
	const Player p = player_of(c, owner);
	const auto jobs = Ptr<biq::WorkerJob>(c.mem, globals::scenario_worker_jobs);
	if (!direct_at<players::has_tech>(c, depth, p, jobs[road_job].required_tech()))
		clear_overlay(c, depth, tile_at(c, depth, x, y), road_bit, x, y);
	if (!direct_at<players::has_tech>(c, depth, p, jobs[railroad_job].required_tech()))
		clear_overlay(c, depth, tile_at(c, depth, x, y), railroad_bit, x, y);
	if (recompute) method_at(c, depth, civ3_trade_net_recompute_resources, globals::trade_net, {0});
	const Map map = the_map(c);
	for (int32_t k = 0; k < colony_tiles; ++k) {
		const auto [nx, ny] = neighbour(c, depth, dx, k, x, y);
		if (on_map(map, nx, ny)) unsee(c, depth, p, nx, ny);
	}
	Field<uint8_t>(c.mem, globals::map_redraw) = 1;
}

// The offsets are locals near the top of the frame, Steam's 4 below GOG's.
void remove_airbase(rc::Cpu& c, MapBuilding b, bool recompute) {
	airbase_gone(c, 0x24, c.esp - off(0x10, 0xc), b, recompute);
}

// The offsets are locals of the frame; the loop's count, the player's
// argument slot, which nothing reads after it.
void transfer_airbase(rc::Cpu& c, MapBuilding b, int32_t player) {
	constexpr uint32_t depth = off(0x24, 0x28);
	const uint32_t dx = c.esp - 0x10;
	if (player == 0) {
		// Called before the frame saves its registers.
		method_at(c, off(0x14, 0x18), civ3_airfield_remove, b.addr, {1});
		return;
	}
	const int32_t old = b.owner(), x = b.x(), y = b.y();
	of_player<int32_t>(c, globals::players_airbase_count, old) -= 1;
	of_player<int32_t>(c, globals::players_airbase_count, player) += 1;
	// The owner's byte written as a dword.
	rc::wr32(c.mem, b.owner().addr, u32(player) & 0xff);
	method_at(c, depth, civ3_trade_net_recompute_resources, globals::trade_net, {0});
	const Map map = the_map(c);
	for (int32_t k = 0; k < colony_tiles; ++k) {
		// dy is 8 above dx in both frames.
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dx + 8));
		const int32_t nx = direct_at<map::wrap_x>(c, depth, map, plus(static_cast<int32_t>(rc::rd32(c.mem, dx)), x));
		const int32_t ny = direct_at<map::wrap_y>(c, depth, map, plus(static_cast<int32_t>(rc::rd32(c.mem, dx + 8)), y));
		if (!on_map(map, nx, ny)) continue;
		direct_at<players::see_by_buildings>(c, depth, player_of(c, player), nx, ny);
		unsee(c, depth, player_of(c, old), nx, ny);
	}
}

// The offsets are the frame's locals at 0x24 below the entry esp in both.
void remove_radar_tower(rc::Cpu& c, MapBuilding b) {
	constexpr uint32_t depth = 0x38;
	const uint32_t dx = c.esp - 0x24;
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::set_building, {none_building});
	of_player<int32_t>(c, globals::players_radar_tower_count, owner) -= 1;
	the_game(c).radar_tower_count() -= 1;
	free_slot(c, depth, IdList(c, globals::radar_tower_list), id);
	clear_overlay(c, depth, tile_at(c, depth, x, y), radar_bit, x, y);
	const Map map = the_map(c);
	const Player p = player_of(c, owner);
	for (int32_t k = 0; k < radar_tiles; ++k) {
		const auto [tx, ty] = neighbour(c, depth, dx, k, x, y);
		if (!on_map(map, tx, ty)) continue;
		// Another radar tower of the owner's within 2 of the tile keeps its
		// cover; the tower's own row and column count for none.
		bool covered = false;
		for (int32_t n = 1; n < radar_tiles; ++n) {
			const auto [nx, ny] = neighbour(c, depth, dx, n, tx, ty);
			if (!on_map(map, nx, ny) || nx == x || ny == y) continue;
			const Tile t = tile_at(c, depth, nx, ny);
			if (static_cast<uint8_t>(virtual_at(c, depth, t.addr, Tile::has_radar, {0})) &&
			    static_cast<int32_t>(virtual_at(c, depth, tile_at(c, depth, nx, ny).addr, Tile::building_owner)) == owner)
				covered = true;
		}
		if (!covered) direct_at<players::clear_radar_cover>(c, depth, p, tx, ty);
		unsee(c, depth, p, tx, ty);
	}
	Field<uint8_t>(c.mem, globals::map_redraw) = 1;
}

// The offsets are the frame's locals at 0xc below the entry esp in both.
void remove_outpost(rc::Cpu& c, MapBuilding b) {
	constexpr uint32_t depth = off(0x28, 0x2c);
	const uint32_t dx = c.esp - 0xc;
	const int32_t owner = b.owner(), x = b.x(), y = b.y(), id = b.id();
	virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::set_building, {none_building});
	of_player<int32_t>(c, globals::players_outpost_count, owner) -= 1;
	the_game(c).outpost_count() -= 1;
	free_slot(c, depth, IdList(c, globals::outpost_list), id);
	clear_overlay(c, depth, tile_at(c, depth, x, y), outpost_bit, x, y);
	const auto terrain = [&] {
		return static_cast<int32_t>(virtual_at(c, depth, tile_at(c, depth, x, y).addr, Tile::terrain_type));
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
		const auto [nx, ny] = neighbour(c, depth, dx, k, x, y);
		if (on_map(map, nx, ny)) unsee(c, depth, p, nx, ny);
	}
	Field<uint8_t>(c.mem, globals::map_redraw) = 1;
}

} // namespace civ3::buildings

namespace civ3::map {

namespace {

// The building of the tile at (x, y) in a list, where the tile has its
// overlay.
MapBuilding building_at(rc::Cpu& c, int32_t x, int32_t y, uint32_t has, uint32_t list) {
	const Tile t = civ3::direct<tile_at>(c, x, y);
	if (!static_cast<uint8_t>(virtual_at(c, 0, t.addr, has, {0}))) return {c.mem, 0};
	const auto id = static_cast<int16_t>(virtual_at(c, 0, civ3::direct<tile_at>(c, x, y).addr, Tile::get_building));
	return {c.mem, IdList(c, list).object(id)};
}

} // namespace

void remove_radar_tower(rc::Cpu& c, Map, int32_t x, int32_t y) {
	if (const MapBuilding b = building_at(c, x, y, Tile::has_radar, globals::radar_tower_list))
		call_method(c, civ3_radar_tower_remove, b.addr);
}

void remove_outpost(rc::Cpu& c, Map, int32_t x, int32_t y) {
	if (const MapBuilding b = building_at(c, x, y, Tile::has_outpost, globals::outpost_list))
		call_method(c, civ3_outpost_remove, b.addr);
}

} // namespace civ3::map

CIV3_ADAPTER(colony_remove, civ3::buildings::remove_colony);
CIV3_ADAPTER(airfield_remove, civ3::buildings::remove_airbase);
CIV3_ADAPTER(airfield_transfer, civ3::buildings::transfer_airbase);
CIV3_ADAPTER(radar_tower_remove, civ3::buildings::remove_radar_tower);
CIV3_ADAPTER(outpost_remove, civ3::buildings::remove_outpost);
CIV3_ADAPTER(map_remove_radar_tower, civ3::map::remove_radar_tower);
CIV3_ADAPTER(map_remove_outpost, civ3::map::remove_outpost);
CIV3_ADAPTER(player_add_airbase, civ3::buildings::add_airbase);
CIV3_ADAPTER(player_add_radar_tower, civ3::buildings::add_radar_tower);
CIV3_ADAPTER(player_add_outpost, civ3::buildings::add_outpost);

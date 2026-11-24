// The trade network (C3X's Trade_Net): the path search's state and the
// cities' connections, a static object of 0x100038 bytes (0x00b72888). Its
// set-up (0x0057f210) gives it five arrays by the map's tile count, and the
// path search (0x00580540)
// keeps two pairs of them: with flag 1 it remembers the search's key (the
// start, the unit, the player and the flags) and starts again from the
// arrays when the next search has the same key, without, it clears the other
// pair first.
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/unit.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct PathFinder;

// A record of the path search's two arrays of 0x10 bytes: the steps, one per
// tile by its index, and the frontier, a list of the tiles still to explore
// by `estimate`, whose first record heads it and whose others are its items
// or free. A tile's record and its frontier item hold the same first three
// dwords.
struct PathStepLayout {
	uint32_t flags;                    // 0x0, PathStep::Flags, and the unit's moves left there in bits 16 to 23
	uint32_t cost;                     // 0x4, the steps' costs in the top 16 bits, their penalties below
	uint32_t estimate;                 // 0x8, the cost and the distance left, unsigned: the frontier's order
	uint16_t link;                     // 0xc, a tile's: its frontier item's previous; an item's: its tile
	uint16_t next;                     // 0xe, an item's next, or the first item's for the first record
};
static_assert(offsetof(PathStepLayout, cost) == 0x4);
static_assert(offsetof(PathStepLayout, estimate) == 0x8);
static_assert(offsetof(PathStepLayout, link) == 0xc);
static_assert(offsetof(PathStepLayout, next) == 0xe);
static_assert(sizeof(PathStepLayout) == 0x10);

struct PathStep : View<PathStep, PathStepLayout> {
	using View::View;
	CIV3_FIELDS(flags, cost, estimate, link, next)

	enum Flags : uint32_t {
		moves_shift = 16,                  // the moves left, a byte
		back_shift = 24,                   // the direction back to where it came from, less 1, 3 bits
		in_frontier = 1u << 30,
		reached = 1u << 31,
	};
	uint8_t moves_left() const { return static_cast<uint8_t>(flags() >> moves_shift); }

	static constexpr uint32_t size = 0x10;
};

struct TradeNetLayout {
	vptr vtable;                       // 0x00
	int32_t map_width;                 // 0x04
	int32_t key_x;                     // 0x08, the last search with flag 1's start, -1 from the set-up
	int32_t key_y;                     // 0x0c
	uint32_t key_unit;                 // 0x10, its unit's address, or 0
	int32_t key_player;                // 0x14
	uint32_t key_flags;                // 0x18
	gaddr<int32_t> per_tile;           // 0x1c, one per tile: a moving unit's visits to each
	gaddr<PathStep> kept_steps;        // 0x20, one per tile: the searches with flag 1
	gaddr<PathStep> kept_frontier;     // 0x24, one per tile
	int32_t kept_count;                // 0x28, kept_frontier's next free record, 0 until a search with flag 1 clears the pair
	gaddr<PathStep> steps;             // 0x2c, one per tile: the other searches'
	gaddr<PathStep> frontier;          // 0x30, one per tile
	int32_t count;                     // 0x34, frontier's next free record, 0 until a search without flag 1 clears the pair
	int32_t connections[512][512];     // 0x38, by two cities' ids: a bit per player they are connected for
};
static_assert(offsetof(TradeNetLayout, map_width) == 0x04);
static_assert(offsetof(TradeNetLayout, key_x) == 0x08);
static_assert(offsetof(TradeNetLayout, key_unit) == 0x10);
static_assert(offsetof(TradeNetLayout, key_flags) == 0x18);
static_assert(offsetof(TradeNetLayout, per_tile) == 0x1c);
static_assert(offsetof(TradeNetLayout, kept_steps) == 0x20);
static_assert(offsetof(TradeNetLayout, kept_count) == 0x28);
static_assert(offsetof(TradeNetLayout, steps) == 0x2c);
static_assert(offsetof(TradeNetLayout, count) == 0x34);
static_assert(offsetof(TradeNetLayout, connections) == 0x38);
static_assert(sizeof(TradeNetLayout) == 0x100038);

struct TradeNet : View<TradeNet, TradeNetLayout> {
	using View::View;
	CIV3_FIELDS(vtable, map_width, key_x, key_y, key_unit, key_player, key_flags, per_tile, kept_steps,
	            kept_frontier, kept_count, steps, frontier, count, connections)
};

CIV3_GLOBAL(the_trade_net, trade_net, TradeNet);

namespace trade_net {

// Whether two cities are connected for a player, or for -1 for either city's
// owner. A city is connected to itself, and none to no city.
bool connected(rc::Cpu& c, TradeNet net, City a, City b, int32_t player);

// The path search's flags, by what the movement cost and the search do with
// them.
enum PathFlag : uint32_t {
	keep_arrays = 0x1,         // the search's kept pair and key
	by_terrain = 0x2,          // each step's terrain cost counted again, and no AI's penalties
	roads_only = 0x4,          // only onto a road the player may use, at no cost
	sea_trade = 0x8,           // a trade route by sea, over tiles the player has explored
	irrigable = 0x10,          // onto a city or a terrain with an irrigation bonus [what for: not known]
	own_ground = 0x20,         // not into another player's territory without a right of passage
	no_war_ground = 0x40,      // not into the territory of an enemy from elsewhere
	may_attack = 0x80,         // into a tile another player holds, to attack it
	new_path = 0x100,          // the unit's path written
	near_enemies = 0x200,      // a unit without a defence may go near the enemies it fears
	liked_ground = 0x400,      // not into the territory of a player of a relation_18 above 0 from elsewhere
	away_from_enemies = 0x800, // near those enemies, when it gets no nearer [never: see the code]
	no_war_units = 0x1000,     // not onto a tile an enemy's units hold
	unknown_capped = 0x2000,   // onto unexplored tiles for a move at most
	terrain_only = 0x80000000, // the terrain's cost alone, without the rules that need a unit or a player
};

// The cost of a unit's step from (x, y) to the neighbouring (to_x, to_y), in
// direction `direction` (neighbor_offset's 1 to 8), for a player, in move
// points, or -1 where it may not step: the terrain's (none along a railroad,
// a third of a move along a road), and the rules that `flags` ask for and
// the unit's (none) set. `steps` are the search's (or none), whose moves
// left at the start cap the cost.
int32_t movement_cost(rc::Cpu& c, TradeNet net, int32_t x, int32_t y, int32_t to_x, int32_t to_y, Unit u,
                      int32_t player, uint32_t flags, int32_t direction, gaddr<PathStep> steps);
// The direction (neighbor_offset's 1 to 8) of the first step of a unit's
// (or none's) shortest path from (x, y) to (to_x, to_y) for a player, by the
// steps' costs, or 0 for none; its cost in move points in `length` (-1 for
// none, 0 for the same place). With new_path, the unit's path is the steps
// after the first, from the end; with keep_arrays, a search with the same
// start, unit, player and flags but new_path goes on from the last one's
// arrays; with roads_only, the search marks the tiles it reaches with
// roads from the city at (x, y) as connected to it for the player, and
// gives 0.
int32_t set_unit_path(rc::Cpu& c, TradeNet net, int32_t x, int32_t y, int32_t to_x, int32_t to_y, Unit u,
                      int32_t player, uint32_t flags, gaddr<int32_t> length);

// The network's arrays freed, and the network deleted where bit 0 of
// `flags` is set; and the path finder's (0x0066c8f8's slot 0).
void free_arrays(rc::Cpu& c, TradeNet net);
TradeNet scalar_deleting_destructor(rc::Cpu& c, TradeNet net, uint32_t flags);
PathFinder path_finder_scalar_deleting_destructor(rc::Cpu& c, PathFinder finder, uint32_t flags);
// The direction, 1 to 8, back from (x, y) toward its last search's start,
// of the kept searches' steps or the others', or 0 where it did not reach
// the tile (0x00581330).
int32_t back_direction(rc::Cpu& c, TradeNet net, int32_t x, int32_t y, uint8_t kept);

// The search's key cleared, the arrays made anew for the map's tiles, and no
// connections.
void set_up(rc::Cpu& c, TradeNet net);
// Whether the tile at (x, y) is connected to the city for its owner: the
// city the tile's roads reach, connected to it.
bool tile_connected(rc::Cpu& c, TradeNet net, City city, int32_t x, int32_t y);
// Every player but the barbarians in the game's connections recomputed
// without their roads' search, then the resources; the sea routes keep off
// enemies' units where `avoid_enemy_units`.
void recompute_city_connections(rc::Cpu& c, TradeNet net, int32_t avoid_enemy_units);
// The player's connections recomputed: by roads (searched anew where
// `by_roads`, of every city or of `city` alone), by air and by sea (keeping
// off tiles enemies' units hold where `avoid_enemy_units`).
void recompute_player_connections(rc::Cpu& c, TradeNet net, int32_t player, bool by_roads, bool avoid_enemy_units,
                                  int32_t city);
// Cities a and b (slots of the city list) joined for the player, and every
// city joined to either joined to the others.
void join_connections(rc::Cpu& c, TradeNet net, int32_t player, int32_t a, int32_t b);
// A road built or removed at (x, y): each player's cities that the tile's
// roads reach brought up to date, then the resources.
void road_changed(rc::Cpu& c, TradeNet net, int32_t x, int32_t y);
// The resources of the players' cities and their trades made anew from the
// tiles whose resources their roads reach, and unless `quiet` the screen
// player told of its first luxury and strategic resource reached.
void recompute_resources(rc::Cpu& c, TradeNet net, bool quiet);
// The resource `good` that the player's city `city` reaches: given to the
// player's cities joined to it and, by its capital, traded or kept.
void connect_resource(rc::Cpu& c, TradeNet net, int32_t good, int32_t player, int32_t city);

// A city gone (civ3/game/city_raze.cpp): the connections of each player in
// the game, and of `player`, that is not at war with `player` recomputed
// without the city, then the resources.
void remove_city(rc::Cpu& c, TradeNet net, int32_t city, int32_t player);
// A city added (civ3/game/city_raze.cpp): each player's connections from it
// recomputed, then the resources.
void add_city(rc::Cpu& c, TradeNet net, City city);

} // namespace trade_net

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::trade_net::connected, trade_net_connected);
CIV3_NATIVE(thiscall, civ3::trade_net::movement_cost, trade_net_movement_cost);
CIV3_NATIVE(thiscall, civ3::trade_net::set_unit_path, trade_net_set_unit_path);
CIV3_NATIVE(thiscall, civ3::trade_net::back_direction, trade_net_back_direction);
CIV3_NATIVE(thiscall, civ3::trade_net::remove_city, trade_net_remove_city);
CIV3_NATIVE(thiscall, civ3::trade_net::add_city, trade_net_add_city);
CIV3_NATIVE(thiscall, civ3::trade_net::free_arrays, trade_net_free_arrays);
CIV3_NATIVE(thiscall, civ3::trade_net::scalar_deleting_destructor, trade_net_scalar_deleting_destructor);
CIV3_NATIVE(thiscall, civ3::trade_net::set_up, trade_net_set_up);
CIV3_NATIVE(thiscall, civ3::trade_net::road_changed, trade_net_road_changed);
CIV3_NATIVE(thiscall, civ3::trade_net::join_connections, trade_net_join_connections);
CIV3_NATIVE(thiscall, civ3::trade_net::recompute_resources, trade_net_recompute_resources);
CIV3_NATIVE(thiscall, civ3::trade_net::connect_resource, trade_net_connect_resource);
CIV3_NATIVE(thiscall, civ3::trade_net::tile_connected, trade_net_tile_connected);
CIV3_NATIVE(thiscall, civ3::trade_net::recompute_city_connections, trade_net_recompute_city_connections);
CIV3_NATIVE(thiscall, civ3::trade_net::recompute_player_connections, trade_net_recompute_player_connections);
CIV3_NATIVE(thiscall, civ3::trade_net::path_finder_scalar_deleting_destructor, path_finder_scalar_deleting_destructor);

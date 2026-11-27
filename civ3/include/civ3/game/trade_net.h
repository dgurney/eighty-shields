// Trade network and pathfinding state (0x00b72888).
#pragma once

#include "civ3/game/city.h"
#include "civ3/game/unit.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct PathFinder;

// Per-tile search step and priority-frontier node (0x10 bytes).
struct PathStepLayout {
	uint32_t flags;                    // 0x0, PathStep::Flags + moves left in bits 16..23
	uint32_t cost;                     // 0x4, step cost in high 16 bits, penalties in low 16 bits
	uint32_t estimate;                 // 0x8, cost + heuristic (frontier sort key)
	uint16_t link;                     // 0xc, tile->frontier prev or frontier->tile index
	uint16_t next;                     // 0xe, next frontier node index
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
		moves_shift = 16,              // moves left (8 bits)
		back_shift = 24,               // parent direction - 1 (3 bits)
		in_frontier = 1u << 30,
		reached = 1u << 31,
	};
	uint8_t moves_left() const { return static_cast<uint8_t>(flags() >> moves_shift); }

	static constexpr uint32_t size = sizeof(PathStepLayout);
};

struct TradeNetLayout {
	vptr vtable;                       // 0x00
	int32_t map_width;                 // 0x04
	int32_t key_x;                     // 0x08, cached keep_arrays search key
	int32_t key_y;                     // 0x0c
	gaddr<Unit> key_unit;              // 0x10
	int32_t key_player;                // 0x14
	uint32_t key_flags;                // 0x18
	gaddr<int32_t> per_tile;           // 0x1c, per-tile visit counts
	gaddr<PathStep> kept_steps;        // 0x20, cached search arrays (keep_arrays)
	gaddr<PathStep> kept_frontier;     // 0x24
	int32_t kept_count;                // 0x28
	gaddr<PathStep> steps;             // 0x2c, scratch search arrays
	gaddr<PathStep> frontier;          // 0x30
	int32_t count;                     // 0x34
	int32_t connections[512][512];     // 0x38, [city_a][city_b] player bitmask
};
struct TradeNet : View<TradeNet, TradeNetLayout> {
	using View::View;
	CIV3_FIELDS(vtable, map_width, key_x, key_y, key_unit, key_player, key_flags, per_tile, kept_steps,
	            kept_frontier, kept_count, steps, frontier, count, connections)
};

CIV3_GLOBAL(the_trade_net, trade_net, TradeNet);

namespace trade_net {

bool connected(TradeNet net, City a, City b, int32_t player);

enum PathFlag : uint32_t {
	keep_arrays = 0x1,         // reuse cached search arrays when key matches
	by_terrain = 0x2,          // use terrain cost without AI penalties
	roads_only = 0x4,          // traverse usable roads at zero cost; marks connected_city
	sea_trade = 0x8,           // sea trade route over explored tiles
	irrigable = 0x10,          // city or terrain with irrigation bonus
	own_ground = 0x20,         // avoid foreign territory without RoP
	no_war_ground = 0x40,      // avoid enemy territory
	may_attack = 0x80,         // allow entering occupied tiles to attack
	new_path = 0x100,          // write resulting steps into the unit's path
	near_enemies = 0x200,      // allow undefended units near feared enemies
	liked_ground = 0x400,      // avoid territory of players with threats > 0
	away_from_enemies = 0x800,
	no_war_units = 0x1000,     // avoid tiles held by enemy units
	unknown_capped = 0x2000,   // cap cost on unexplored tiles
	terrain_only = 0x80000000, // terrain cost only, ignoring unit/player rules
};

int32_t movement_cost(TradeNet net, int32_t x, int32_t y, int32_t to_x, int32_t to_y, Unit u, int32_t player, uint32_t flags, int32_t direction, gaddr<PathStep> steps);
// Returns first step direction (1..8, or 0 if unreachable) and writes cost to length.
int32_t set_unit_path(TradeNet net, int32_t x, int32_t y, int32_t to_x, int32_t to_y, Unit u, int32_t player, uint32_t flags, gaddr<int32_t> length);

void free_arrays(TradeNet net);
TradeNet scalar_deleting_destructor(TradeNet net, uint32_t flags);
PathFinder path_finder_scalar_deleting_destructor(PathFinder finder, uint32_t flags);
// 0x00581330
int32_t back_direction(TradeNet net, int32_t x, int32_t y, uint8_t kept);

void set_up(TradeNet net);
bool tile_connected(TradeNet net, City city, int32_t x, int32_t y);
void recompute_city_connections(TradeNet net, int32_t avoid_enemy_units);
void recompute_player_connections(TradeNet net, int32_t player, bool by_roads, bool avoid_enemy_units, int32_t city);
void join_connections(TradeNet net, int32_t player, int32_t a, int32_t b);
void road_changed(TradeNet net, int32_t x, int32_t y);
void recompute_resources(TradeNet net, bool quiet);
void connect_resource(TradeNet net, int32_t good, int32_t player, int32_t city);

void remove_city(TradeNet net, int32_t city, int32_t player);
void add_city(TradeNet net, City city);

} // namespace trade_net

} // namespace civ3

// The trade network (C3X's Trade_Net): the path search's state and the
// cities' connections, a static object of 0x100038 bytes (Steam 0x00b950a8,
// GOG 0x00b72888). Its set-up (Steam 0x0058bf30, GOG 0x0057f210) gives it
// five arrays by the map's tile count, and the path search (Steam 0x0058d270)
// keeps two pairs of them: with flag 1 it remembers the search's key (the
// start, the unit, the player and the flags) and starts again from the
// arrays when the next search has the same key, without, it clears the other
// pair first.
#pragma once

#include "civ3/game/city.h"
#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// What the path search knows of a tile, 0x10 bytes; C3X's names but for
// the fields it leaves unnamed.
struct PathStepLayout {
	int16_t unknown_0;                 // 0x0
	uint8_t moves_left;                // 0x2
	uint8_t direction;                 // 0x3
	int16_t unknown_4;                 // 0x4
	int16_t moves;                     // 0x6
	int16_t unknown_8;                 // 0x8
	int16_t unknown_a;                 // 0xa
	int16_t tile;                      // 0xc, its index
	int16_t neighbour;                 // 0xe
};
static_assert(offsetof(PathStepLayout, moves_left) == 0x2);
static_assert(offsetof(PathStepLayout, moves) == 0x6);
static_assert(offsetof(PathStepLayout, tile) == 0xc);
static_assert(offsetof(PathStepLayout, neighbour) == 0xe);
static_assert(sizeof(PathStepLayout) == 0x10);

struct PathStep : View<PathStep, PathStepLayout> {
	using View::View;
	CIV3_FIELDS(unknown_0, moves_left, direction, unknown_4, moves, unknown_8, unknown_a, tile, neighbour)
};

struct TradeNetLayout {
	uint32_t vtable;                   // 0x00
	int32_t map_width;                 // 0x04
	int32_t key_x;                     // 0x08, the last search with flag 1's start, -1 from the set-up
	int32_t key_y;                     // 0x0c
	uint32_t key_unit;                 // 0x10, its unit's address, or 0
	int32_t key_player;                // 0x14
	uint32_t key_flags;                // 0x18
	gaddr<int32_t> per_tile;           // 0x1c, one per tile: a moving unit's visits to each
	gaddr<PathStep> kept_steps;        // 0x20, one per tile: the searches with flag 1
	gaddr<PathStep> kept_frontier;     // 0x24, one per tile
	int32_t kept_count;                // 0x28, 0 until a search with flag 1 clears the pair
	gaddr<PathStep> steps;             // 0x2c, one per tile: the other searches'
	gaddr<PathStep> frontier;          // 0x30, one per tile
	int32_t count;                     // 0x34, 0 until a search without flag 1 clears the pair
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

namespace trade_net {

// Whether two cities are connected for a player, or for -1 for either city's
// owner. A city is connected to itself, and none to no city.
bool connected(rc::Cpu& c, TradeNet net, City a, City b, int32_t player);

} // namespace trade_net

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::trade_net::connected, trade_net_connected);

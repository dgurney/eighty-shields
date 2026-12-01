#pragma once

#include "civ3/engine/animation.h"
#include "civ3/exe_names.h"
#include "civ3/classes.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/by_value.h"

// Animated effect on a tile (volcano smoke/lava), linked in globals::tile_effects.
namespace civ3 {

struct TileEffect {
	int32_t x;                         // 0x000
	int32_t y;                         // 0x004
	int32_t kind;                      // 0x008, effect art kind
	Animation animation;        // 0x00c
	int32_t unknown_194;               // 0x194
	struct TileEffect* next;     // 0x198
	struct TileEffect* prev;     // 0x19c
	uint8_t random_start;              // 0x1a0
	uint8_t pad0[3];
	CIV3_FIELDS(x, y, kind, animation, unknown_194, next, prev, random_start)
	// Its construction is its animation's, the rest left as the heap has
	// it; its destructor (0x004efb60) is its animation's too.
};

} // namespace civ3


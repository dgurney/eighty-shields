// An animated effect on a tile (smoke and lava over a volcano), 0x1a4
// bytes, which tile_start_effect makes with operator new and links at the
// end of the effects' list (globals::tile_effects); the animator's removal
// unlinks and deletes it (animator_remove_animation, 0x004efafe).
#pragma once

#include "civ3/engine/animation.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct TileEffectLayout {
	int32_t x;                         // 0x000, its tile's
	int32_t y;                         // 0x004
	int32_t kind;                      // 0x008, the effect's art (the kind effect_animation_load takes)
	embed<Animation> animation;        // 0x00c
	int32_t unknown_194;               // 0x194, 0 when made
	uint32_t next;                     // 0x198, the list's next effect, or 0
	uint32_t prev;                     // 0x19c, its previous one, or 0
	uint8_t random_start;              // 0x1a0, its animation started at a random frame
	uint8_t pad0[3];
};
static_assert(offsetof(TileEffectLayout, animation) == 0x00c);
static_assert(offsetof(TileEffectLayout, unknown_194) == 0x194);
static_assert(offsetof(TileEffectLayout, next) == 0x198);
static_assert(offsetof(TileEffectLayout, prev) == 0x19c);
static_assert(offsetof(TileEffectLayout, random_start) == 0x1a0);
static_assert(sizeof(TileEffectLayout) == 0x1a4);

struct TileEffect : View<TileEffect, TileEffectLayout> {
	using View::View;
	CIV3_FIELDS(x, y, kind, animation, unknown_194, next, prev, random_start)
};

CIV3_GLOBAL(first_tile_effect, tile_effects, gaddr<TileEffect>);

} // namespace civ3

#pragma once

#include "civ3/engine/animation.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/native.h"

// Animated effect on a tile (volcano smoke/lava), linked in globals::tile_effects.
namespace civ3 {

struct TileEffectLayout {
	int32_t x;                         // 0x000
	int32_t y;                         // 0x004
	int32_t kind;                      // 0x008, effect art kind
	embed<Animation> animation;        // 0x00c
	int32_t unknown_194;               // 0x194
	gaddr<struct TileEffect> next;     // 0x198
	gaddr<struct TileEffect> prev;     // 0x19c
	uint8_t random_start;              // 0x1a0
	uint8_t pad0[3];
};
struct TileEffect : View<TileEffect, TileEffectLayout> {
	using View::View;
	CIV3_FIELDS(x, y, kind, animation, unknown_194, next, prev, random_start)
};

CIV3_GLOBAL(first_tile_effect, tile_effects, gaddr<TileEffect>);

} // namespace civ3

namespace civ3::engine {
uint32_t tile_effect_destruct(TileEffect);
} // namespace civ3::engine

namespace civ3::game {

gaddr<int32_t> lava_at(civ3::biq::IntVector v, uint32_t i);

} // namespace civ3::game

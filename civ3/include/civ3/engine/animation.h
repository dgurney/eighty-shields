// The animation of a unit or a city on the map (docs/re/units.md, "The
// animation"): an object of the engine's of 0x188 bytes, which units hold at
// 0x27c and cities at 0x3bc. Its constructor (Steam 0x00402720, GOG
// 0x00402270) is recompiled; its fields are not declared yet.
#pragma once

#include "civ3/view.h"

namespace civ3 {

struct AnimationLayout {
	uint32_t vtable;                   // 0x000, Steam 0x006824b4, GOG 0x00665444
	uint8_t pad0[0x188 - 0x004];
};
static_assert(sizeof(AnimationLayout) == 0x188);

struct Animation : View<Animation, AnimationLayout> {
	using View::View;
	CIV3_FIELDS(vtable)
};

} // namespace civ3

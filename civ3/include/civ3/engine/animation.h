// The animation of a unit or a city on the map (docs/re/units.md, "The
// animation"): an object of the engine's of 0x188 bytes, which units hold at
// 0x27c and cities at 0x3bc. Its constructor (Steam 0x00402720, GOG
// 0x00402270) is recompiled; only the fields that hand-written code reads
// or writes are declared, those of the zone of control's animation
// (docs/re/combat.md, "Zones of control").
#pragma once

#include "civ3/view.h"

namespace civ3 {

struct AnimationLayout {
	uint32_t vtable;                   // 0x000, Steam 0x006824b4, GOG 0x00665444
	uint32_t summary_vtable;           // 0x004, of an object of its own (C3X's AnimationSummary)
	int32_t direction;                 // 0x008, neighbor_offset's 1 to 8, where it faces [C3X's name]
	int32_t queued_kind;               // 0x00c, the next Animation::Kind to play [C3X's name]
	uint8_t pad0[0x0e4 - 0x010];
	gaddr<void> info;                  // 0x0e4, the unit's art (C3X's Animation_Info): its 0x13c, a table of its kinds' animations
	uint8_t pad1[0x111 - 0x0e8];
	uint8_t unknown_111;               // 0x111, the zone of control animates only a unit with it set
	uint8_t pad2[0x188 - 0x112];
};
static_assert(offsetof(AnimationLayout, summary_vtable) == 0x004);
static_assert(offsetof(AnimationLayout, direction) == 0x008);
static_assert(offsetof(AnimationLayout, queued_kind) == 0x00c);
static_assert(offsetof(AnimationLayout, info) == 0x0e4);
static_assert(offsetof(AnimationLayout, unknown_111) == 0x111);
static_assert(sizeof(AnimationLayout) == 0x188);

struct Animation : View<Animation, AnimationLayout> {
	using View::View;
	CIV3_FIELDS(vtable, summary_vtable, direction, queued_kind, info, unknown_111)

	// The kinds of animation, by C3X's AnimationType, of those the code plays.
	enum Kind : int32_t {
		idle = 1,     // C3X's AT_DEFAULT
		attack = 3,   // AT_ATTACK1
		fortify = 7,  // AT_FORTIFY
	};
};

} // namespace civ3

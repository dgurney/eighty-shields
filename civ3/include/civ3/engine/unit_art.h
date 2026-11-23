// The units' art (globals::unit_art, 0x0073da40, C3X's Units_Image_Data):
// the palettes of the players' colours, the step's seconds, and the unit
// types' arts it has loaded (civ3/engine/unit_art.cpp), each of which the
// animations that show it hold (UnitTypeArt::users); an art no animation
// holds goes to the released list, which frees it after ten refreshes unless
// an animation takes it again first.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/game/replay.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct UnitArtLayout {
	uint32_t vtable;                   // 0x00, 0x0066550c
	gaddr<Palette> palettes[32];       // 0x04, by colour scheme, which unit_art_load_palettes makes
	float step;                        // 0x84, the seconds of the last step (animations_step), at most 0.5
	float default_step;                // 0x88, 0.033, for a longer one [guess: a frame's time, a 30th of a second]
	uint8_t released_allocator;        // 0x8c, an empty class's byte (std::list's allocator), which nothing reads
	uint8_t pad8c[3];
	gaddr<ListNode> released;          // 0x90, the list's head: the arts no animation holds
	uint32_t released_count;           // 0x94
	uint8_t loaded_allocator;          // 0x98
	uint8_t pad98[3];
	gaddr<ListNode> loaded;            // 0x9c, the arts loaded, which it owns
	uint32_t loaded_count;             // 0xa0
};
static_assert(offsetof(UnitArtLayout, palettes) == 0x04);
static_assert(offsetof(UnitArtLayout, step) == 0x84);
static_assert(offsetof(UnitArtLayout, default_step) == 0x88);
static_assert(offsetof(UnitArtLayout, released_allocator) == 0x8c);
static_assert(offsetof(UnitArtLayout, released) == 0x90);
static_assert(offsetof(UnitArtLayout, released_count) == 0x94);
static_assert(offsetof(UnitArtLayout, loaded_allocator) == 0x98);
static_assert(offsetof(UnitArtLayout, loaded) == 0x9c);
static_assert(offsetof(UnitArtLayout, loaded_count) == 0xa0);
static_assert(sizeof(UnitArtLayout) == 0xa4);

struct UnitArt : View<UnitArt, UnitArtLayout> {
	using View::View;
	CIV3_FIELDS(vtable, palettes, step, default_step, released_allocator, released, released_count, loaded_allocator,
	            loaded, loaded_count)
};

} // namespace civ3

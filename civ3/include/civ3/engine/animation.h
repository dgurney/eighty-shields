// The animation of a unit or a city on the map: an object of the engine's of
// 0x188 bytes, which units hold at 0x27c and cities at 0x3bc. Its constructor
// (0x00402270) is recompiled; only the fields that hand-written code reads or
// writes are declared, those of the zone of control's animation.
#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

struct AnimationLayout {
	uint32_t vtable;                   // 0x000, 0x00665444
	uint32_t summary_vtable;           // 0x004, of an object of its own (C3X's AnimationSummary)
	int32_t direction;                 // 0x008, neighbor_offset's 1 to 8, where it faces [C3X's name]
	int32_t queued_kind;               // 0x00c, the next Animation::Kind to play [C3X's name]
	int32_t tile_x;                    // 0x010, a free effect's tile, used by SDI
	int32_t tile_y;                    // 0x014
	int32_t x;                         // 0x018, where it is drawn, in the map's pixels: the tile's x * 64 + 64
	int32_t y;                         // 0x01c, the tile's y * 32 + 32
	int32_t unknown_20;                // 0x020, a direction the camp's capture faces it in [guess]
	int32_t kind;                      // 0x024, the Animation::Kind it plays [C3X's AnimationType]
	int32_t to_x;                      // 0x028, the same as x and y where a move puts it [guess: where it goes]
	int32_t to_y;                      // 0x02c
	uint8_t pad3[0x0e4 - 0x030];
	gaddr<void> info;                  // 0x0e4, the unit's art (C3X's Animation_Info): its 0x13c, a table of its kinds' animations
	uint8_t pad8[0x0fc - 0x0e8];
	int32_t frame;                     // 0x0fc, the frame it shows [likely]: a tile effect's random start draws it
	uint8_t pad1[0x111 - 0x100];
	uint8_t unknown_111;               // 0x111, the zone of control animates only a unit with it set
	uint8_t pad6[0x12c - 0x112];
	int32_t unknown_12c;               // 0x12c, 0 from the animator's reset at a load
	uint8_t pad7[0x134 - 0x130];
	gaddr<void> object;                // 0x134, the unit that holds it: 0 from the constructor, set as a unit is made (0x00569a06) and as a load places it
	uint8_t pad2[0x184 - 0x138];
	uint8_t unknown_184;               // 0x184, cleared after SDI's destruction animation
	uint8_t pad5;
	uint8_t unknown_186;               // 0x186, set while the step animates [guess]
	uint8_t pad4[0x188 - 0x187];
};
static_assert(offsetof(AnimationLayout, summary_vtable) == 0x004);
static_assert(offsetof(AnimationLayout, direction) == 0x008);
static_assert(offsetof(AnimationLayout, tile_x) == 0x010);
static_assert(offsetof(AnimationLayout, tile_y) == 0x014);
static_assert(offsetof(AnimationLayout, queued_kind) == 0x00c);
static_assert(offsetof(AnimationLayout, x) == 0x018);
static_assert(offsetof(AnimationLayout, to_x) == 0x028);
static_assert(offsetof(AnimationLayout, to_y) == 0x02c);
static_assert(offsetof(AnimationLayout, info) == 0x0e4);
static_assert(offsetof(AnimationLayout, frame) == 0x0fc);
static_assert(offsetof(AnimationLayout, unknown_186) == 0x186);
static_assert(offsetof(AnimationLayout, unknown_184) == 0x184);
static_assert(offsetof(AnimationLayout, unknown_111) == 0x111);
static_assert(offsetof(AnimationLayout, unknown_12c) == 0x12c);
static_assert(offsetof(AnimationLayout, object) == 0x134);
static_assert(sizeof(AnimationLayout) == 0x188);

struct Animation : View<Animation, AnimationLayout> {
	using View::View;
	CIV3_FIELDS(vtable, summary_vtable, direction, queued_kind, tile_x, tile_y, x, y, unknown_20, kind, to_x, to_y, info, frame,
	            unknown_111, unknown_12c, object, unknown_184, unknown_186)

	// The kinds of animation, by C3X's AnimationType, of those the code plays.
	enum Kind : int32_t {
		idle = 1,     // C3X's AT_DEFAULT
		attack = 3,   // AT_ATTACK1
		death = 6,    // AT_DEATH
		fortify = 7,  // AT_FORTIFY
	};

	// Its FLC player, whose sprite is its frame (0x004e45e0 draws it).
	static constexpr uint32_t flc_at = 0x58;
};

namespace animations {

// Where it goes (0x00403a70): to_x and to_y of the map's pixels at (x, y),
// as animation_set_position puts x and y: 64 and 32 more.
void set_target(rc::Cpu& c, Animation self, int32_t x, int32_t y);

// Its art's value of `kind` (0x004058b0): the element of the art's array at
// 0x1e4, unchecked: the kind's FLC header's frames_per_direction, or 1, as
// the INI's reader adds them (0x00404ff3, 0x00404db6).
int32_t info_frame_count(rc::Cpu& c, uint32_t info, int32_t kind);

// The units' art's load (unit_art_load_animation) of an effect's animation
// of `kind` into `animation` (0x004069e0), a city's or a tile's effect's:
// 1 disorder, 2 fireworks, 3 to 6 the hits, 7 a miss, 8 a miss on water,
// 9 smoulder, 10 an eruption, 11 plague; nothing for another, which
// returns kind - 1.
uint32_t load_effect(rc::Cpu& c, uint32_t art, Animation animation, int32_t kind);

} // namespace animations

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::animations::set_target, animation_set_target);
CIV3_NATIVE(thiscall, civ3::animations::info_frame_count, animation_info_frame_count);
CIV3_NATIVE(thiscall, civ3::animations::load_effect, effect_animation_load);

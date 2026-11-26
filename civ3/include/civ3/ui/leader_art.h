// A leader's animated head (vtable 0x0066a630), as the diplomacy screen
// (its 0x1bf4) and the player setup screen show it: a civilization's two
// animations of an era, one played forward and one backward, of which it
// shows a frame by the leader's mood and sways around it.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct LeaderArtLayout {
	vptr vtable;                       // 0x000, slot 0 the deleting destructor
	embed<Surface> surface;            // 0x004, which nothing draws to
	embed<Flc> forward;                // 0x2bc, the animation towards its last frame
	embed<FlcPlayer> forward_player;   // 0x340, which decodes its frames
	embed<Flc> backward;               // 0x384, the same frames in the other order
	embed<FlcPlayer> backward_player;  // 0x408
	uint32_t elapsed;                  // 0x44c, the milliseconds since the last step
	// The frames the head sways between, around the mood's frame.
	int32_t low;                       // 0x450
	int32_t high;                      // 0x454
	int32_t pending_mood;              // 0x458, the mood to go back to after a reaction, or -1
	uint8_t reacting;                  // 0x45c, a reaction asked for, until the head next rests
	uint8_t pad0[3];
	int32_t hold;                      // 0x460, the rests left before it goes back to `pending_mood`, or -1
	int32_t target;                    // 0x464, the frame it moves to
	int32_t frame;                     // 0x468, the frame shown
	uint8_t forward_shown;             // 0x46c, the forward animation's sprite is the one to draw
	uint8_t pad1[3];
	int32_t frame_count;               // 0x470
};
static_assert(offsetof(LeaderArtLayout, surface) == 0x004);
static_assert(offsetof(LeaderArtLayout, forward) == 0x2bc);
static_assert(offsetof(LeaderArtLayout, forward_player) == 0x340);
static_assert(offsetof(LeaderArtLayout, backward) == 0x384);
static_assert(offsetof(LeaderArtLayout, backward_player) == 0x408);
static_assert(offsetof(LeaderArtLayout, elapsed) == 0x44c);
static_assert(offsetof(LeaderArtLayout, low) == 0x450);
static_assert(offsetof(LeaderArtLayout, high) == 0x454);
static_assert(offsetof(LeaderArtLayout, pending_mood) == 0x458);
static_assert(offsetof(LeaderArtLayout, reacting) == 0x45c);
static_assert(offsetof(LeaderArtLayout, hold) == 0x460);
static_assert(offsetof(LeaderArtLayout, target) == 0x464);
static_assert(offsetof(LeaderArtLayout, frame) == 0x468);
static_assert(offsetof(LeaderArtLayout, forward_shown) == 0x46c);
static_assert(offsetof(LeaderArtLayout, frame_count) == 0x470);
static_assert(sizeof(LeaderArtLayout) == 0x474);

struct LeaderArt : View<LeaderArt, LeaderArtLayout> {
	using View::View;
	CIV3_FIELDS(vtable, surface, forward, forward_player, backward, backward_player, elapsed, low, high, pending_mood,
	            reacting, hold, target, frame, forward_shown, frame_count)
};

namespace ui {

// The constructor (0x004c8050): its surface, animations and their players
// constructed.
LeaderArt leader_art_construct(rc::Cpu& c, LeaderArt self);
// The deleting destructor (0x004c80d0), the vtable's slot 0.
LeaderArt leader_art_delete(rc::Cpu& c, LeaderArt self, int32_t flags);
// The destructor (0x004c80f0): the players and animations, the backward
// ones first, then the surface.
void leader_art_destruct(rc::Cpu& c, LeaderArt self);
// A leader's two animations opened (0x004c8220) and the head put at the
// middle frame, facing forward, both players showing it: `who` is a
// civilization if `is_civilization`, else a player, whose civilization and
// era pick the files; `era` other than -1 picks the era's files of the
// civilization `who`.
int32_t leader_art_load(rc::Cpu& c, LeaderArt self, int32_t who, bool is_civilization, int32_t era);
// The head moved on by the time since `since` and drawn to `surface`
// (0x004c8400); it returns the time now, for the next call.
uint32_t leader_art_draw(rc::Cpu& c, LeaderArt self, uint32_t since, Surface surface);
// The names of a leader's forward and backward animations (0x004c8470),
// in the RACE record, by leader_art_load's arguments.
int32_t leader_art_files(rc::Cpu& c, LeaderArt self, gaddr<gaddr<char>> forward, gaddr<gaddr<char>> backward, int32_t who,
                         bool is_civilization, int32_t era);
// The time since the last step forgotten (0x004c8590).
int32_t leader_art_reset(rc::Cpu& c, LeaderArt self);
// `ms` more passed (0x004c85a0): once more than a step's time has (100,
// or 50 while the target is over 10 frames away), a step. A head at its
// target first counts down a reaction's hold and goes back to the pending
// mood, then picks a new target by a random draw: from an end of its sway
// to around the middle, else to either end. Then the frame moves one
// towards the target and its side's player decodes it.
int32_t leader_art_advance(rc::Cpu& c, LeaderArt self, int32_t ms);
// The head's mood (0x004c8880), 0 to 100: its target is the frame as far
// from the last as the mood is from 0 (kept 4% from either end), and it
// sways up to 5 frames around it.
void leader_art_set_mood(rc::Cpu& c, LeaderArt self, int32_t mood);
// Both animations closed (0x004c8980).
void leader_art_close(rc::Cpu& c, LeaderArt self);
// A reaction (0x004c89a0, 0x004c8ad0), unless one is under way: the
// target moved a tenth of the animation towards its start (the mood up)
// or its end (down), to go back to where it was after four rests.
void leader_art_mood_up(rc::Cpu& c, LeaderArt self);
void leader_art_mood_down(rc::Cpu& c, LeaderArt self);
// The frame the head may rest at for `frame` (0x004c8c00): `frame`, but
// the nearest outside for one in the stretches 5 to 15, 15 to 25, 75 to 85
// and 95 to 105 [guess: where the expression changes].
int32_t leader_art_rest_frame(rc::Cpu& c, LeaderArt self, int32_t frame);
// The sway's ends (0x004c8d10, 0x004c8d40): the low one not below 0,
// the high one not past the last frame, each moving the other where they
// would cross.
void leader_art_set_low(rc::Cpu& c, LeaderArt self, int32_t frame);
void leader_art_set_high(rc::Cpu& c, LeaderArt self, int32_t frame);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::leader_art_construct, leader_art_construct);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_delete, leader_art_delete);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_destruct, leader_art_destruct);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_load, leader_art_load);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_draw, leader_art_draw);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_files, leader_art_files);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_reset, leader_art_reset);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_advance, leader_art_advance);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_set_mood, leader_art_set_mood);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_close, leader_art_close);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_mood_up, leader_art_mood_up);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_mood_down, leader_art_mood_down);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_rest_frame, leader_art_rest_frame);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_set_low, leader_art_set_low);
CIV3_NATIVE(thiscall, civ3::ui::leader_art_set_high, leader_art_set_high);

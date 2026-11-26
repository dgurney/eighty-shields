// The animation of a unit or a city on the map: an object of the engine's of
// 0x188 bytes, which units hold at 0x27c and cities at 0x3bc
// (civ3/engine/animation.cpp): its base (0x00 to 0x54, its summary at 4 and a
// list at 0x44), two FLC players, the unit type's art it plays (info) and
// the state of its step, and the sounds of its kinds.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/virtual.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {
struct UnitArt;
}

namespace civ3 {

struct AnimationLayout {
	vptr vtable;                       // 0x000, 0x00665444
	vptr summary_vtable;               // 0x004, of an object of its own (C3X's AnimationSummary)
	int32_t direction;                 // 0x008, neighbor_offset's 1 to 8, where it faces [C3X's name]
	int32_t queued_kind;               // 0x00c, the next Animation::Kind to play [C3X's name]
	int32_t tile_x;                    // 0x010, a free effect's tile, used by SDI
	int32_t tile_y;                    // 0x014
	int32_t x;                         // 0x018, where it is drawn, in the map's pixels: the tile's x * 64 + 64
	int32_t y;                         // 0x01c, the tile's y * 32 + 32
	int32_t unknown_20;                // 0x020, the direction its kind plays in, which a move's end sets to `direction`
	int32_t kind;                      // 0x024, the Animation::Kind it plays [C3X's AnimationType]
	int32_t to_x;                      // 0x028, the same as x and y where a move puts it [guess: where it goes]
	int32_t to_y;                      // 0x02c
	float summary_unknown_2c;          // 0x030, 0.5 from the summary's constructor
	int32_t base_unknown_34;           // 0x034, -1 from the base's constructor; unit_art_load_animation's 4th argument
	uint32_t base_unknown_38;          // 0x038, 0 from it
	uint32_t base_unknown_3c;          // 0x03c, 0 from it
	uint8_t base_unknown_40;           // 0x040, 1 from it
	uint8_t pad40[3];
	vptr list_vtable;                  // 0x044, animation_list_vtable: a list of dwords
	gaddr<uint32_t> list_array;        // 0x048, or null
	uint32_t list_capacity;            // 0x04c
	uint32_t list_count;               // 0x050
	uint32_t unknown_54;               // 0x054
	embed<FlcPlayer> player;              // 0x058, an FlcPlayer, which plays its kind's FLC
	embed<FlcPlayer> player2;             // 0x09c, another
	uint32_t unknown_e0;               // 0x0e0, 0 where its art is given
	gaddr<void> info;                  // 0x0e4, the unit's art (C3X's Animation_Info, AnimationInfoLayout), or null
	int32_t sound_id;                  // 0x0e8, -1, or what the art's sound gave as it played [guess]
	float pending;                     // 0x0ec, the seconds the step has still to play
	float frame_time;                  // 0x0f0, the seconds of its frame played
	float move_x;                      // 0x0f4, a move's seconds toward x [guess]
	float move_y;                      // 0x0f8, toward y [guess]
	int32_t frame;                     // 0x0fc, the frame it shows: a tile effect's random start draws it
	float frame_length;                // 0x100, the seconds of a frame of its kind, at its speed
	float speed;                       // 0x104, 1.0 from the constructor
	int32_t rest_kind;                 // 0x108, the kind it goes back to (2 from the constructor) [guess]
	uint32_t unknown_10c;              // 0x10c
	uint8_t holds_last_frame;          // 0x110, it stays at its kind's last frame (a death's, a fortification's)
	uint8_t holds_art;                 // 0x111, it holds one of its art's users (unit_art_load_animation); the zone of control animates only a unit with it set
	uint8_t pad111[2];
	int32_t last_kind;                 // 0x114, the kind and direction its step played last, and those that
	int32_t next_kind;                 // 0x118, unit_art_actions and unit_art_directions give after them
	int32_t last_direction;            // 0x11c
	int32_t next_direction;            // 0x120
	uint8_t unknown_124;               // 0x124, cleared by the step
	uint8_t restarted;                 // 0x125, its kind was set again to the one it played
	uint8_t started;                   // 0x126, set by a kind's start [guess]
	uint8_t pad126;
	int32_t race;                      // 0x128, its owner's race, which unit_art_load_animation sets
	int32_t unknown_12c;               // 0x12c, 0 from the animator's reset at a load
	float idle_countdown;              // 0x130, the seconds to an idle unit's next fidget: 90 to 190 [guess]
	gaddr<void> object;                // 0x134, the unit that holds it: 0 from the constructor, set as a unit is made (0x00569a06) and as a load places it
	gaddr<struct SoundProxy> sounds[19]; // 0x138, a sound of each kind, or null
	uint8_t unknown_184;               // 0x184, cleared after SDI's destruction animation
	uint8_t moving;                    // 0x185, set while it moves toward its target [guess]
	uint8_t unknown_186;               // 0x186, set while the step animates [guess]
	uint8_t pad4[0x188 - 0x187];
};
static_assert(offsetof(AnimationLayout, summary_vtable) == 0x004);
static_assert(offsetof(AnimationLayout, direction) == 0x008);
static_assert(offsetof(AnimationLayout, queued_kind) == 0x00c);
static_assert(offsetof(AnimationLayout, tile_x) == 0x010);
static_assert(offsetof(AnimationLayout, tile_y) == 0x014);
static_assert(offsetof(AnimationLayout, x) == 0x018);
static_assert(offsetof(AnimationLayout, unknown_20) == 0x020);
static_assert(offsetof(AnimationLayout, kind) == 0x024);
static_assert(offsetof(AnimationLayout, to_x) == 0x028);
static_assert(offsetof(AnimationLayout, to_y) == 0x02c);
static_assert(offsetof(AnimationLayout, summary_unknown_2c) == 0x030);
static_assert(offsetof(AnimationLayout, base_unknown_34) == 0x034);
static_assert(offsetof(AnimationLayout, base_unknown_40) == 0x040);
static_assert(offsetof(AnimationLayout, list_vtable) == 0x044);
static_assert(offsetof(AnimationLayout, list_count) == 0x050);
static_assert(offsetof(AnimationLayout, player) == 0x058);
static_assert(offsetof(AnimationLayout, player2) == 0x09c);
static_assert(offsetof(AnimationLayout, unknown_e0) == 0x0e0);
static_assert(offsetof(AnimationLayout, info) == 0x0e4);
static_assert(offsetof(AnimationLayout, sound_id) == 0x0e8);
static_assert(offsetof(AnimationLayout, pending) == 0x0ec);
static_assert(offsetof(AnimationLayout, frame) == 0x0fc);
static_assert(offsetof(AnimationLayout, frame_length) == 0x100);
static_assert(offsetof(AnimationLayout, speed) == 0x104);
static_assert(offsetof(AnimationLayout, rest_kind) == 0x108);
static_assert(offsetof(AnimationLayout, holds_last_frame) == 0x110);
static_assert(offsetof(AnimationLayout, holds_art) == 0x111);
static_assert(offsetof(AnimationLayout, last_kind) == 0x114);
static_assert(offsetof(AnimationLayout, next_direction) == 0x120);
static_assert(offsetof(AnimationLayout, unknown_124) == 0x124);
static_assert(offsetof(AnimationLayout, started) == 0x126);
static_assert(offsetof(AnimationLayout, race) == 0x128);
static_assert(offsetof(AnimationLayout, unknown_12c) == 0x12c);
static_assert(offsetof(AnimationLayout, idle_countdown) == 0x130);
static_assert(offsetof(AnimationLayout, object) == 0x134);
static_assert(offsetof(AnimationLayout, sounds) == 0x138);
static_assert(offsetof(AnimationLayout, unknown_184) == 0x184);
static_assert(offsetof(AnimationLayout, moving) == 0x185);
static_assert(offsetof(AnimationLayout, unknown_186) == 0x186);
static_assert(sizeof(AnimationLayout) == 0x188);

// A list of dwords of the engine's (dword_list_push's): a vtable of its own,
// its array, its capacity and its count, which the pushes grow from 20 by
// doubling.
struct DwordListLayout {
	vptr vtable;                       // 0x00
	gaddr<uint32_t> array;             // 0x04, or null
	uint32_t capacity;                 // 0x08
	uint32_t count;                    // 0x0c
};
static_assert(sizeof(DwordListLayout) == 0x10);

struct DwordList : View<DwordList, DwordListLayout> {
	using View::View;
	CIV3_FIELDS(vtable, array, capacity, count)
	CIV3_VIRTUAL(delete_with, 0, void(uint32_t))

	// The elements as what the list holds: pointers (an FLC or a sound of
	// each kind), floats or counts.
	template <class T> Array<proxy_t<T>, 0> items() const {
		return at_address<Array<proxy_t<T>, 0>>(array().get());
	}
};

// The animations' info (0x006654e8, C3X's Animation_Info's first part): what
// a unit type's art derives from.
struct AnimationInfoLayout {
	vptr vtable;                       // 0x00
	gaddr<int8_t> path;                // 0x04, the INI's path, or null; the destructor frees it
	uint32_t palette;                  // 0x08, the palette of the art's last FLC loaded (its own_palette)
	int32_t unknown_0c;                // 0x0c, -1 from the constructor
	int32_t width;                     // 0x10, a unit type's art's: the largest of its FLCs' frames (unit_type_art_finish)
	int32_t height;                    // 0x14
	int32_t trimmed_width;             // 0x18, the largest of their frames trimmed
	int32_t trimmed_height;            // 0x1c
	uint32_t unknown_20;               // 0x20, which slot 0x4c gives
	uint32_t unknown_24;               // 0x24, which slot 0x50 gives
};
static_assert(offsetof(AnimationInfoLayout, path) == 0x04);
static_assert(offsetof(AnimationInfoLayout, palette) == 0x08);
static_assert(offsetof(AnimationInfoLayout, unknown_0c) == 0x0c);
static_assert(offsetof(AnimationInfoLayout, unknown_24) == 0x24);
static_assert(sizeof(AnimationInfoLayout) == 0x28);

struct AnimationInfo : View<AnimationInfo, AnimationInfoLayout> {
	using View::View;
	CIV3_FIELDS(vtable, path, palette, unknown_0c, width, height, trimmed_width, trimmed_height, unknown_20, unknown_24)
};

// A unit type's art (0x006654ac, the rest of C3X's Animation_Info), which
// its INI's reader (its slot 8) fills: by Animation::Kind, an FLC each (or
// null), a second one each, and the sounds, their paths, the seconds of a
// frame and the frames; the FLCs loaded, which it owns, and the speeds and
// flags of the INI.
struct UnitTypeArtLayout {
	vptr vtable;                       // 0x000
	gaddr<int8_t> path;                // 0x004, AnimationInfoLayout's
	gaddr<Palette> palette;            // 0x008
	int32_t unknown_0c;                // 0x00c
	int32_t width;                     // 0x010, AnimationInfoLayout's
	int32_t height;                    // 0x014
	int32_t trimmed_width;             // 0x018
	int32_t trimmed_height;            // 0x01c
	uint32_t unknown_20;               // 0x020
	uint32_t unknown_24;               // 0x024
	char palette_path[0x104];          // 0x028, the INI's PALETTE, a file of the art's folder
	int32_t normal_speed;              // 0x12c, the INI's Normal Speed (100 if it has none)
	int32_t fast_speed;                // 0x130, Fast Speed (150), which a move's pace is divided by
	int32_t version;                   // 0x134, VERSION (0); 0 where the art owns its second FLCs too
	embed<DwordList> flcs;             // 0x138, an Flc each kind, or null
	embed<DwordList> flcs2;            // 0x148, another each kind, or null
	embed<DwordList> loaded;           // 0x158, the FLCs it loaded, which it owns
	embed<DwordList> loaded2;          // 0x168, their second ones, which it owns where version is 0
	embed<DwordList> sounds;           // 0x178, a sound each kind, or null
	gaddr<int8_t> sound_paths[19];     // 0x188, each kind's sound's path where it is not a WAV, or null
	embed<DwordList> frame_lengths;    // 0x1d4, floats: the seconds of a frame of each kind
	embed<DwordList> frame_counts;     // 0x1e4, each kind's frames a direction (1 without its FLC)
	uint32_t unknown_1f4[6];           // 0x1f4, 0 from the constructor and its reset
	int32_t users;                     // 0x20c, the animations that hold it (Animation::holds_art)
	int32_t release_countdown;         // 0x210, the units' art's refreshes left before it frees the art no animation holds
	int32_t show_launch;               // 0x214, the INI's ShowLaunch (1)
	int32_t show_drop;                 // 0x218, ShowDrop (1)
	int32_t show_attack_once;          // 0x21c, ShowAttackAnimOnce (0)
};
static_assert(offsetof(UnitTypeArtLayout, palette_path) == 0x028);
static_assert(offsetof(UnitTypeArtLayout, normal_speed) == 0x12c);
static_assert(offsetof(UnitTypeArtLayout, fast_speed) == 0x130);
static_assert(offsetof(UnitTypeArtLayout, version) == 0x134);
static_assert(offsetof(UnitTypeArtLayout, flcs) == 0x138);
static_assert(offsetof(UnitTypeArtLayout, flcs2) == 0x148);
static_assert(offsetof(UnitTypeArtLayout, loaded) == 0x158);
static_assert(offsetof(UnitTypeArtLayout, loaded2) == 0x168);
static_assert(offsetof(UnitTypeArtLayout, sounds) == 0x178);
static_assert(offsetof(UnitTypeArtLayout, sound_paths) == 0x188);
static_assert(offsetof(UnitTypeArtLayout, frame_lengths) == 0x1d4);
static_assert(offsetof(UnitTypeArtLayout, frame_counts) == 0x1e4);
static_assert(offsetof(UnitTypeArtLayout, unknown_1f4) == 0x1f4);
static_assert(offsetof(UnitTypeArtLayout, users) == 0x20c);
static_assert(offsetof(UnitTypeArtLayout, release_countdown) == 0x210);
static_assert(offsetof(UnitTypeArtLayout, show_launch) == 0x214);
static_assert(offsetof(UnitTypeArtLayout, show_drop) == 0x218);
static_assert(offsetof(UnitTypeArtLayout, show_attack_once) == 0x21c);
static_assert(sizeof(UnitTypeArtLayout) == 0x220);

struct UnitTypeArt : View<UnitTypeArt, UnitTypeArtLayout> {
	using View::View;
	CIV3_FIELDS(vtable, path, palette, unknown_0c, width, height, trimmed_width, trimmed_height, unknown_20, unknown_24, palette_path, normal_speed, fast_speed, version, flcs,
	            flcs2, loaded, loaded2, sounds, sound_paths, frame_lengths, frame_counts, unknown_1f4, users, release_countdown, show_launch,
	            show_drop, show_attack_once)
	AnimationInfo info() const { return as<AnimationInfo>(); }
	CIV3_VIRTUAL(delete_with, 0, void(uint32_t))
	CIV3_VIRTUAL(read_ini, 8, uint32_t(gaddr<const char>, uint32_t))
	CIV3_VIRTUAL(ini_path, 0x18, gaddr<const char>())
};

// The receiver of animation_complete (0x00403c70) and animation_arrive
// (0x00403ca0), at the second vtable word of an Animation.
struct AnimationSummaryLayout {
	vptr vtable;
	int32_t direction;
	int32_t queued_kind;
	int32_t tile_x;
	int32_t tile_y;
	int32_t x;
	int32_t y;
	int32_t playing_direction;
	int32_t kind;
	int32_t to_x;
	int32_t to_y;
	float unknown_2c;
};
static_assert(offsetof(AnimationSummaryLayout, x) ==
              offsetof(AnimationLayout, x) - offsetof(AnimationLayout, summary_vtable));
static_assert(offsetof(AnimationSummaryLayout, to_y) ==
              offsetof(AnimationLayout, to_y) - offsetof(AnimationLayout, summary_vtable));

static_assert(offsetof(AnimationSummaryLayout, unknown_2c) == 0x2c);

struct AnimationSummary : View<AnimationSummary, AnimationSummaryLayout> {
	using View::View;
	CIV3_FIELDS(vtable, direction, queued_kind, tile_x, tile_y, x, y, playing_direction, kind, to_x, to_y, unknown_2c)
};

struct Animation : View<Animation, AnimationLayout> {
	using View::View;
	CIV3_FIELDS(vtable, summary_vtable, direction, queued_kind, tile_x, tile_y, x, y, unknown_20, kind, to_x, to_y,
	            summary_unknown_2c, base_unknown_34, base_unknown_38, base_unknown_3c, base_unknown_40, list_vtable,
	            list_array, list_capacity, list_count, unknown_54, player, player2, unknown_e0, info, sound_id, pending, frame_time,
	            move_x, move_y, frame, frame_length, speed, rest_kind, unknown_10c, holds_last_frame, holds_art,
	            last_kind, next_kind, last_direction, next_direction, unknown_124, restarted, started, race,
	            unknown_12c, idle_countdown, object, sounds, unknown_184, moving, unknown_186)

	// The kinds of animation, by C3X's AnimationType, of those the code plays.
	enum Kind : int32_t {
		idle = 1,     // C3X's AT_DEFAULT
		attack = 3,   // AT_ATTACK1
		death = 6,    // AT_DEATH
		fortify = 7,  // AT_FORTIFY
	};

	// Its FLC players, the first's sprite its frame (0x004e45e0 draws it).
	static constexpr uint32_t flc_at = offsetof(AnimationLayout, player);
	static constexpr uint32_t flc2_at = offsetof(AnimationLayout, player2);
	// Its summary (animation_arrive's and animation_complete's `this`).
	static constexpr uint32_t summary_at = offsetof(AnimationLayout, summary_vtable);
	AnimationSummary summary() const { return civ3::cast<AnimationSummary>(summary_vtable()); }
	UnitTypeArt art() const { return at_address<UnitTypeArt>(info().get()); }
	Field<uint32_t> pending_bits() const { return civ3::cast<Field<uint32_t>>(pending()); }
	CIV3_VIRTUAL(update, 4, uint32_t(uint32_t))
};

namespace engine {

void animation_set_position(rc::Cpu& c, Animation animation, int32_t x, int32_t y);
bool animation_complete(rc::Cpu& c, AnimationSummary summary);
void animation_arrive(rc::Cpu& c, AnimationSummary summary);
uint32_t unit_type_art_has(rc::Cpu& c, UnitTypeArt art, uint32_t kind);
uint32_t unit_type_art_stop_sound(rc::Cpu& c, UnitTypeArt art, uint32_t kind, Animation animation);

} // namespace engine

namespace animations {

// Where it goes (0x00403a70): to_x and to_y of the map's pixels at (x, y),
// as animation_set_position puts x and y: 64 and 32 more.
void set_target(rc::Cpu& c, Animation self, int32_t x, int32_t y);

// Its art's value of `kind` (0x004058b0): the element of the art's array at
// 0x1e4, unchecked: the kind's FLC header's frames_per_direction, or 1, as
// the INI's reader adds them (0x00404ff3, 0x00404db6).
int32_t art_frame_count(rc::Cpu& c, gaddr<UnitTypeArt> info, int32_t kind);

// Its art's frame length of `kind` (0x004058c0): the float element of
// frame_lengths, returned as double in ST(0).
double art_frame_length(rc::Cpu& c, UnitTypeArt info, int32_t kind);

// The units' art's load (unit_art_load_animation) of an effect's animation
// of `kind` into `animation` (0x004069e0), a city's or a tile's effect's:
// 1 disorder, 2 fireworks, 3 to 6 the hits, 7 a miss, 8 a miss on water,
// 9 smoulder, 10 an eruption, 11 plague; nothing for another, which
// returns kind - 1.
uint32_t load_effect(rc::Cpu& c, UnitArt art, Animation animation, int32_t kind);

} // namespace animations

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::animations::set_target, animation_set_target);
CIV3_NATIVE(thiscall, civ3::animations::art_frame_count, unit_type_art_frame_count);
CIV3_NATIVE(thiscall, civ3::animations::art_frame_length, unit_type_art_frame_length);
CIV3_NATIVE(thiscall, civ3::animations::load_effect, effect_animation_load);

CIV3_NATIVE(thiscall, civ3::engine::animation_set_position, animation_set_position);
CIV3_NATIVE(thiscall, civ3::engine::animation_complete, animation_complete);
CIV3_NATIVE(thiscall, civ3::engine::animation_arrive, animation_arrive);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_has, unit_type_art_has);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_stop_sound, unit_type_art_stop_sound);

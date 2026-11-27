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
	vptr vtable;                       // 0x00, 0x0066550c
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
// Original UnitArtLayout.palettes = 0x04.
// Original UnitArtLayout.step = 0x84.
// Original UnitArtLayout.default_step = 0x88.
// Original UnitArtLayout.released_allocator = 0x8c.
// Original UnitArtLayout.released = 0x90.
// Original UnitArtLayout.released_count = 0x94.
// Original UnitArtLayout.loaded_allocator = 0x98.
// Original UnitArtLayout.loaded = 0x9c.
// Original UnitArtLayout.loaded_count = 0xa0.
// Original UnitArtLayout size = 0xa4.
struct UnitArt : View<UnitArt, UnitArtLayout> {
	using View::View;
	CIV3_FIELDS(vtable, palettes, step, default_step, released_allocator, released, released_count, loaded_allocator,
	            loaded, loaded_count)
	Field<uint32_t> step_bits() const { return civ3::cast<Field<uint32_t>>(step()); }
	Field<uint32_t> default_step_bits() const { return civ3::cast<Field<uint32_t>>(default_step()); }
};

struct DwordList;

CIV3_GLOBAL(the_unit_art, unit_art, UnitArt);
CIV3_GLOBAL_ALIAS(player_palettes, unit_art, the_unit_art(::civ3::GlobalMemory{}).native().palettes);
CIV3_GLOBAL(unit_art_actions, unit_art_actions, int32_t[19 * 9]);
CIV3_GLOBAL(unit_art_directions, unit_art_directions, int32_t[19 * 9]);
CIV3_GLOBAL(unit_art_mirror, unit_art_mirror, uint32_t[8]);
CIV3_GLOBAL(resource_shades, resource_shade, gaddr<uint16_t>);
CIV3_GLOBAL(unit_art_palette_list, unit_art_palettes, gaddr<DwordList>);
CIV3_GLOBAL(unit_art_sheet_list, unit_art_sheets, gaddr<DwordList>);

struct Animation;
struct Unit;


namespace engine {
void unit_art_destroy(rc::Cpu& c);

void unit_animation_release(rc::Cpu& c, UnitArt units, Animation animation);
void unit_art_load_animation(rc::Cpu& c, UnitArt units, gaddr<const char> path, Animation animation,
                             int32_t player, uint32_t flags, uint32_t unused, bool sounds);
uint32_t unit_set_worker_animation(rc::Cpu& c, UnitArt units, Unit unit, uint32_t job);
void unit_clear_worker_animation(rc::Cpu& c, UnitArt units, Unit unit);
void units_set_animations(rc::Cpu& c);

} // namespace engine
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::engine::unit_animation_release, unit_animation_release);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_load_animation, unit_art_load_animation);
CIV3_NATIVE(thiscall, civ3::engine::unit_set_worker_animation, unit_set_worker_animation);
CIV3_NATIVE(thiscall, civ3::engine::unit_clear_worker_animation, unit_clear_worker_animation);
CIV3_NATIVE(cdecl, civ3::engine::units_set_animations, units_set_animations);
CIV3_NATIVE(cdecl, civ3::engine::unit_art_destroy, unit_art_destroy);

#pragma once

#include "civ3/engine/flc.h"
#include "civ3/game/replay.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "civ3/engine/animation.h"
#include "civ3/game/unit.h"

// Global unit art manager (0x0073da40): player palettes, animation step timing, and
// loaded unit type arts (freed after ten refreshes with zero active animation users).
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
struct UnitArt : View<UnitArt, UnitArtLayout> {
	using View::View;
	CIV3_FIELDS(vtable, palettes, step, default_step, released_allocator, released, released_count, loaded_allocator,
	            loaded, loaded_count)
	Field<uint32_t> step_bits() const { return civ3::cast<Field<uint32_t>>(step()); }
	Field<uint32_t> default_step_bits() const { return civ3::cast<Field<uint32_t>>(default_step()); }
};

struct DwordList;

CIV3_GLOBAL(the_unit_art, unit_art, UnitArt);
CIV3_GLOBAL_ALIAS(player_palettes, unit_art, the_unit_art().native().palettes);
CIV3_GLOBAL(unit_art_actions, unit_art_actions, int32_t[19 * 9]);
CIV3_GLOBAL(unit_art_directions, unit_art_directions, int32_t[19 * 9]);
CIV3_GLOBAL(unit_art_mirror, unit_art_mirror, uint32_t[8]);
CIV3_GLOBAL(resource_shades, resource_shade, gaddr<uint16_t>);
CIV3_GLOBAL(unit_art_palette_list, unit_art_palettes, gaddr<DwordList>);
CIV3_GLOBAL(unit_art_sheet_list, unit_art_sheets, gaddr<DwordList>);

struct Animation;
struct Unit;

namespace engine {
void unit_art_destroy();

void unit_animation_release(UnitArt units, Animation animation);
void unit_art_load_animation(UnitArt units, gaddr<const char> path, Animation animation, int32_t player, uint32_t flags, uint32_t unused, bool sounds);
uint32_t unit_set_worker_animation(UnitArt units, Unit unit, uint32_t job);
void unit_clear_worker_animation(UnitArt units, Unit unit);
void units_set_animations();

} // namespace engine
} // namespace civ3

namespace civ3 { struct PointerVector; }

namespace civ3::engine {

civ3::AnimationInfo animation_info_construct(civ3::AnimationInfo info);
UnitTypeArt unit_type_art_construct(UnitTypeArt art);
uint32_t unit_type_art_reset(civ3::UnitTypeArt art);
void unit_type_art_destruct(civ3::UnitTypeArt art);
UnitTypeArt unit_type_art_delete(UnitTypeArt art, uint32_t flags);
uint32_t unit_type_art_load_flc(UnitTypeArt art, gaddr<const char> path, uint32_t flags);
uint32_t unit_type_art_read_ini(UnitTypeArt art, gaddr<const char> path, uint32_t flags);
DwordList unit_art_flcs_delete(DwordList list, uint32_t flags);
DwordList unit_art_sounds_delete(DwordList list, uint32_t flags);
DwordList unit_art_lengths_delete(DwordList list, uint32_t flags);
DwordList unit_art_counts_delete(DwordList list, uint32_t flags);
DwordList unit_art_names_delete(DwordList list, uint32_t flags);
civ3::UnitArt unit_art_construct(civ3::UnitArt art);
void unit_art_destruct(civ3::UnitArt art);
UnitArt unit_art_delete(UnitArt art, uint32_t flags);
uint32_t unit_art_release_lists();
uint32_t unit_art_free_shades();
void unit_art_refresh(civ3::UnitArt units);
void unit_refresh_art(civ3::UnitArt units, civ3::Unit u);
void animations_step(UnitArt units, uint32_t seconds_bits, gaddr<gaddr<Unit>> list,
                     int32_t count, PointerVector animations);
void player_fortify_unit_animations(int32_t player);
void player_reset_unit_animations(int32_t player);
uint32_t unit_type_art_finish(civ3::UnitTypeArt art);

} // namespace civ3::engine

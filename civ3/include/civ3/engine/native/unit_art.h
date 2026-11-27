#pragma once

#include "civ3/engine/animation.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/unit.h"
#include "civ3/guest/native.h"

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


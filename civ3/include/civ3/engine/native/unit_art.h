#pragma once

#include "civ3/engine/animation.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/unit.h"
#include "civ3/guest/native.h"

namespace civ3 { struct PointerVector; }

namespace civ3::engine {

civ3::AnimationInfo animation_info_construct(rc::Cpu& c, civ3::AnimationInfo info);
UnitTypeArt unit_type_art_construct(rc::Cpu& c, UnitTypeArt art);
uint32_t unit_type_art_reset(rc::Cpu& c, civ3::UnitTypeArt art);
void unit_type_art_destruct(rc::Cpu& c, civ3::UnitTypeArt art);
UnitTypeArt unit_type_art_delete(rc::Cpu& c, UnitTypeArt art, uint32_t flags);
uint32_t unit_type_art_load_flc(rc::Cpu& c, UnitTypeArt art, gaddr<const char> path, uint32_t flags);
uint32_t unit_type_art_read_ini(rc::Cpu& c, UnitTypeArt art, gaddr<const char> path, uint32_t flags);
DwordList unit_art_flcs_delete(rc::Cpu& c, DwordList list, uint32_t flags);
DwordList unit_art_sounds_delete(rc::Cpu& c, DwordList list, uint32_t flags);
DwordList unit_art_lengths_delete(rc::Cpu& c, DwordList list, uint32_t flags);
DwordList unit_art_counts_delete(rc::Cpu& c, DwordList list, uint32_t flags);
DwordList unit_art_names_delete(rc::Cpu& c, DwordList list, uint32_t flags);
civ3::UnitArt unit_art_construct(rc::Cpu& c, civ3::UnitArt art);
void unit_art_destruct(rc::Cpu& c, civ3::UnitArt art);
UnitArt unit_art_delete(rc::Cpu& c, UnitArt art, uint32_t flags);
uint32_t unit_art_release_lists(rc::Cpu& c);
uint32_t unit_art_free_shades(rc::Cpu& c);
void unit_art_refresh(rc::Cpu& c, civ3::UnitArt units);
void unit_refresh_art(rc::Cpu& c, civ3::UnitArt units, civ3::Unit u);
void animations_step(rc::Cpu& c, UnitArt units, uint32_t seconds_bits, gaddr<gaddr<Unit>> list,
                     int32_t count, PointerVector animations);
void player_fortify_unit_animations(rc::Cpu& c, int32_t player);
void player_reset_unit_animations(rc::Cpu& c, int32_t player);
uint32_t unit_type_art_finish(rc::Cpu& c, civ3::UnitTypeArt art);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::animation_info_construct, animation_info_construct);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_construct, unit_type_art_construct);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_reset, unit_type_art_reset);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_destruct, unit_type_art_destruct);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_delete, unit_type_art_delete);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_load_flc, unit_type_art_load_flc);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_read_ini, unit_type_art_read_ini);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_flcs_delete, unit_art_flcs_delete);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_sounds_delete, unit_art_sounds_delete);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_lengths_delete, unit_art_lengths_delete);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_counts_delete, unit_art_counts_delete);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_names_delete, unit_art_names_delete);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_construct, unit_art_construct);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_destruct, unit_art_destruct);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_delete, unit_art_delete);
CIV3_NATIVE(cdecl, civ3::engine::unit_art_release_lists, unit_art_release_lists);
CIV3_NATIVE(cdecl, civ3::engine::unit_art_free_shades, unit_art_free_shades);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_refresh, unit_art_refresh);
CIV3_NATIVE(thiscall, civ3::engine::unit_refresh_art, unit_refresh_art);
CIV3_NATIVE(thiscall, civ3::engine::animations_step, animations_step);
CIV3_NATIVE(cdecl, civ3::engine::player_fortify_unit_animations, player_fortify_unit_animations);
CIV3_NATIVE(cdecl, civ3::engine::player_reset_unit_animations, player_reset_unit_animations);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_finish, unit_type_art_finish);

#pragma once

#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/game/tile_effect.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::Animation animation_construct(rc::Cpu& c, civ3::Animation a);
void animation_destruct(rc::Cpu& c, civ3::Animation a);
civ3::Animation animation_base_construct(rc::Cpu& c, civ3::Animation a);
void flc_player_destruct(rc::Cpu& c, civ3::FlcPlayer player);
void animation_base_destruct(rc::Cpu& c, Animation animation);
void animation_info_destruct(rc::Cpu& c, AnimationInfo info);
DwordList animation_list_delete(rc::Cpu& c, DwordList self, uint32_t flags);
DwordList unit_art_palettes_delete(rc::Cpu& c, DwordList self, uint32_t flags);
DwordList unit_art_sheets_delete(rc::Cpu& c, DwordList self, uint32_t flags);

Animation animation_delete(rc::Cpu&, Animation, uint32_t flags);
FlcPlayer flc_player_delete(rc::Cpu&, FlcPlayer, uint32_t flags);
Animation animation_base_delete(rc::Cpu&, Animation, uint32_t flags);
AnimationInfo animation_info_delete(rc::Cpu&, AnimationInfo, uint32_t flags);
AnimationSummary animation_summary_delete(rc::Cpu&, AnimationSummary, uint32_t flags);
AnimationInfo animation_info_base_delete(rc::Cpu&, AnimationInfo, uint32_t flags);
AnimationSummary animation_summary_construct(rc::Cpu&, AnimationSummary);
AnimationInfo animation_info_base_construct(rc::Cpu&, AnimationInfo);
void animation_summary_destruct(rc::Cpu&, AnimationSummary);
void animation_info_base_destruct(rc::Cpu&, AnimationInfo);
uint32_t tile_effect_destruct(rc::Cpu&, TileEffect);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::animation_construct, animation_construct);
CIV3_NATIVE(thiscall, civ3::engine::animation_destruct, animation_destruct);
CIV3_NATIVE(thiscall, civ3::engine::animation_base_construct, animation_base_construct);
CIV3_NATIVE(thiscall, civ3::engine::flc_player_destruct, flc_player_destruct);
CIV3_NATIVE(thiscall, civ3::engine::animation_base_destruct, animation_base_destruct);
CIV3_NATIVE(thiscall, civ3::engine::animation_info_destruct, animation_info_destruct);
CIV3_NATIVE(thiscall, civ3::engine::animation_list_delete, animation_list_delete);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_palettes_delete, unit_art_palettes_delete);
CIV3_NATIVE(thiscall, civ3::engine::unit_art_sheets_delete, unit_art_sheets_delete);
CIV3_NATIVE(thiscall, civ3::engine::animation_delete, animation_delete);
CIV3_NATIVE(thiscall, civ3::engine::flc_player_delete, flc_player_delete);
CIV3_NATIVE(thiscall, civ3::engine::animation_base_delete, animation_base_delete);
CIV3_NATIVE(thiscall, civ3::engine::animation_info_delete, animation_info_delete);
CIV3_NATIVE(thiscall, civ3::engine::animation_summary_delete, animation_summary_delete);
CIV3_NATIVE(thiscall, civ3::engine::animation_info_base_delete, animation_info_base_delete);
CIV3_NATIVE(thiscall, civ3::engine::animation_summary_construct, animation_summary_construct);
CIV3_NATIVE(thiscall, civ3::engine::animation_info_base_construct, animation_info_base_construct);
CIV3_NATIVE(thiscall, civ3::engine::animation_summary_destruct, animation_summary_destruct);
CIV3_NATIVE(thiscall, civ3::engine::animation_info_base_destruct, animation_info_base_destruct);
CIV3_NATIVE(thiscall, civ3::engine::tile_effect_destruct, tile_effect_destruct);

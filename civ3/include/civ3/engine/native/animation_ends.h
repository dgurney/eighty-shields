#pragma once

#include "civ3/engine/animation.h"
#include "civ3/engine/flc.h"
#include "civ3/game/tile_effect.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::Animation animation_construct(civ3::Animation a);
void animation_destruct(civ3::Animation a);
civ3::Animation animation_base_construct(civ3::Animation a);
void flc_player_destruct(civ3::FlcPlayer player);
void animation_base_destruct(Animation animation);
void animation_info_destruct(AnimationInfo info);
DwordList animation_list_delete(DwordList self, uint32_t flags);
DwordList unit_art_palettes_delete(DwordList self, uint32_t flags);
DwordList unit_art_sheets_delete(DwordList self, uint32_t flags);

Animation animation_delete(Animation, uint32_t flags);
FlcPlayer flc_player_delete(FlcPlayer, uint32_t flags);
Animation animation_base_delete(Animation, uint32_t flags);
AnimationInfo animation_info_delete(AnimationInfo, uint32_t flags);
AnimationSummary animation_summary_delete(AnimationSummary, uint32_t flags);
AnimationInfo animation_info_base_delete(AnimationInfo, uint32_t flags);
AnimationSummary animation_summary_construct(AnimationSummary);
AnimationInfo animation_info_base_construct(AnimationInfo);
void animation_summary_destruct(AnimationSummary);
void animation_info_base_destruct(AnimationInfo);
uint32_t tile_effect_destruct(TileEffect);

} // namespace civ3::engine


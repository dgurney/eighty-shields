#pragma once

#include "civ3/engine/animation.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

void animation_set_race(Animation, int32_t race);
uint32_t animation_set_info(Animation, UnitTypeArt);
Palette animation_player_palette(Animation, int32_t player);
void animation_hold_position(civ3::Animation a);
uint32_t animation_has_launch(civ3::Animation animation);
uint32_t animation_has_drop(civ3::Animation animation);
uint32_t animation_show_attack_once(civ3::Animation animation);
uint32_t unit_type_art_centre_x(civ3::UnitTypeArt info, uint32_t animation_kind);
uint32_t unit_type_art_centre_y(civ3::UnitTypeArt info, uint32_t animation_kind);
uint32_t animation_load_sounds(civ3::Animation a);
void animation_sounds_release(Animation animation);

} // namespace civ3::engine


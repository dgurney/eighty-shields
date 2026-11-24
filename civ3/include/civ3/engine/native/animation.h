#pragma once

#include "civ3/engine/animation.h"
#include "civ3/guest/native.h"

namespace civ3::engine {


void animation_set_race(rc::Cpu&, Animation, int32_t race);
uint32_t animation_set_info(rc::Cpu&, Animation, UnitTypeArt);
Palette animation_player_palette(rc::Cpu&, Animation, int32_t player);
void animation_hold_position(rc::Cpu& c, civ3::Animation a);
uint32_t animation_has_launch(rc::Cpu& c, civ3::Animation animation);
uint32_t animation_has_drop(rc::Cpu& c, civ3::Animation animation);
uint32_t animation_show_attack_once(rc::Cpu& c, civ3::Animation animation);
uint32_t unit_type_art_centre_x(rc::Cpu& c, civ3::UnitTypeArt info, uint32_t animation_kind);
uint32_t unit_type_art_centre_y(rc::Cpu& c, civ3::UnitTypeArt info, uint32_t animation_kind);
uint32_t animation_load_sounds(rc::Cpu& c, civ3::Animation a);
void animation_sounds_release(rc::Cpu& c, Animation animation);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::animation_set_race, animation_set_race);
CIV3_NATIVE(thiscall, civ3::engine::animation_set_info, animation_set_info);
CIV3_NATIVE(thiscall, civ3::engine::animation_player_palette, animation_player_palette);
CIV3_NATIVE(thiscall, civ3::engine::animation_hold_position, animation_hold_position);
CIV3_NATIVE(thiscall, civ3::engine::animation_has_launch, animation_has_launch);
CIV3_NATIVE(thiscall, civ3::engine::animation_has_drop, animation_has_drop);
CIV3_NATIVE(thiscall, civ3::engine::animation_show_attack_once, animation_show_attack_once);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_centre_x, unit_type_art_centre_x);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_centre_y, unit_type_art_centre_y);
CIV3_NATIVE(thiscall, civ3::engine::animation_load_sounds, animation_load_sounds);
CIV3_NATIVE(thiscall, civ3::engine::animation_sounds_release, animation_sounds_release);

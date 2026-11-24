#pragma once

#include "civ3/engine/animation.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

void animation_draw_extra(rc::Cpu& c, Animation a, Surface destination, int32_t left, int32_t top, uint8_t scale);

uint32_t animation_decode_frame(rc::Cpu& c, Animation a, uint32_t requested_direction, int32_t requested_frame);

uint32_t animation_play(rc::Cpu& c, civ3::Animation a, int32_t kind, uint32_t direction);
uint32_t animation_step_move(rc::Cpu& c, civ3::Animation a);
uint32_t animation_step_still(rc::Cpu& c, civ3::Animation a);
void animation_step_turn(rc::Cpu& c, civ3::Animation a);
uint32_t animation_run(rc::Cpu& c, civ3::Animation a);
uint32_t animation_update(rc::Cpu& c, Animation animation, uint32_t seconds_bits);
uint32_t animation_decode_frame(rc::Cpu& c, Animation animation, uint32_t direction, int32_t frame);
void animation_draw_extra(rc::Cpu& c, Animation animation, Surface surface, int32_t x, int32_t y, uint8_t scale);
uint32_t unit_type_art_play_sound(rc::Cpu& c, UnitTypeArt art, uint32_t kind, Animation animation);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::animation_play, animation_play);
CIV3_NATIVE(thiscall, civ3::engine::animation_step_move, animation_step_move);
CIV3_NATIVE(thiscall, civ3::engine::animation_step_still, animation_step_still);
CIV3_NATIVE(thiscall, civ3::engine::animation_step_turn, animation_step_turn);
CIV3_NATIVE(thiscall, civ3::engine::animation_run, animation_run);
CIV3_NATIVE(thiscall, civ3::engine::animation_update, animation_update);
CIV3_NATIVE(thiscall, civ3::engine::animation_decode_frame, animation_decode_frame);
CIV3_NATIVE(thiscall, civ3::engine::animation_draw_extra, animation_draw_extra);
CIV3_NATIVE(thiscall, civ3::engine::unit_type_art_play_sound, unit_type_art_play_sound);

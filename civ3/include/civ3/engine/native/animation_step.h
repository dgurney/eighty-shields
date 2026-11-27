#pragma once

#include "civ3/engine/animation.h"
#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

void animation_draw_extra(Animation a, Surface destination, int32_t left, int32_t top, uint8_t scale);

Sprite animation_decode_frame(Animation a, uint32_t requested_direction, int32_t requested_frame);

uint32_t animation_play(civ3::Animation a, int32_t kind, uint32_t direction);
uint32_t animation_step_move(civ3::Animation a);
uint32_t animation_step_still(civ3::Animation a);
void animation_step_turn(civ3::Animation a);
uint32_t animation_run(civ3::Animation a);
uint32_t animation_update(Animation animation, uint32_t seconds_bits);
Sprite animation_decode_frame(Animation animation, uint32_t direction, int32_t frame);
void animation_draw_extra(Animation animation, Surface surface, int32_t x, int32_t y, uint8_t scale);
uint32_t unit_type_art_play_sound(UnitTypeArt art, uint32_t kind, Animation animation);

} // namespace civ3::engine


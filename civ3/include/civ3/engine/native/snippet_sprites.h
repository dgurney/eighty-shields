#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t text_sprite_first_initialize();
Sprite text_sprite_first_construct();
uint32_t text_sprite_first_register();
void text_sprite_first_destroy();
uint32_t text_sprite_third_initialize();
Sprite text_sprite_third_construct();
uint32_t text_sprite_third_register();
void text_sprite_third_destroy();
uint32_t text_sprite_second_initialize();
Sprite text_sprite_second_construct();
uint32_t text_sprite_second_register();
void text_sprite_second_destroy();

} // namespace civ3::engine


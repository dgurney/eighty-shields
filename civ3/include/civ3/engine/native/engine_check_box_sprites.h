#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"

namespace civ3::engine {

CIV3_GLOBAL(engine_check_box_sprites, engine_check_box_sprites, embed<Sprite>[3]);

uint32_t engine_check_box_sprite_first_initialize();
Sprite engine_check_box_sprite_first_construct();
uint32_t engine_check_box_sprite_first_register();
uint32_t engine_check_box_sprite_first_destroy();
uint32_t engine_check_box_sprite_second_initialize();
Sprite engine_check_box_sprite_second_construct();
uint32_t engine_check_box_sprite_second_register();
uint32_t engine_check_box_sprite_second_destroy();
uint32_t engine_check_box_sprite_third_initialize();
Sprite engine_check_box_sprite_third_construct();
uint32_t engine_check_box_sprite_third_register();
uint32_t engine_check_box_sprite_third_destroy();

} // namespace civ3::engine


#pragma once

#include "civ3/engine/flc.h"
#include "civ3/guest/override.h"

namespace civ3::engine {

CIV3_GLOBAL(engine_check_box_sprites, engine_check_box_sprites, embed<Sprite>[3]);

uint32_t engine_check_box_sprite_first_initialize(rc::Cpu& c);
uint32_t engine_check_box_sprite_first_construct(rc::Cpu& c);
uint32_t engine_check_box_sprite_first_register(rc::Cpu& c);
uint32_t engine_check_box_sprite_first_destroy(rc::Cpu& c);
uint32_t engine_check_box_sprite_second_initialize(rc::Cpu& c);
uint32_t engine_check_box_sprite_second_construct(rc::Cpu& c);
uint32_t engine_check_box_sprite_second_register(rc::Cpu& c);
uint32_t engine_check_box_sprite_second_destroy(rc::Cpu& c);
uint32_t engine_check_box_sprite_third_initialize(rc::Cpu& c);
uint32_t engine_check_box_sprite_third_construct(rc::Cpu& c);
uint32_t engine_check_box_sprite_third_register(rc::Cpu& c);
uint32_t engine_check_box_sprite_third_destroy(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_first_initialize, engine_check_box_sprite_first_initialize);
CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_first_construct, engine_check_box_sprite_first_construct);
CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_first_register, engine_check_box_sprite_first_register);
CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_first_destroy, engine_check_box_sprite_first_destroy);
CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_second_initialize, engine_check_box_sprite_second_initialize);
CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_second_construct, engine_check_box_sprite_second_construct);
CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_second_register, engine_check_box_sprite_second_register);
CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_second_destroy, engine_check_box_sprite_second_destroy);
CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_third_initialize, engine_check_box_sprite_third_initialize);
CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_third_construct, engine_check_box_sprite_third_construct);
CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_third_register, engine_check_box_sprite_third_register);
CIV3_NATIVE(cdecl, civ3::engine::engine_check_box_sprite_third_destroy, engine_check_box_sprite_third_destroy);

#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t text_sprite_first_initialize(rc::Cpu& c);
uint32_t text_sprite_first_construct(rc::Cpu& c);
uint32_t text_sprite_first_register(rc::Cpu& c);
void text_sprite_first_destroy(rc::Cpu& c);
uint32_t text_sprite_third_initialize(rc::Cpu& c);
uint32_t text_sprite_third_construct(rc::Cpu& c);
uint32_t text_sprite_third_register(rc::Cpu& c);
void text_sprite_third_destroy(rc::Cpu& c);
uint32_t text_sprite_second_initialize(rc::Cpu& c);
uint32_t text_sprite_second_construct(rc::Cpu& c);
uint32_t text_sprite_second_register(rc::Cpu& c);
void text_sprite_second_destroy(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::text_sprite_first_initialize, text_sprite_first_initialize);
CIV3_NATIVE(cdecl, civ3::engine::text_sprite_first_construct, text_sprite_first_construct);
CIV3_NATIVE(cdecl, civ3::engine::text_sprite_first_register, text_sprite_first_register);
CIV3_NATIVE(cdecl, civ3::engine::text_sprite_first_destroy, text_sprite_first_destroy);
CIV3_NATIVE(cdecl, civ3::engine::text_sprite_third_initialize, text_sprite_third_initialize);
CIV3_NATIVE(cdecl, civ3::engine::text_sprite_third_construct, text_sprite_third_construct);
CIV3_NATIVE(cdecl, civ3::engine::text_sprite_third_register, text_sprite_third_register);
CIV3_NATIVE(cdecl, civ3::engine::text_sprite_third_destroy, text_sprite_third_destroy);
CIV3_NATIVE(cdecl, civ3::engine::text_sprite_second_initialize, text_sprite_second_initialize);
CIV3_NATIVE(cdecl, civ3::engine::text_sprite_second_construct, text_sprite_second_construct);
CIV3_NATIVE(cdecl, civ3::engine::text_sprite_second_register, text_sprite_second_register);
CIV3_NATIVE(cdecl, civ3::engine::text_sprite_second_destroy, text_sprite_second_destroy);

#pragma once

#include "civ3/guest/native.h"

namespace civ3 {
struct Surface;
}

namespace civ3::engine {

uint32_t engine_init_hook(rc::Cpu& c);
Surface engine_construct_surface_a(rc::Cpu& c);
Surface engine_construct_surface_b(rc::Cpu& c);
uint32_t engine_register_surface_a(rc::Cpu& c);
uint32_t engine_register_surface_b(rc::Cpu& c);
uint32_t engine_init_surface_a(rc::Cpu& c);
uint32_t engine_init_surface_b(rc::Cpu& c);
void engine_destruct_surface_a(rc::Cpu& c);
void engine_destruct_surface_b(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::engine_init_hook, engine_init_hook);
CIV3_NATIVE(cdecl, civ3::engine::engine_construct_surface_a, engine_construct_surface_a);
CIV3_NATIVE(cdecl, civ3::engine::engine_construct_surface_b, engine_construct_surface_b);
CIV3_NATIVE(cdecl, civ3::engine::engine_register_surface_a, engine_register_surface_a);
CIV3_NATIVE(cdecl, civ3::engine::engine_register_surface_b, engine_register_surface_b);
CIV3_NATIVE(cdecl, civ3::engine::engine_init_surface_a, engine_init_surface_a);
CIV3_NATIVE(cdecl, civ3::engine::engine_init_surface_b, engine_init_surface_b);
CIV3_NATIVE(cdecl, civ3::engine::engine_destruct_surface_a, engine_destruct_surface_a);
CIV3_NATIVE(cdecl, civ3::engine::engine_destruct_surface_b, engine_destruct_surface_b);

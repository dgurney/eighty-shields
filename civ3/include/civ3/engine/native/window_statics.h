#pragma once

#include "civ3/guest/native.h"

namespace civ3 {
struct Surface;
}

namespace civ3::engine {

uint32_t engine_init_hook();
Surface engine_construct_surface_a();
Surface engine_construct_surface_b();
uint32_t engine_register_surface_a();
uint32_t engine_register_surface_b();
uint32_t engine_init_surface_a();
uint32_t engine_init_surface_b();
void engine_destruct_surface_a();
void engine_destruct_surface_b();

} // namespace civ3::engine


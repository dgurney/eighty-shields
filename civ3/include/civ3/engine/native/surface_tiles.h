#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t surface_tile_masked(rc::Cpu& c, uint32_t self, uint32_t source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t key);
uint32_t surface_tile(rc::Cpu& c, uint32_t self, uint32_t source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
uint32_t surface_tile_sprite(rc::Cpu& c, uint32_t self, uint32_t source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::surface_tile_masked, surface_tile_masked);
CIV3_NATIVE(thiscall, civ3::engine::surface_tile, surface_tile);
CIV3_NATIVE(thiscall, civ3::engine::surface_tile_sprite, surface_tile_sprite);

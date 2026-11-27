#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t surface_tile_masked(Surface self, Surface source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height, uint32_t key);
uint32_t surface_tile(Surface self, Surface source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height);
uint32_t surface_tile_sprite(Surface self, Sprite source, uint32_t origin_x, uint32_t origin_y, uint32_t x, uint32_t y, uint32_t width, uint32_t height);

} // namespace civ3::engine


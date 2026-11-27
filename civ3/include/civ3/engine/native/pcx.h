#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t pcx_image_size(gaddr<const char> path, gaddr<uint32_t> width, gaddr<uint32_t> height);

uint32_t pcx_decode(Surface surface, PcxHeader data, uint32_t size, Palette palette, uint32_t first, uint32_t count);
uint32_t pcx_decode16(Surface surface, PcxHeader data, uint32_t unused_arg_1, Palette to, uint32_t first, uint32_t unused_arg_4);
uint32_t pcx_decode8(Surface surface, PcxHeader data, uint32_t size, civ3::Palette palette, uint32_t first, uint32_t count);
void dotted_hline16(civ3::Surface surface, uint32_t left, uint32_t right, uint32_t y, uint32_t colour);
void dotted_vline16(civ3::Surface surface, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);
void dotted_hline8(civ3::Surface surface, uint32_t left, uint32_t right, uint32_t y, uint32_t colour);
void dotted_vline8(civ3::Surface surface, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);

} // namespace civ3::engine


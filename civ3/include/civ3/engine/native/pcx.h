#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t pcx_image_size(rc::Cpu& c, gaddr<const char> path, gaddr<uint32_t> width, gaddr<uint32_t> height);

uint32_t pcx_decode(rc::Cpu& c, Surface surface, PcxHeader data, uint32_t size, Palette palette, uint32_t first, uint32_t count);
uint32_t pcx_decode16(rc::Cpu& c, Surface surface, PcxHeader data, uint32_t unused_arg_1, Palette to, uint32_t first, uint32_t unused_arg_4);
uint32_t pcx_decode8(rc::Cpu& c, Surface surface, PcxHeader data, uint32_t size, civ3::Palette palette, uint32_t first, uint32_t count);
void dotted_hline16(rc::Cpu& c, civ3::Surface surface, uint32_t left, uint32_t right, uint32_t y, uint32_t colour);
void dotted_vline16(rc::Cpu& c, civ3::Surface surface, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);
void dotted_hline8(rc::Cpu& c, civ3::Surface surface, uint32_t left, uint32_t right, uint32_t y, uint32_t colour);
void dotted_vline8(rc::Cpu& c, civ3::Surface surface, uint32_t x, uint32_t top, uint32_t bottom, uint32_t colour);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::pcx_decode, pcx_decode);
CIV3_NATIVE(thiscall, civ3::engine::pcx_decode16, pcx_decode16);
CIV3_NATIVE(thiscall, civ3::engine::pcx_decode8, pcx_decode8);
CIV3_NATIVE(thiscall, civ3::engine::dotted_hline16, dotted_hline16);
CIV3_NATIVE(thiscall, civ3::engine::dotted_vline16, dotted_vline16);
CIV3_NATIVE(thiscall, civ3::engine::dotted_hline8, dotted_hline8);
CIV3_NATIVE(thiscall, civ3::engine::dotted_vline8, dotted_vline8);

CIV3_NATIVE(cdecl, civ3::engine::pcx_image_size, pcx_image_size);

#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::Surface surface_construct(rc::Cpu& c, civ3::Surface s);
void surface_destruct(rc::Cpu& c, civ3::Surface s);
uint32_t surface_release(rc::Cpu& c, civ3::Surface s);
uint32_t surface_width(rc::Cpu& c, civ3::Surface surface);

Surface surface_delete(rc::Cpu& c, civ3::Surface s, uint32_t flags);
uint32_t surface_init(rc::Cpu& c, civ3::Surface s, uint32_t width, uint32_t height, uint32_t bits, uint32_t flags, uint32_t kind, uint32_t unused_arg_5);
uint32_t surface_create(rc::Cpu& c, civ3::Surface s, uint32_t width, uint32_t height, uint32_t bits);
uint32_t pcx_read(rc::Cpu& c, civ3::Surface s, gaddr<const char> path, Palette given, uint32_t first, uint32_t count, uint32_t flags);
gaddr<unsigned short> surface_bits16(rc::Cpu& c, civ3::Surface surface);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::surface_construct, surface_construct);
CIV3_NATIVE(thiscall, civ3::engine::surface_destruct, surface_destruct);
CIV3_NATIVE(thiscall, civ3::engine::surface_release, surface_release);
CIV3_NATIVE(thiscall, civ3::engine::surface_width, surface_width);
CIV3_NATIVE(thiscall, civ3::engine::surface_delete, surface_delete);
CIV3_NATIVE(thiscall, civ3::engine::surface_init, surface_init);
CIV3_NATIVE(thiscall, civ3::engine::surface_create, surface_create);
CIV3_NATIVE(thiscall, civ3::engine::pcx_read, pcx_read);
CIV3_NATIVE(thiscall, civ3::engine::surface_bits16, surface_bits16);

#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

civ3::Surface surface_construct(civ3::Surface s);
void surface_destruct(civ3::Surface s);
uint32_t surface_release(civ3::Surface s);
uint32_t surface_width(civ3::Surface surface);

Surface surface_delete(civ3::Surface s, uint32_t flags);
uint32_t surface_init(civ3::Surface s, uint32_t width, uint32_t height, uint32_t bits, uint32_t flags, uint32_t kind, uint32_t unused_arg_5);
uint32_t surface_create(civ3::Surface s, uint32_t width, uint32_t height, uint32_t bits);
uint32_t pcx_read(civ3::Surface s, gaddr<const char> path, Palette given, uint32_t first, uint32_t count, uint32_t flags);
gaddr<unsigned short> surface_bits16(civ3::Surface surface);

} // namespace civ3::engine


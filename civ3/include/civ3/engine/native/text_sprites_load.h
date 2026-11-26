#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

CIV3_GLOBAL(text_sprites, text_sprites, embed<Sprite>[3]);

uint32_t text_sprites_load(rc::Cpu& c);
uint32_t text_sprites_release(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::text_sprites_release, text_sprites_release);
CIV3_NATIVE(cdecl, civ3::engine::text_sprites_load, text_sprites_load);

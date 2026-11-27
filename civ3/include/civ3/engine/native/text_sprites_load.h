#pragma once

#include "civ3/engine/pcx.h"
#include "civ3/guest/native.h"

namespace civ3::engine {

CIV3_GLOBAL(text_sprites, text_sprites, embed<Sprite>[3]);

uint32_t text_sprites_load();
uint32_t text_sprites_release();

} // namespace civ3::engine


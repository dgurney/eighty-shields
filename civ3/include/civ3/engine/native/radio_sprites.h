#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t engine_radio_sprites_shutdown(rc::Cpu& c);

} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::engine_radio_sprites_shutdown, engine_radio_sprites_shutdown);

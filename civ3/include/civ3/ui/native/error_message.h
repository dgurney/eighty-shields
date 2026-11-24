#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t error_message(rc::Cpu& c, gaddr<const char> key, int32_t code);
uint32_t game_shutdown(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::game_shutdown, game_shutdown);
CIV3_NATIVE(cdecl, civ3::ui::error_message, error_message);

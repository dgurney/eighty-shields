#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t error_message(gaddr<const char> key, int32_t code);
uint32_t game_shutdown();

} // namespace civ3::ui


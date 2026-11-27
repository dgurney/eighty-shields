#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t feedback_initialize(uint32_t instance, uint32_t window);
void feedback_shutdown();
uint32_t feedback_on();
uint32_t feedback_play(gaddr<const char> name);
uint32_t feedback_stop(gaddr<const char> name);

} // namespace civ3::engine


#pragma once

#include "civ3/guest/native.h"

namespace civ3::engine {

uint32_t feedback_initialize(rc::Cpu& c, uint32_t instance, uint32_t window);
void feedback_shutdown(rc::Cpu& c);
uint32_t feedback_on(rc::Cpu& c);
uint32_t feedback_play(rc::Cpu& c, gaddr<const char> name);
uint32_t feedback_stop(rc::Cpu& c, gaddr<const char> name);


} // namespace civ3::engine

CIV3_NATIVE(cdecl, civ3::engine::feedback_on, feedback_on);
CIV3_NATIVE(cdecl, civ3::engine::feedback_play, feedback_play);
CIV3_NATIVE(cdecl, civ3::engine::feedback_stop, feedback_stop);

CIV3_NATIVE(cdecl, civ3::engine::feedback_initialize, feedback_initialize);
CIV3_NATIVE(cdecl, civ3::engine::feedback_shutdown, feedback_shutdown);

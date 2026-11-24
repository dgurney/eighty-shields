#pragma once

#include "civ3/guest/native.h"

namespace civ3::game {

void method_noop_2(rc::Cpu& c, uint32_t unused_arg_0, uint32_t unused_arg_1);

} // namespace civ3::game

CIV3_NATIVE(stdcall, civ3::game::method_noop_2, method_noop_2);

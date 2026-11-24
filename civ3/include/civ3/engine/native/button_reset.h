#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"

namespace civ3::engine {

void button_destruct_members(rc::Cpu& c, civ3::Button button);

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::button_destruct_members, button_destruct_members);

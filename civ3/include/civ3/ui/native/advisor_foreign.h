#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t foreign_advisor_construct(rc::Cpu& c, uint32_t a);
void foreign_advisor_destruct(rc::Cpu& c, uint32_t a);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_construct, foreign_advisor_construct);
CIV3_NATIVE(thiscall, civ3::ui::foreign_advisor_destruct, foreign_advisor_destruct);

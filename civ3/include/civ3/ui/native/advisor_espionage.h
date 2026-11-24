#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t espionage_screen_construct(rc::Cpu& c, uint32_t a);
uint32_t espionage_screen_destruct(rc::Cpu& c, uint32_t a);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_construct, espionage_screen_construct);
CIV3_NATIVE(thiscall, civ3::ui::espionage_screen_destruct, espionage_screen_destruct);

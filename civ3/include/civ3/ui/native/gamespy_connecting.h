#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t gamespy_connecting_static_initialize(rc::Cpu& c);
void gamespy_connecting_static_destroy(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::gamespy_connecting_static_initialize, gamespy_connecting_static_initialize);
CIV3_NATIVE(cdecl, civ3::ui::gamespy_connecting_static_destroy, gamespy_connecting_static_destroy);

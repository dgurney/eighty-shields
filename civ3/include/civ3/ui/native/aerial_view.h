#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

uint32_t aerial_view_static_init(rc::Cpu& c);
void aerial_view_static_destruct(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::aerial_view_static_init, aerial_view_static_init);
CIV3_NATIVE(cdecl, civ3::ui::aerial_view_static_destruct, aerial_view_static_destruct);

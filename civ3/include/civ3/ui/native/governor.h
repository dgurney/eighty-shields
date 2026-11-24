#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/governor.h"

namespace civ3::ui {

Governor governor_delete(rc::Cpu& c, Governor self, uint32_t flags);
Governor governor_base_delete(rc::Cpu& c, Surface surface, uint32_t flags);
uint32_t governor_static_initialize(rc::Cpu& c);
void governor_static_destroy(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::governor_static_initialize, governor_static_initialize);
CIV3_NATIVE(cdecl, civ3::ui::governor_static_destroy, governor_static_destroy);

CIV3_NATIVE(thiscall, civ3::ui::governor_delete, governor_delete);
CIV3_NATIVE(thiscall, civ3::ui::governor_base_delete, governor_base_delete);

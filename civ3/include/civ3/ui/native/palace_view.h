#pragma once

#include "civ3/game/palace.h"
#include "civ3/guest/native.h"

namespace civ3::ui {

PalaceView palace_view_delete(rc::Cpu& c, PalaceView self, uint32_t flags);
PalaceView palace_view_delete_from_surface(rc::Cpu& c, Surface surface, uint32_t flags);

civ3::PalaceView palace_view_construct(rc::Cpu& c, civ3::PalaceView self);
uint32_t palace_view_destruct(rc::Cpu& c, civ3::PalaceView self);
uint32_t palace_view_destroy(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::palace_view_construct, palace_view_construct);
CIV3_NATIVE(thiscall, civ3::ui::palace_view_destruct, palace_view_destruct);
CIV3_NATIVE(cdecl, civ3::ui::palace_view_destroy, palace_view_destroy);

CIV3_NATIVE(thiscall, civ3::ui::palace_view_delete, palace_view_delete);
CIV3_NATIVE(thiscall, civ3::ui::palace_view_delete_from_surface, palace_view_delete_from_surface);

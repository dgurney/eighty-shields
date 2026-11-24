#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/credits.h"

namespace civ3::ui {

uint32_t credits_delete(rc::Cpu& c, Credits self, uint32_t flags);
uint32_t credits_delete_from_surface(rc::Cpu& c, Surface surface, uint32_t flags);

uint32_t credits_destruct(rc::Cpu& c, civ3::Credits self);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::credits_destruct, credits_destruct);

CIV3_NATIVE(thiscall, civ3::ui::credits_delete, credits_delete);
CIV3_NATIVE(thiscall, civ3::ui::credits_delete_from_surface, credits_delete_from_surface);

#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/era_splash.h"

namespace civ3::ui {

civ3::EraSplash era_splash_construct(rc::Cpu& c, civ3::EraSplash self);
uint32_t era_splash_destruct(rc::Cpu& c, civ3::EraSplash self);

EraSplash era_splash_delete(rc::Cpu& c, EraSplash self, uint32_t flags);
EraSplash era_splash_delete_from_surface(rc::Cpu& c, Surface surface, uint32_t flags);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::era_splash_construct, era_splash_construct);
CIV3_NATIVE(thiscall, civ3::ui::era_splash_destruct, era_splash_destruct);

CIV3_NATIVE(thiscall, civ3::ui::era_splash_delete, era_splash_delete);
CIV3_NATIVE(thiscall, civ3::ui::era_splash_delete_from_surface, era_splash_delete_from_surface);

#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/era_splash.h"

namespace civ3::ui {

civ3::EraSplash era_splash_construct(civ3::EraSplash self);
uint32_t era_splash_destruct(civ3::EraSplash self);

EraSplash era_splash_delete(EraSplash self, uint32_t flags);
EraSplash era_splash_delete_from_surface(Surface surface, uint32_t flags);

} // namespace civ3::ui


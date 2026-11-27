#pragma once

#include "civ3/game/palace.h"
#include "civ3/guest/native.h"

namespace civ3::ui {

PalaceView palace_view_delete(PalaceView self, uint32_t flags);
PalaceView palace_view_delete_from_surface(Surface surface, uint32_t flags);

civ3::PalaceView palace_view_construct(civ3::PalaceView self);
uint32_t palace_view_destruct(civ3::PalaceView self);
uint32_t palace_view_destroy();

} // namespace civ3::ui


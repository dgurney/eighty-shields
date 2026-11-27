#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/credits.h"

namespace civ3::ui {

Credits credits_delete(Credits self, uint32_t flags);
Credits credits_delete_from_surface(Surface surface, uint32_t flags);

uint32_t credits_destruct(civ3::Credits self);

} // namespace civ3::ui


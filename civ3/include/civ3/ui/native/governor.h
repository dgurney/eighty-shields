#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/governor.h"

namespace civ3::ui {

Governor governor_delete(Governor self, uint32_t flags);
Governor governor_base_delete(Surface surface, uint32_t flags);
uint32_t governor_static_initialize();
void governor_static_destroy();

} // namespace civ3::ui


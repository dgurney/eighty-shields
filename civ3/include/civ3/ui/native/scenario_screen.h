#pragma once

#include "civ3/guest/native.h"
#include "civ3/game/scenario_list.h"

namespace civ3::ui {

uint32_t scenario_screen_destruct(civ3::ScenarioScreen self);

ScenarioScreen scenario_screen_delete(ScenarioScreen self, uint32_t flags);
ScenarioScreen scenario_screen_surface_delete(Surface surface, uint32_t flags);
ScenarioScreen scenario_screen_construct(ScenarioScreen self, int32_t scenarios);

} // namespace civ3::ui


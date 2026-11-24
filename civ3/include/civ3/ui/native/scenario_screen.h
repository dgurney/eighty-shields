#pragma once

#include "civ3/guest/native.h"
#include "civ3/game/scenario_list.h"

namespace civ3::ui {

uint32_t scenario_screen_destruct(rc::Cpu& c, civ3::ScenarioScreen self);

ScenarioScreen scenario_screen_delete(rc::Cpu& c, ScenarioScreen self, uint32_t flags);
ScenarioScreen scenario_screen_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags);
ScenarioScreen scenario_screen_construct(rc::Cpu& c, ScenarioScreen self, int32_t scenarios);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_destruct, scenario_screen_destruct);

CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_delete, scenario_screen_delete);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_surface_delete, scenario_screen_surface_delete);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_construct, scenario_screen_construct);

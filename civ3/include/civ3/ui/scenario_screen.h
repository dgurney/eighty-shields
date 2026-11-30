#pragma once

#include "civ3/ui/scenario_list.h"
#include "civ3/guest/native.h"

// The scenario screen's own methods (civ3/ui/scenario_screen.cpp).
namespace civ3::ui {

// The atexit end of Conquests!' list of scenarios (0x0059eb50).
void conquests_scenario_list_destruct();
// A row's icon, the list box's callback (0x0059fa80).
void scenario_row_draw(Form* owner, int32_t id, int32_t row, int32_t x, int32_t y, int32_t height);

} // namespace civ3::ui

namespace civ3::ui {

ScenarioScreen* scenario_screen_construct(ScenarioScreen* self, int32_t scenarios);

} // namespace civ3::ui

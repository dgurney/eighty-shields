#pragma once

#include "civ3/ui/scenario_list.h"
#include "civ3/guest/native.h"

// The scenario screen's own methods (civ3/ui/scenario_screen.cpp).
namespace civ3::ui {

// The atexit end of Conquests!' list of scenarios (0x0059eb50).
void conquests_scenario_list_destruct();
// Its labels (0x0059eb70), its art (0x0059dab0) and its buttons
// (0x0059d150).
void scenario_screen_load_labels(civ3::ScenarioScreen* self);
void scenario_screen_load_art(civ3::ScenarioScreen* self);
void scenario_screen_make_buttons(civ3::ScenarioScreen* self);
// The screen run (0x0059ec50): made, filled, shown, played and ended.
void scenario_screen_run(civ3::ScenarioScreen* self);
// The chosen scenario's map's picture made (0x0059ed20).
void scenario_screen_describe(civ3::ScenarioScreen* self);
// The paint (0x0059fc70) and its description's part, which its tail jump
// reaches.
void scenario_screen_paint(civ3::ScenarioScreen* self);
void scenario_screen_draw_description(civ3::ScenarioScreen* self);
// A row's icon, the list box's callback (0x0059fa80).
void scenario_row_draw(Form* owner, int32_t id, uint32_t unused, int32_t x, int32_t y, int32_t height);
// Its buttons' handler (0x0059f620) and its selection's slot (0x0059f670).
void scenario_screen_button(civ3::ScenarioScreen* self, int32_t id);
void scenario_screen_select(civ3::ScenarioScreen* self, uint32_t arg);
// Its end (0x0059ce50): its buttons hidden, its list and Conquests!'s lists
// of scenarios cleared, its art and surfaces released.
uint32_t scenario_screen_end(civ3::ScenarioScreen* self);

} // namespace civ3::ui

namespace civ3::ui {

uint32_t scenario_screen_destruct(civ3::ScenarioScreen* self);

ScenarioScreen* scenario_screen_delete(ScenarioScreen* self, uint32_t flags);
ScenarioScreen* scenario_screen_surface_delete(Surface* surface, uint32_t flags);
ScenarioScreen* scenario_screen_construct(ScenarioScreen* self, int32_t scenarios);

} // namespace civ3::ui

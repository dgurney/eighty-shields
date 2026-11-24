// The scenario screen's own methods (civ3/ui/scenario_screen.cpp).
#pragma once

#include "civ3/game/scenario_list.h"

#include "civ3/guest/native.h"

namespace civ3::ui {

// The atexit end of Conquests!' list of scenarios (0x0059eb50).
void conquests_scenario_list_destruct(rc::Cpu& c);
// Its labels (0x0059eb70), its art (0x0059dab0) and its buttons
// (0x0059d150).
void scenario_screen_load_labels(rc::Cpu& c, civ3::ScenarioScreen self);
void scenario_screen_load_art(rc::Cpu& c, civ3::ScenarioScreen self);
void scenario_screen_make_buttons(rc::Cpu& c, civ3::ScenarioScreen self);
// The screen run (0x0059ec50): made, filled, shown, played and ended.
void scenario_screen_run(rc::Cpu& c, civ3::ScenarioScreen self);
// The chosen scenario's map's picture made (0x0059ed20).
void scenario_screen_describe(rc::Cpu& c, civ3::ScenarioScreen self);
// The paint (0x0059fc70) and its description's part, which its tail jump
// reaches.
void scenario_screen_paint(rc::Cpu& c, civ3::ScenarioScreen self);
void scenario_screen_draw_description(rc::Cpu& c, civ3::ScenarioScreen self);
// A row's icon, the list box's callback (0x0059fa80).
void scenario_row_draw(rc::Cpu& c, Form owner, int32_t id, uint32_t unused, int32_t x, int32_t y, int32_t height);
// Its buttons' handler (0x0059f620) and its selection's slot (0x0059f670).
void scenario_screen_button(rc::Cpu& c, civ3::ScenarioScreen self, int32_t id);
void scenario_screen_select(rc::Cpu& c, civ3::ScenarioScreen self, uint32_t arg);
// Its end (0x0059ce50): its buttons hidden, its list and Conquests!'s lists
// of scenarios cleared, its art and surfaces released.
uint32_t scenario_screen_end(rc::Cpu& c, civ3::ScenarioScreen self);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::conquests_scenario_list_destruct, conquests_scenario_list_destruct);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_load_labels, scenario_screen_load_labels);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_load_art, scenario_screen_load_art);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_make_buttons, scenario_screen_make_buttons);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_run, scenario_screen_run);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_describe, scenario_screen_describe);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_paint, scenario_screen_paint);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_draw_description, scenario_screen_draw_description);
CIV3_NATIVE(cdecl, civ3::ui::scenario_row_draw, scenario_row_draw);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_button, scenario_screen_button);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_select, scenario_screen_select);
CIV3_NATIVE(thiscall, civ3::ui::scenario_screen_end, scenario_screen_end);

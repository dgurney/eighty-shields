// The scenario's start-up (civ3/game/start_up.cpp): what the scenario's run
// (0x004c9170, the global scenario's) does once as the game starts, before
// the main menu, after WinMain has started the engine and the static
// constructors have made the global objects.
#pragma once

#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/guest/native.h"

namespace civ3::game {

// The start-up (0x004c8da0): the start-up's folders, language, labels and
// fonts (startup_init), and true where that failed; else the preferences'
// new-game setup and MapZoom, the sound set up unless Shift is held or the
// preferences' NoSound is set, the screens' start-up (civ3/ui/screens_start_up.h)
// and the map's renderer over the screen; the lists by id of the units,
// the tiles' units, the cities, colonies, airbases and radar towers made
// anew of 100 empty slots each, the outposts' and the victory locations'
// by their own reset; what the advisors say; each player's index; and the
// flavours' reset. False.
bool scenario_start_up(rc::Cpu& c, Scenario self);

// The tiles' units emptied (0x004c9290): no free slot and none in use, each
// slot with no next and no unit, to its capacity.
void tile_units_reset(rc::Cpu& c, TileUnits self);

} // namespace civ3::game

CIV3_NATIVE(thiscall, civ3::game::scenario_start_up, scenario_start_up);
CIV3_NATIVE(thiscall, civ3::game::tile_units_reset, tile_units_reset);

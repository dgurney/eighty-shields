// The scenario's start-up (civ3/game/start_up.cpp): what the scenario's run
// (0x004c9170, the global scenario's) does once as the game starts, before
// the main menu, after WinMain has started the engine and the static
// constructors have made the global objects.
#pragma once

#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/guest/native.h"


// The network game's waits for the screens and the units, and its run of
// the game's loop (civ3/net/mp_screens.cpp): what single player calls
// behind is_multiplayer, and the network game's poll and handlers.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/net/mp_object.h"
#include "civ3/guest/view.h"

namespace civ3 {
struct MainScreen;
}


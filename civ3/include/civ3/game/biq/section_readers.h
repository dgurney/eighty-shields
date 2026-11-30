// The readers of the scenario's sections that the loader does not read itself
// (civ3/game/biq/scenario_file.cpp): each reads its section from `file`, from
// its tag on, into the scenario (the map's, into the game's map, as the
// originals do), where the loader's request mask has the section's bit; the
// loader sets the bit after it. The records' readers are each record's
// (civ3/game/biq/). FLAV's reader is civ3/game/biq/flavor.cpp's.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"


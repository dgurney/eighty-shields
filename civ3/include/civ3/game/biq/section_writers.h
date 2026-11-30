// The writers of the scenario's sections that the writer does not write
// itself (civ3/game/biq/scenario_writer.cpp): each writes its section to
// `file`, its tag, its count and each record by the record's write. The
// writer calls each where its request mask has the section's bit. The map's
// write the game's map, whatever scenario they are given, as the originals
// do.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"


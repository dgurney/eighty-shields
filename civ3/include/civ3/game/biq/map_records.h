// The writes of the map's records, WCHR, WMAP, TILE and CONT, which the map's
// section writers call on the game's map: the record's length, its fields in
// their reader's order and the length again at its place (writer.h). No
// caller in the game writes the map's sections: the save's and the network
// transfer's masks leave them out. And the readers of the first three
// (reader.h), which the scenario's section readers call; CONT's is
// continent_read (civ3/game/continents.cpp).
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/map.h"
#include "civ3/guest/native.h"

namespace civ3::biq {

// Each write(file) returns fseek's result.

} // namespace civ3::biq


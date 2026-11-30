// The game's global object's life (civ3/game/scenario_life.cpp): the
// scenario at 0x009c3508, which is the BIQ data with the game's own fields
// after it, the battle and the map. Its static constructor builds it before
// WinMain and gives atexit its destructor; WinMain's run starts the game up,
// plays it and frees the interface's art at its end. The original is a class
// with a base (the BIQ data, 0x0000 to 0x3e2f) and two members (the battle
// and the map), whose constructors and destructors are laid out flat here.
#pragma once

#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"

namespace civ3 {

namespace fighter {
// The battle cleared (0x004a0ea0): no units, no animations, no directions,
// and every place -1. It gives it back.
Fighter* construct(Fighter* f);
} // namespace fighter

namespace map {
// A worker job's record (0x005e89d0), by the job's index (-1 for none):
// what it adds, takes off and needs of a tile's overlays, and the terrain it
// changes to (Tile::forest for clearing a jungle or a marsh, Tile::any for
// clearing a forest or a jungle's), as biq::WorkerJob::Job numbers the jobs.
// Its callers read nothing of eax, which the original leaves at the index.
void construct_job(MapJob* job, int32_t index);
} // namespace map

namespace scenario {

int32_t static_init();
void static_destroy();
// VER#'s title (0x0059b5a0), as strncpy keeps its first 63 bytes.
void set_title(BiqVersion* version, const char* title);
// The global object built (0x004c92d0): the BIQ data, the battle and the
// map, the whole object's vtable and no explosions' palette. It gives it
// back.
Scenario* construct(Scenario* s);
} // namespace scenario

} // namespace civ3


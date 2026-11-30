// The scenario file read (civ3/game/biq/scenario_file.cpp): the load sequence,
// which explodes the file into a temporary one, loads it, and takes the default
// rules where it has none; the loader, which reads the sections in any order
// and skips those the request mask does not have; VER#'s reset and reader;
// and the sum of a file that tells conquests.biq's rules apart; the writer
// and VER#'s writer (civ3/game/biq/scenario_writer.cpp); and the scenario in
// a saved game, its "BIC " record and the BIQ data after it
// (civ3/game/biq/saved_scenario.cpp). The other sections' readers are
// section_readers.h's, their writers section_writers.h's.
//
// A request mask is five words of bits, as the scenario's sections_loaded
// has them: word 0 the rules' sections, 1 the
// map's, 2 GAME and LEAD, 4 VER#, which the loader reads whatever the mask.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3::biq {

// bic__in_.tmp and bic__out.tmp removed: the scenario's destructor's, at
// the game's exit.
void remove_temp_files();

} // namespace civ3::biq


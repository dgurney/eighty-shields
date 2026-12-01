// The screens' start-up (civ3/ui/screens_start_up.cpp): what the scenario's
// start-up (civ3/game/start_up.cpp) asks of each global screen once, as the
// game starts, after their static constructors and before the main menu:
// their windows made over the screen of the size the scenario's run set,
// their parts placed around its middle, and their tables reset.
#pragma once

#include "civ3/game/map.h"
#include "civ3/ui/palace_view.h"
#include "civ3/by_value.h"
#include "civ3/ui/advisor_demographics.h"
#include "civ3/ui/advisors.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/map_renderer.h"

#include <utility>

namespace civ3::ui {

// The screens' part of the scenario's start-up, in its order: the main
// screen, the map's renderer over the whole screen, the advisors, the
// palace's view, the demographics, the aerial view, the city screen and
// the diplomacy screen.
void screens_start_up(Scenario* scenario);
// Its later part, after the lists by id: what the advisors say.
void advisor_words_start_up();

// Where a 1024 by 768 block in the screen's middle starts, as the start-ups
// place around it.
std::pair<int32_t, int32_t> centred_block_corner();

} // namespace civ3::ui


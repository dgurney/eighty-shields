// What WinMain (civ3/game/win_main.cpp) sets up before the game's run: the
// AI's flavours' preferences and the units' art's tables, lists and dimmed
// colour tables.
#pragma once

#include "civ3/exe_names.h"
#include "civ3/by_value.h"
#include "jgl/rect.h"

namespace civ3 {

struct GameState;

using UiRect = jgl::Rect;
struct UnitArt;

// WinMain's arguments (the instance, the previous one, the command line and
// the window's show state) are not read.
int32_t win_main(GameState&);

namespace flavors {
// The AI's flavours' preferences: FlavorRelationType, 0 to 4 (4 where it is
// outside), and FlavorRelationPortion and FlavorTechBasePortion, percentages
// (90 and 30 by default) kept as fractions (0x004406e0).
void read_prefs(GameState&);
} // namespace flavors

namespace unit_art {
// The units' art (globals::unit_art, 0x00405f90) cleared, its 0x88 set to
// the float 0.033 [guess: a frame's time, a 30th of a second], and its
// tables, lists and dimmed colours made.
// The rectangle of the screen that WinMain passes is not read. 0.
uint32_t set_up(UnitArt* art, UiRect* screen);
// By action and direction, the action whose animation plays and the
// direction it is drawn facing, and the directions mirrored (0x00406cf0).
void init_tables();
// The palettes' list and the sheets' list [guess], where there are none yet,
// and six empty sheets (0x00403730).
void init_lists();
// The four dimmed colour tables (globals::resource_shade, 0x00403d10): every
// colour of the screen's format at 4/8 to 7/8 of its brightness.
void build_dim_tables();
} // namespace unit_art

} // namespace civ3


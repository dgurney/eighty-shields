// What WinMain (civ3/game/win_main.cpp) sets up before the game's run: the
// AI's flavours' preferences and the units' art's tables, lists and dimmed
// colour tables.
#pragma once

#include "civ3/guest/override.h"
#include "civ3/guest/native.h"

namespace civ3 {

struct UiRect;
struct UnitArt;

int32_t win_main(rc::Cpu& c, uint32_t instance, uint32_t previous, gaddr<const char> command_line, int32_t show);

namespace flavors {
// The AI's flavours' preferences: FlavorRelationType, 0 to 4 (4 where it is
// outside), and FlavorRelationPortion and FlavorTechBasePortion, percentages
// (90 and 30 by default) kept as fractions (0x004406e0).
void read_prefs(rc::Cpu& c);
} // namespace flavors

namespace unit_art {
// The units' art (globals::unit_art, 0x00405f90) cleared, its 0x88 set to
// the float 0.033 [guess: a frame's time, a 30th of a second], and its
// tables, lists and dimmed colours made.
// The rectangle of the screen that WinMain passes is not read. 0.
uint32_t set_up(rc::Cpu& c, UnitArt art, UiRect screen);
// By action and direction, the action whose animation plays and the
// direction it is drawn facing, and the directions mirrored (0x00406cf0).
void init_tables(rc::Cpu& c);
// The palettes' list and the sheets' list [guess], where there are none yet,
// and six empty sheets (0x00403730).
void init_lists(rc::Cpu& c);
// The four dimmed colour tables (globals::resource_shade, 0x00403d10): every
// colour of the screen's format at 4/8 to 7/8 of its brightness.
void build_dim_tables(rc::Cpu& c);
} // namespace unit_art

} // namespace civ3

CIV3_NATIVE(stdcall, civ3::win_main, win_main);
CIV3_NATIVE(cdecl, civ3::flavors::read_prefs, flavor_prefs_read);
CIV3_NATIVE(thiscall, civ3::unit_art::set_up, unit_art_set_up);
CIV3_NATIVE(cdecl, civ3::unit_art::init_tables, unit_art_init_tables);
CIV3_NATIVE(cdecl, civ3::unit_art::init_lists, unit_art_init_lists);
CIV3_NATIVE(cdecl, civ3::unit_art::build_dim_tables, unit_art_build_dim_tables);

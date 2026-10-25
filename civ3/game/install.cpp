// What the game asks of its install (civ3/include/civ3/game/install.h).
//
// The original reads Min_Install under HKLM\SOFTWARE\Infogrames
// Interactive\Civilization III, which only a CD install sets; where it is
// set, the victory movies and the era music are looked for on a CD, found by
// a scan of the drives (Steam 0x00557850, GOG 0x0054c950). Neither the Steam
// nor the GOG install sets it, and the remaster is never a minimal install,
// so the scan stays recompiled and nothing reaches it
// (tools/recomp/data/areas.toml).

#include "civ3/game/install.h"

bool civ3::install::min_install(rc::Cpu&) { return false; }

CIV3_ADAPTER(min_install, civ3::install::min_install);

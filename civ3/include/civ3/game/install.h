// What the game asks of its install (civ3/game/install.cpp,
// docs/re/exe-os.md, 2): the original was installed from CDs, and a minimal
// install left the movies and the era music on them. The remaster's install
// is the Steam or GOG folder, which has them all.
#pragma once

#include "civ3/native.h"

namespace civ3::install {

// Whether the movies and the music are on a CD, which the original read from
// the registry's Min_Install: never.
bool min_install(rc::Cpu& c);

} // namespace civ3::install

CIV3_NATIVE(cdecl, civ3::install::min_install, min_install);

// What the game asks of its install, and the files it sees to at its start
// (civ3/game/install.cpp, docs/re/exe-os.md, 1.4, 2 and 3.4): the original
// was installed from CDs, and a minimal install left the movies and the era
// music on them. The remaster's install is the Steam or GOG folder, which
// has them all.
#pragma once

#include "civ3/native.h"

namespace civ3::install {

// Whether the movies and the music are on a CD, which the original read from
// the registry's Min_Install: never.
bool min_install(rc::Cpu& c);

// The start-up's folders, language, labels and fonts: the folders Saves,
// Saves\Auto and Scenarios made, the language from text\version.txt and the
// preferences' Language, the text labels with the popups' OK and Cancel, the
// explosions' palette, and fonts_init. true where the labels cannot be read.
bool startup_init(rc::Cpu& c);
// The popups' script file, the stale LSANS.fot removed, the font table made
// from LSANS.TTF (FONT_ERROR where it cannot be), the fonts of each size and
// style that the interface uses, and the controls' default fonts and colours.
void fonts_init(rc::Cpu& c);

} // namespace civ3::install

CIV3_NATIVE(cdecl, civ3::install::min_install, min_install);
CIV3_NATIVE(cdecl, civ3::install::startup_init, startup_init);
CIV3_NATIVE(cdecl, civ3::install::fonts_init, fonts_init);

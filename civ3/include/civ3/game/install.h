// What the game asks of its install, and the files it sees to at its start
// (civ3/game/install.cpp): the original
// was installed from CDs, and a minimal install left the movies and the era
// music on them. The remaster's install is the GOG folder, which has them
// all.
#pragma once

#include "civ3/by_value.h"

namespace civ3 { struct GameState; }

namespace civ3::install {

// Whether the movies and the music are on a CD, which the original read from
// the registry's Min_Install: never.
bool min_install();

// The start-up's folders, language, labels and fonts: the folders Saves,
// Saves\Auto and Scenarios made, the language from text\version.txt and the
// preferences' Language, the text labels with the popups' OK and Cancel, the
// explosions' palette, and the interface's start-up (its fonts). true where
// the labels cannot be read.
bool startup_init(GameState&);

} // namespace civ3::install


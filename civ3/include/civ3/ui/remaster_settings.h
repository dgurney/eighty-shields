// Remaster Settings popup (civ3/ui/screens/remaster_settings.cpp): edits the
// player-facing remaster settings (Fullscreen, Scale, SkipIntro) in
// civ3remaster.ini and conquests.ini's WindowsFileBox using the game's own
// controls, without the boxes the host can't honour. New code with no
// original address; never touches game rules or RNG.
#pragma once

namespace civ3::ui {

void remaster_settings_show();

} // namespace civ3::ui

// Remaster Settings popup (civ3/ui/screens/remaster_settings.cpp): edits the
// four player-facing remaster settings (Fullscreen, Scale, Filter, SkipIntro)
// in civ3remaster.ini using the game's own controls. New code with no original
// address; touches only the platform layer, never game rules or RNG.
#pragma once

namespace civ3::ui {

void remaster_settings_show();

} // namespace civ3::ui

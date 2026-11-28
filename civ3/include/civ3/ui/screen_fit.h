// The screen following the window (civ3/ui/screens/screen_fit.cpp): a new
// resolution taken at the main menu or on the main map, where nothing open
// keeps the old size.
#pragma once

namespace civ3::ui {

// Called each round of the main menu's wait.
void screen_fit_at_menu();
// Called each round of the main map's waits for the person's turn and of
// the network game.
void screen_fit_on_map();

} // namespace civ3::ui

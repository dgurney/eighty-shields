// The interface's art and settings let go of where the scenario's run ends
// (civ3/ui/art/scenario_art_free.cpp).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/main_screen.h"

namespace civ3::ui {

// The advisors' pictures and backgrounds released, each screen's rows and
// sprites freed through its slot 0x180 and its cursor refreshed, and the
// form reset (0x0049dad0, the run's).
void advisors_free_art(AdvisorsForm* advisors);
// The main screen's scroll speed written to the preferences' ScrollSpeed
// (0x004e2ae0).
void main_screen_save_scroll_speed(MainScreen* screen);
// The combo boxes' top bars' and buttons' sprites freed (0x0054a540).
void combo_art_free();
// The improvements' art (an array that operator new[] made, its count
// before it) destroyed and freed, then the units' icons deleted through
// their vector deleting destructor (0x0054ba70).
void interface_art_free();
// The improvements' art alone (0x0054c5c0).
void improvement_art_free();

} // namespace civ3::ui

// The interface's art and settings let go of where the scenario's run ends
// (civ3/ui/art/scenario_art_free.cpp).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/ui/main_screen.h"

namespace civ3::ui {

// The combo boxes' top bars' and buttons' sprites freed (0x0054a540).
void combo_art_free();
// The improvements' art (an array that operator new[] made, its count
// before it) destroyed and freed, then the units' icons deleted through
// their vector deleting destructor (0x0054ba70).
void interface_art_free();
// The improvements' art alone (0x0054c5c0).
void improvement_art_free();

} // namespace civ3::ui

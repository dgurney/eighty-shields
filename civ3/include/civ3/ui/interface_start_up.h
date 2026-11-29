// The interface's start-up (civ3/ui/controls/interface_start_up.cpp).
#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

// Once the text labels are read: the popups' Cancel (in upper case but in
// the mixed-case language) and OK, the start-up's art, and fonts_init.
void interface_start_up();
// The popups' script file, the stale LSANS.fot removed, the font table made
// from LSANS.TTF (FONT_ERROR where it cannot be), the fonts of each size and
// style that the interface uses, and the controls' default fonts and colours.
void fonts_init();

} // namespace civ3::ui

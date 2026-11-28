#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

void main_menu_choose();
// The items' text style and font set on the main screen's surface, as the
// menu's choice starts with them.
void main_menu_style();

void main_menu_click(int32_t, int32_t);

uint32_t main_menu_pick(int32_t item);

uint32_t main_menu_draw();

} // namespace civ3::ui

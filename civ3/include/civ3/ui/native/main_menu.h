#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

void main_menu_choose();

void main_menu_click(int32_t, int32_t);

uint32_t main_menu_pick(int32_t item);

uint32_t main_menu_draw();

} // namespace civ3::ui


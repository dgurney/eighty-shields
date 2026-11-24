#pragma once

#include "civ3/guest/native.h"

namespace civ3::ui {

void main_menu_choose(rc::Cpu& c);

void main_menu_click(rc::Cpu& c, int32_t, int32_t);

uint32_t main_menu_pick(rc::Cpu& c, int32_t item);

uint32_t main_menu_draw(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::main_menu_choose, main_menu_choose);
CIV3_NATIVE(cdecl, civ3::ui::main_menu_click, main_menu_click);
CIV3_NATIVE(cdecl, civ3::ui::main_menu_pick, main_menu_pick);
CIV3_NATIVE(cdecl, civ3::ui::main_menu_draw, main_menu_draw);

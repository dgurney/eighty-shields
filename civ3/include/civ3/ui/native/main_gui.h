#pragma once

#include "civ3/guest/native.h"

namespace civ3 { struct MainGui; struct CommandButton; }

namespace civ3::ui {

CommandButton command_button_construct(rc::Cpu& c, CommandButton button);
void main_gui_right_up(rc::Cpu& c, MainGui gui, uint32_t unused_arg_0, uint32_t unused_arg_1);
void main_gui_drop_hand_cursor(rc::Cpu& c, MainGui gui, uint32_t unused_arg_0, uint32_t unused_arg_1);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::command_button_construct, command_button_construct);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_right_up, main_gui_right_up);
CIV3_NATIVE(thiscall, civ3::ui::main_gui_drop_hand_cursor, main_gui_drop_hand_cursor);

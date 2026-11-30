#pragma once

#include "civ3/guest/native.h"

namespace civ3 { struct MainGui; struct CommandButton; }

namespace civ3::ui {

CommandButton* command_button_construct(CommandButton* button);
void main_gui_right_up(MainGui* gui, uint32_t unused_arg_0, uint32_t unused_arg_1);
void main_gui_drop_hand_cursor(MainGui* gui, uint32_t unused_arg_0, uint32_t unused_arg_1);

} // namespace civ3::ui

#pragma once

#include "civ3/guest/native.h"

namespace civ3 { struct MainGui; struct CommandButton; }

namespace civ3::ui {

CommandButton* command_button_construct(CommandButton* button);

} // namespace civ3::ui

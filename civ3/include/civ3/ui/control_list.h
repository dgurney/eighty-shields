// Circular control-list ownership shared by windows and the list destructor.
#pragma once
#include "civ3/ui/controls.h"
namespace civ3::ui {
void clear_control_list(rc::Cpu& c, ControlList list);
} // namespace civ3::ui

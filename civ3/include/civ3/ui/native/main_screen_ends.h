#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"

namespace civ3 {
struct Animator;
class SavedFields;
}

namespace civ3::ui {

void main_gui_destruct(rc::Cpu& c, MainGui self);
void animator_destruct(rc::Cpu& c, Animator self);
void console_fields(DataIO io, const SavedFields& fields);
void main_screen_destruct(rc::Cpu& c, MainScreen self);
MainScreen main_screen_construct(rc::Cpu& c, MainScreen self);

void command_button_destruct(rc::Cpu& c, Button button);
void progress_window_destruct(rc::Cpu& c, Form form);
void map_message_destruct(rc::Cpu& c, MapMessage message);
MapMessage map_message_delete(rc::Cpu& c, MapMessage message, uint32_t flags);
void map_list_destroy_range(rc::Cpu& c, gaddr<Point16> first, gaddr<Point16> last);

} // namespace civ3::ui

CIV3_NATIVE(thiscall, civ3::ui::main_gui_destruct, main_gui_destruct);
CIV3_NATIVE(thiscall, civ3::ui::animator_destruct, animator_destruct);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_destruct, main_screen_destruct);
CIV3_NATIVE(thiscall, civ3::ui::main_screen_construct, main_screen_construct);
CIV3_NATIVE(thiscall, civ3::ui::command_button_destruct, command_button_destruct);
CIV3_NATIVE(thiscall, civ3::ui::progress_window_destruct, progress_window_destruct);
CIV3_NATIVE(thiscall, civ3::ui::map_message_destruct, map_message_destruct);
CIV3_NATIVE(thiscall, civ3::ui::map_message_delete, map_message_delete);
CIV3_NATIVE(stdcall, civ3::ui::map_list_destroy_range, map_list_destroy_range);

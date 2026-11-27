#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"

namespace civ3 {
struct Animator;
class SavedFields;
}

namespace civ3::ui {

void main_gui_destruct(MainGui self);
void animator_destruct(Animator self);
void console_fields(DataIO io, const SavedFields& fields);
void main_screen_destruct(MainScreen self);
MainScreen main_screen_construct(MainScreen self);

void command_button_destruct(Button button);
void progress_window_destruct(Form form);
void map_message_destruct(MapMessage message);
MapMessage map_message_delete(MapMessage message, uint32_t flags);
void map_list_destroy_range(gaddr<Point16> first, gaddr<Point16> last);

} // namespace civ3::ui


// The file window as the Save and Load dialogs (civ3/game/save/save_dialogs.cpp)
// make it: its caption and its show for a save or a load.

#include "civ3/engine/sprites.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/window.h"
#include "civ3/game/labels.h"
#include "civ3/text.h"
#include "civ3/exe_names.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/file_browser.h"
#include "civ3/ui/file_window.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

#include <algorithm>
#include <string_view>

namespace {

using civ3::FileWindow;

} // namespace

// The window made over the main screen, with its caption: at most 0xff
// bytes of the label at `caption` and a NUL, as lstrcpynA copies.
void civ3::FileWindow::create_titled(uint32_t caption) {
	FileWindow* window = this;
	window->create();
	window->title.assign_capped((labels::get(civ3::game_state, caption)), sizeof(FileWindow::title));
}

char* civ3::FileWindow::save() {
	FileWindow* self = this;
	open_file_window() = self;
	return self->browser.save();
}

char* civ3::FileWindow::load() {
	FileWindow* self = this;
	open_file_window() = self;
	return self->browser.load();
}


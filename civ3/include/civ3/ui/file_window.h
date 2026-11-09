// The game's file window: the form that the Save and Load dialogs show the
// file browser (civ3/include/civ3/ui/file_browser.h) in, unless
// conquests.ini has WindowsFileBox. Its constructor (0x004a0110) makes its
// form, browser and scroll bar; its window is made over the main screen
// (0x004a0180) only where the main screen shows. The Save dialog and the
// load keep one on their stacks and inline its destructor, each to its own
// depth.
#pragma once

#include "civ3/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/file_browser.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/view.h"

namespace civ3 {

struct FileWindowLayout {
	embed<Form> form;                  // 0x0000, vtables file_window_vtable and file_window_surface_vtable
	char title[0x100];                 // 0x0574, the window's caption: "Save Game" or "Load Game"
	embed<FileBrowser> browser;        // 0x0674
	embed<ScrollBar> scroll_bar;       // 0x3b30
};
static_assert(offsetof(FileWindowLayout, title) == 0x0574);
static_assert(offsetof(FileWindowLayout, browser) == 0x0674);
static_assert(offsetof(FileWindowLayout, scroll_bar) == 0x3b30);
static_assert(sizeof(FileWindowLayout) == 0x4ef0);

struct FileWindow : View<FileWindow, FileWindowLayout> {
	using View::View;
	CIV3_FIELDS(form, title, browser, scroll_bar)
};

namespace ui {

// The browser run to save (0x004a0650) or to load (0x004a0670) a file,
// with the window as file_window_open while it runs (its row callback's,
// file_window_row_icon): file_browser_save's and file_browser_load's
// result, the file's path or none.
gaddr<char> file_window_save(rc::Cpu& c, FileWindow self);
gaddr<char> file_window_load(rc::Cpu& c, FileWindow self);

} // namespace ui

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::file_window_save, file_window_save);
CIV3_NATIVE(thiscall, civ3::ui::file_window_load, file_window_load);

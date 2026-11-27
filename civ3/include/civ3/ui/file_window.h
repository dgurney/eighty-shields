// The game's file window: the form that the Save and Load dialogs show the
// file browser (civ3/include/civ3/ui/file_browser.h) in, unless
// conquests.ini has WindowsFileBox. Its constructor (0x004a0110) makes its
// form, browser and scroll bar; its window is made over the main screen
// (0x004a0180) only where the main screen shows. The Save dialog and the
// load keep one on their stacks and inline its destructor, each to its own
// depth.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/file_browser.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct FileWindowLayout {
	embed<Form> form;                  // 0x0000, vtables file_window_vtable and file_window_surface_vtable
	char title[0x100];                 // 0x0574, the window's caption: "Save Game" or "Load Game"
	embed<FileBrowser> browser;        // 0x0674
	embed<ScrollBar> scroll_bar;       // 0x3b30
};
// Original FileWindowLayout.title = 0x0574.
// Original FileWindowLayout.browser = 0x0674.
// Original FileWindowLayout.scroll_bar = 0x3b30.
// Original FileWindowLayout size = 0x4ef0.
struct FileWindow : View<FileWindow, FileWindowLayout> {
	using View::View;
	CIV3_FIELDS(form, title, browser, scroll_bar)
};

CIV3_GLOBAL(open_file_window, file_window_open, gaddr<FileWindow>);

namespace ui {

// The browser run to save (0x004a0650) or to load (0x004a0670) a file,
// with the window as file_window_open while it runs (its row callback's,
// file_window_row_icon): file_browser_save's and file_browser_load's
// result, the file's path or none.
gaddr<char> file_window_save(FileWindow self);
gaddr<char> file_window_load(FileWindow self);
// Its constructor (0x004a0110) and its window's making (0x004a0180)
// (civ3/ui/file_window.cpp).
FileWindow file_window_construct(FileWindow self);
void file_window_create(FileWindow self);
// Its vtable's slots: shown (0x004a0690), closed (0x004a07c0), a key
// (0x004a0800), the list's choice (0x004a0860), its scroll bar's making
// (0x004a0940) and its paint (0x004a09a0).
void file_window_show(FileWindow self, uint32_t unused);
void file_window_hide(FileWindow self);
void file_window_key_down(FileWindow self, uint32_t arg, uint32_t key);
void file_window_chosen(FileWindow self, uint32_t unused);
ScrollBar file_window_make_scroll_bar(FileWindow self);
void file_window_paint(FileWindow self);
// Its destructor (0x004a0c60) and deleting destructor (0x004a0c40), and the
// browser's (0x004a0a10, 0x004a0bb0).
void file_window_destruct(FileWindow self);
FileWindow file_window_delete(FileWindow self, uint32_t flags);
void file_browser_destruct(FileBrowser self);
FileBrowser file_browser_delete(FileBrowser self, uint32_t flags);

void file_window_clicked(FileWindow self, int32_t id);
void file_window_ok(FileWindow self, uint32_t flags);
uint32_t file_window_list_slot_e4(FileWindow self, int32_t how, int32_t value);
uint32_t file_window_list_slot_e8(FileWindow self, int32_t how, int32_t value);
FileWindow file_window_surface_delete(Surface surface, uint32_t flags);

} // namespace ui

} // namespace civ3


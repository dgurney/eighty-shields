// Save/Load dialog form hosting FileBrowser (constructor 0x004a0110).
#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/file_browser.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct FileWindow : Form {
	Vtable class_vtable() const override;
	Vtable surface_class() const override;
	void delete_instance(uint32_t) override;
	uint32_t invoke_button(int32_t) override;
	ScrollBar* make_scroll_bar() override;
	uint32_t translate_control_value(uint32_t) override;
	uint32_t scroll_tracked(int32_t, int32_t) override;
	uint32_t scroll_moved(int32_t, int32_t) override;
	void list_selection(int32_t) override;
	void list_row_chosen(int32_t) override;
	uint32_t close() override;
	uint32_t key_down(uint32_t, int32_t) override;
	uint32_t open(uint32_t) override;
	void paint() override;
	void delete_owned(uint32_t) override;
	FixedString<0x100> title;          // 0x0574
	FileBrowser browser;        // 0x0674
	ScrollBar scroll_bar;       // 0x3b30
	CIV3_FIELDS(title, browser, scroll_bar)
};

namespace ui {

// 0x004a0650 / 0x004a0670
char* file_window_save(FileWindow* self);
char* file_window_load(FileWindow* self);
// The Save and Load dialogs' window (save_file_dialog, load_game_dialog):
// made with a caption label's text, and the destructor each inlines where
// it ends, as the load's cancel, the save and the load end it.
void file_window_create_titled(FileWindow* window, uint32_t caption);
void file_window_destruct_cancelled(FileWindow* window);
void file_window_destruct_saved(FileWindow* window);
void file_window_destruct_loaded(FileWindow* window);
// 0x004a0110 / 0x004a0180
FileWindow* file_window_construct(FileWindow* self);
void file_window_create(FileWindow* self);
// 0x004a0690 / 0x004a07c0 / 0x004a0800 / 0x004a0860 / 0x004a0940 / 0x004a09a0
void file_window_show(FileWindow* self, uint32_t unused);
void file_window_hide(FileWindow* self);
void file_window_key_down(FileWindow* self, uint32_t arg, uint32_t key);
void file_window_chosen(FileWindow* self, uint32_t unused);
ScrollBar* file_window_make_scroll_bar(FileWindow* self);
void file_window_paint(FileWindow* self);
// 0x004a0c60 / 0x004a0c40 / 0x004a0a10 / 0x004a0bb0
void file_window_destruct(FileWindow* self);
FileWindow* file_window_delete(FileWindow* self, uint32_t flags);
void file_browser_destruct(FileBrowser* self);
FileBrowser* file_browser_delete(FileBrowser* self, uint32_t flags);

void file_window_clicked(FileWindow* self, int32_t id);
void file_window_ok(FileWindow* self, uint32_t flags);
uint32_t file_window_list_slot_e4(FileWindow* self, int32_t how, int32_t value);
uint32_t file_window_list_slot_e8(FileWindow* self, int32_t how, int32_t value);
FileWindow* file_window_surface_delete(Surface* surface, uint32_t flags);

} // namespace ui

} // namespace civ3


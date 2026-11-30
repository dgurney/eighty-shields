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

	// 0x004a0650 / 0x004a0670
	char* save();
	char* load();
	// The Save and Load dialogs' window (save_file_dialog, load_game_dialog):
	// made with a caption label's text, and the destructor each inlines where
	// it ends, as the load's cancel, the save and the load end it.
	void create_titled(uint32_t caption);
	void destruct_cancelled();
	void destruct_saved();
	void destruct_loaded();
	void create();
	// 0x004a0690 / 0x004a07c0 / 0x004a0800 / 0x004a0860 / 0x004a0940 / 0x004a09a0
	void show(uint32_t unused);
	void hide();
	void on_key(uint32_t arg, uint32_t key);
	void chosen(uint32_t unused);
	// 0x004a0c60 / 0x004a0c40 / 0x004a0a10 / 0x004a0bb0
	void destruct();
	void clicked(int32_t id);
	void ok(uint32_t flags);
	uint32_t list_slot_e4(int32_t how, int32_t value);
	uint32_t list_slot_e8(int32_t how, int32_t value);
};

namespace ui {

// 0x004a0110 / 0x004a0180
FileWindow* file_window_construct(FileWindow* self);

} // namespace ui

} // namespace civ3


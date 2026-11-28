#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/guest/native.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/view.h"

// In-game file browser (used unless conquests.ini sets WindowsFileBox).
// Navigates by changing the working directory and restores it on close.
namespace civ3 {

struct FileBrowserSettingsLayout {
	uint32_t flags;
	embed<UiRect> list, field, ok, cancel;
};
static_assert(offsetof(FileBrowserSettingsLayout, list) == 4);
static_assert(offsetof(FileBrowserSettingsLayout, cancel) == 0x34);
static_assert(sizeof(FileBrowserSettingsLayout) == 0x44);

struct FileBrowserSettings : View<FileBrowserSettings, FileBrowserSettingsLayout> {
	using View::View;
	CIV3_FIELDS(flags, list, field, ok, cancel)
};

CIV3_GLOBAL(the_file_browser_settings, file_browser_settings, FileBrowserSettings);

// File browser state (0x34bc bytes).
struct FileBrowserLayout {
	vptr vtable;                       // 0x000
	uint32_t flags;                    // 0x004, FileBrowser::Flag
	embed<Sprite> sprite;              // 0x008
	char folder[0x104];                // 0x034, previous directory for rollback
	char opened_in[0x104];             // 0x138, directory restored on close (also holds jackal.txt)
	char path[0x104];                  // 0x23c, selected full path
	char name[0x104];                  // 0x340, selected filename
	char file[0x104];                  // 0x444, initial filename
	int32_t extension_count;           // 0x548, up to 4
	char extensions[0x14];             // 0x54c, extension_size bytes each (with leading '.')
	uint8_t pad1[0x565 - 0x560];
	char start_folder[0x104];          // 0x565, initial/remembered directory
	uint8_t pad2[0x66c - 0x669];
	int32_t state;                     // 0x66c, FileBrowser::State
	gaddr<Window> window;              // 0x670
	embed<UiRect> list_rect;           // 0x674
	embed<UiRect> field_rect;          // 0x684
	embed<Button> ok_button;           // 0x694
	embed<Button> cancel_button;       // 0xd68
	embed<TextField> field;            // 0x143c
	embed<ListBox> list;               // 0x2de0
	uint32_t list_window;              // 0x34b8, the original's hidden LISTBOX window, which is not made
};
struct FileBrowser : View<FileBrowser, FileBrowserLayout> {
	using View::View;
	CIV3_FIELDS(vtable, flags, folder, opened_in, path, name, file, extension_count, extensions, start_folder,
	            state, window, sprite, list_rect, field_rect, ok_button, cancel_button, field, list, list_window)

	static constexpr uint32_t sprite_at = offsetof(Layout, sprite), ok_at = offsetof(Layout, ok_button), cancel_at = offsetof(Layout, cancel_button), field_at = offsetof(Layout, field), extension_size = 5;

	enum Flag : uint32_t {
		own_icons = 0x1,               // load icons from jackal.pcx
		files_only = 0x4,              // hide folders
	};
	enum State : int32_t {
		saving = 100,
		loading = 200,
		cancelled = 300,
	};
	enum Control : int32_t {
		ok = -1,
		cancel = -2,
		up = 3,
	};

	gaddr<char> extension(int32_t k) const {
		return (civ3::bytes_of(*this) + static_cast<uint32_t>(offsetof(FileBrowserLayout, extensions) + extension_size * k)).ptr<char>();
	}
};

namespace ui {

gaddr<char> file_browser_save(FileBrowser self);
// 0x00629440
gaddr<char> file_browser_load(FileBrowser self);
int32_t file_browser_list(FileBrowser self, gaddr<const char> folder);
void file_browser_accept(FileBrowser self);
// 0x0062abe0
void file_browser_clicked(FileBrowser self, int32_t id);
// 0x00628c20
FileBrowser file_browser_construct(FileBrowser self);
// 0x00628cf0
void file_browser_close(FileBrowser self);
// 0x006290d0: loads icons from jackal.pcx.
int32_t file_browser_load_icons();
// 0x00629620
int32_t file_browser_add_extension(FileBrowser self, gaddr<const char> extension);
// 0x006297f0
int32_t file_browser_set_start_folder(FileBrowser self, gaddr<const char> folder);
// 0x006296c0
int32_t file_browser_set_file(FileBrowser self, gaddr<const char> path);
// 0x00629860: true if name does not match any configured extension.
bool file_browser_hides(FileBrowser self, gaddr<const char> name);
// 0x0062abc0
uint32_t file_browser_cancel(FileBrowser self);
// 0x0062ac80
void file_browser_ok(FileBrowser self, uint32_t);

} // namespace ui
} // namespace civ3

namespace civ3::ui {

uint32_t file_browser_open(FileBrowser self, uint32_t unused, Window parent, FileBrowserSettings settings, uint32_t flags);
void file_browser_row_icon(Form form, uint32_t kind, uint32_t row, int32_t x, int32_t y, int32_t height);
void file_window_row_icon(Form form, uint32_t kind, uint32_t row, int32_t x, int32_t y, int32_t height);

uint32_t file_browser_folder_icon_initialize();
Sprite file_browser_folder_icon_construct();
uint32_t file_browser_folder_icon_register();
uint32_t file_browser_folder_icon_destroy();
uint32_t file_browser_file_icon_initialize();
Sprite file_browser_file_icon_construct();
uint32_t file_browser_file_icon_register();
uint32_t file_browser_file_icon_destroy();
uint32_t file_browser_up_icon_initialize();
Sprite file_browser_up_icon_construct();
uint32_t file_browser_up_icon_register();
uint32_t file_browser_up_icon_destroy();

} // namespace civ3::ui

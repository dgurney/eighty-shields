#pragma once

#include "civ3/guest/native.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/view.h"

// In-game file browser (used unless conquests.ini sets WindowsFileBox).
// Navigates by changing the working directory and restores it on close.
namespace civ3 {

struct FileBrowserSettings {
	uint32_t flags;
	UiRect list, field, ok, cancel;
	CIV3_FIELDS(flags, list, field, ok, cancel)
};
static_assert(offsetof(FileBrowserSettings, list) == 4);
static_assert(offsetof(FileBrowserSettings, cancel) == 0x34);
static_assert(sizeof(FileBrowserSettings) == 0x44);

// File browser state (0x34bc bytes).
struct FileBrowser {
	virtual Vtable class_vtable() const;
	Vtable vtable() const { return class_vtable(); }
	// (flags): the scalar deleting destructor.
	virtual void delete_with(uint32_t flags);
	uint32_t flags;                    // 0x004, FileBrowser::Flag
	Sprite sprite;              // 0x008
	FixedString<0x104> folder;         // 0x034, previous directory for rollback
	FixedString<0x104> opened_in;      // 0x138, directory restored on close (also holds jackal.txt)
	FixedString<0x104> path;           // 0x23c, selected full path
	FixedString<0x104> name;           // 0x340, selected filename
	FixedString<0x104> file;           // 0x444, initial filename
	int32_t extension_count;           // 0x548, up to 4
	FixedString<0x14> extensions;      // 0x54c, extension_size bytes each (with leading '.')
	uint8_t pad1[0x565 - 0x560];
	FixedString<0x104> start_folder;   // 0x565, initial/remembered directory
	uint8_t pad2[0x66c - 0x669];
	int32_t state;                     // 0x66c, FileBrowser::State
	Window* window;              // 0x670
	UiRect list_rect;           // 0x674
	UiRect field_rect;          // 0x684
	Button ok_button;           // 0x694
	Button cancel_button;       // 0xd68
	TextField field;            // 0x143c
	ListBox list;               // 0x2de0
	uint32_t list_window;              // 0x34b8, the original's hidden LISTBOX window, which is not made
	CIV3_FIELDS(vtable, flags, folder, opened_in, path, name, file, extension_count, extensions, start_folder,
	            state, window, sprite, list_rect, field_rect, ok_button, cancel_button, field, list, list_window)

	static const uint32_t sprite_at, ok_at, cancel_at, field_at, extension_size;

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

	char* extension(int32_t k) {
		return extensions.ptr() + static_cast<int32_t>(extension_size * k);
	}
};
inline constexpr uint32_t FileBrowser::sprite_at = offsetof(FileBrowser, sprite);
inline constexpr uint32_t FileBrowser::ok_at = offsetof(FileBrowser, ok_button);
inline constexpr uint32_t FileBrowser::cancel_at = offsetof(FileBrowser, cancel_button);
inline constexpr uint32_t FileBrowser::field_at = offsetof(FileBrowser, field);
inline constexpr uint32_t FileBrowser::extension_size = 5;

namespace ui {

char* file_browser_save(FileBrowser* self);
// 0x00629440
char* file_browser_load(FileBrowser* self);
int32_t file_browser_list(FileBrowser* self, const char* folder);
void file_browser_accept(FileBrowser* self);
// 0x0062abe0
void file_browser_clicked(FileBrowser* self, int32_t id);
// 0x00628c20
FileBrowser* file_browser_construct(FileBrowser* self);
// 0x00628cf0
void file_browser_close(FileBrowser* self);
// 0x006290d0: loads icons from jackal.pcx.
int32_t file_browser_load_icons();
// 0x00629620
int32_t file_browser_add_extension(FileBrowser* self, const char* extension);
// 0x006297f0
int32_t file_browser_set_start_folder(FileBrowser* self, const char* folder);
// 0x006296c0
int32_t file_browser_set_file(FileBrowser* self, const char* path);
// 0x00629860: true if name does not match any configured extension.
bool file_browser_hides(FileBrowser* self, const char* name);
// 0x0062abc0
uint32_t file_browser_cancel(FileBrowser* self);
// 0x0062ac80
void file_browser_ok(FileBrowser* self, uint32_t);

} // namespace ui
} // namespace civ3

namespace civ3::ui {

uint32_t file_browser_open(FileBrowser* self, uint32_t unused, Window* parent, FileBrowserSettings* settings, uint32_t flags);
void file_browser_row_icon(Form* form, uint32_t kind, uint32_t row, int32_t x, int32_t y, int32_t height);
void file_window_row_icon(Form* form, uint32_t kind, uint32_t row, int32_t x, int32_t y, int32_t height);

uint32_t file_browser_folder_icon_initialize();
Sprite* file_browser_folder_icon_construct();
uint32_t file_browser_folder_icon_register();
uint32_t file_browser_folder_icon_destroy();
uint32_t file_browser_file_icon_initialize();
Sprite* file_browser_file_icon_construct();
uint32_t file_browser_file_icon_register();
uint32_t file_browser_file_icon_destroy();
uint32_t file_browser_up_icon_initialize();
Sprite* file_browser_up_icon_construct();
uint32_t file_browser_up_icon_register();
uint32_t file_browser_up_icon_destroy();

} // namespace civ3::ui

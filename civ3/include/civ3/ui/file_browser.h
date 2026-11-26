// The file browser: jackal's window of a folder's files and folders, with a
// text field and OK and Cancel buttons, which the Save and Load screens show
// unless conquests.ini has WindowsFileBox. It moves between folders by
// changing the current directory (the platform's), and sets it back as it
// closes.
#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/guest/native.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/view.h"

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

// The browser, 0x34bc bytes, of the window (the file window's form) that it
// is drawn in.
struct FileBrowserLayout {
	vptr vtable;                       // 0x000, its slot 0 the destructor
	uint32_t flags;                    // 0x004, FileBrowser::Flag, from its making
	embed<Sprite> sprite;              // 0x008
	// The current directory before its last move, to go back to where the
	// move fails, and as it closes without being cancelled.
	char folder[0x104];                // 0x034
	// The current directory it was opened in, which it sets back as it
	// closes, and which the popups' script, jackal.txt, is read from.
	char opened_in[0x104];             // 0x138
	// What it was closed with: the file's path, and its name alone.
	char path[0x104];                  // 0x23c
	char name[0x104];                  // 0x340
	// The file it opens on: a name in start_folder (set with the folder),
	// the first extension added where it has none.
	char file[0x104];                  // 0x444
	// The extensions it shows, with their dots, up to
	// four of up to four characters; all files without one.
	int32_t extension_count;           // 0x548
	char extensions[0x14];             // 0x54c, of FileBrowser::extension_size bytes each
	uint8_t pad1[0x565 - 0x560];
	// The folder it opens in: "." from its constructor,
	// and the one it was in as it closed without being cancelled.
	char start_folder[0x104];          // 0x565
	uint8_t pad2[0x66c - 0x669];
	int32_t state;                     // 0x66c, FileBrowser::State
	gaddr<Window> window;              // 0x670, the form it is drawn in, a Window; null before it is made
	// The places of its list box and text field [guess] (0x674), its OK
	// and Cancel buttons (0x694, 0xd68) and its text field (0x143c).
	embed<UiRect> list_rect;            // 0x674
	embed<UiRect> field_rect;           // 0x684
	embed<Button> ok_button;           // 0x694
	embed<Button> cancel_button;       // 0xd68
	embed<TextField> field;            // 0x143c
	embed<ListBox> list;               // 0x2de0
	uint32_t hwnd;                     // 0x34b8, an invisible LISTBOX window that nothing uses
};
static_assert(offsetof(FileBrowserLayout, flags) == 0x004);
static_assert(offsetof(FileBrowserLayout, folder) == 0x034);
static_assert(offsetof(FileBrowserLayout, opened_in) == 0x138);
static_assert(offsetof(FileBrowserLayout, path) == 0x23c);
static_assert(offsetof(FileBrowserLayout, name) == 0x340);
static_assert(offsetof(FileBrowserLayout, file) == 0x444);
static_assert(offsetof(FileBrowserLayout, extension_count) == 0x548);
static_assert(offsetof(FileBrowserLayout, extensions) == 0x54c);
static_assert(offsetof(FileBrowserLayout, start_folder) == 0x565);
static_assert(offsetof(FileBrowserLayout, state) == 0x66c);
static_assert(offsetof(FileBrowserLayout, window) == 0x670);
static_assert(offsetof(FileBrowserLayout, sprite) == 0x008);
static_assert(offsetof(FileBrowserLayout, ok_button) == 0x694);
static_assert(offsetof(FileBrowserLayout, cancel_button) == 0xd68);
static_assert(offsetof(FileBrowserLayout, field) == 0x143c);
static_assert(offsetof(FileBrowserLayout, list) == 0x2de0);
static_assert(offsetof(FileBrowserLayout, hwnd) == 0x34b8);
static_assert(sizeof(FileBrowserLayout) == 0x34bc);

struct FileBrowser : View<FileBrowser, FileBrowserLayout> {
	using View::View;
	CIV3_FIELDS(vtable, flags, folder, opened_in, path, name, file, extension_count, extensions, start_folder,
	            state, window, sprite, list_rect, field_rect, ok_button, cancel_button, field, list, hwnd)

	// Its parts: a sprite nothing draws [guess], OK and Cancel, the text field.
	static constexpr uint32_t sprite_at = 0x8, ok_at = 0x694, cancel_at = 0xd68, field_at = 0x143c, extension_size = 5;

	enum Flag : uint32_t {
		own_icons = 0x1,               // its icons read from jackal.pcx as it is made
		files_only = 0x4,              // no folders shown, nor moved to
	};
	// `state`: what it was opened for, or that it was cancelled.
	enum State : int32_t {
		saving = 100,
		loading = 200,
		cancelled = 300,
	};
	// The ids of the controls whose clicks its window passes on
	// (file_browser_clicked).
	enum Control : int32_t {
		ok = -1,
		cancel = -2,
		up = 3,                        // the folder above [guess: Backspace's]
	};

	gaddr<char> extension(int32_t k) const {
		return (civ3::bytes_of(*this) + static_cast<uint32_t>(offsetof(FileBrowserLayout, extensions) + extension_size * k)).ptr<char>();
	}
};

namespace ui {

// The browser run to save or to load (0x00629440) a
// file: opened in the game's folder, it lists its start folder and selects
// its file (to save, a file that is not there is put in its text field
// instead), and runs its window's modal loop. Then, where it was not
// cancelled, its start folder is the one it was in. The file's path, or
// none where it was cancelled or has no window.
gaddr<char> file_browser_save(rc::Cpu& c, FileBrowser self);
gaddr<char> file_browser_load(rc::Cpu& c, FileBrowser self);

// The browser moved to `folder` (from the one it shows, as Windows resolves
// a path from the current directory) and its folders and files listed in
// its list box: the folders first, ".." among them where
// there is a folder above (also in its text field), each sorted without
// case, and the files with its extensions. Where `folder` is not one, the
// folder it was in is listed anew. 1 where it moved, 0 where it did not or
// none is given, and 1 where its list box cannot be set up.
int32_t file_browser_list(rc::Cpu& c, FileBrowser self, gaddr<const char> folder);

// The browser's OK: the name in its text field, or the
// row chosen in its list box, is a folder to move to or a file (its
// extensions tried where it has none). A file closes the browser with its
// path, unless it is not there to load, or is there to save but the player
// keeps it, or has a character that a name cannot have, which a popup says
// (the script jackal.txt); the focus goes back to the control that had it.
void file_browser_accept(rc::Cpu& c, FileBrowser self);

// A control of its window clicked (0x0062abe0, FileBrowser::Control):
// OK accepts, Cancel closes the browser cancelled, and up moves to the
// folder above.
void file_browser_clicked(rc::Cpu& c, FileBrowser self, int32_t id);

// The constructor (0x00628c20): its parts made, no file or extensions,
// "." to start in, no window or LISTBOX.
FileBrowser file_browser_construct(rc::Cpu& c, FileBrowser self);

// Its close (0x00628cf0): its buttons, text field and list box reset, its
// strings as the constructor leaves them, its icons released, and its
// LISTBOX destroyed.
void file_browser_close(rc::Cpu& c, FileBrowser self);

// Its icons read from jackal.pcx (0x006290d0), or blank ones where it cannot
// be read: 0, or the first failure's error. Its callers pass the browser in
// ecx, which it does not read.
int32_t file_browser_load_icons(rc::Cpu& c);

// Its extensions' setter (0x00629620): `extension`, with its dot,
// added: 0, or 1 where it has four, 0x10 where there is none and 3 where it
// is longer than four bytes.
int32_t file_browser_add_extension(rc::Cpu& c, FileBrowser self, gaddr<const char> extension);

// The folder it opens in set (0x006297f0), or cleared where there is none:
// 0, or 3 where it is longer than 0x104 bytes.
int32_t file_browser_set_start_folder(rc::Cpu& c, FileBrowser self, gaddr<const char> folder);

// The file it opens on set from a path (0x006296c0), or cleared: its name
// after its last '\', and the folder before it as its start folder (none
// for a path without a folder), with the '\' of a drive's folder. 0, or 3
// where it is longer than 0x104 bytes.
int32_t file_browser_set_file(rc::Cpu& c, FileBrowser self, gaddr<const char> path);

// Whether a file of `name` is left out of its list (0x00629860): where it
// has extensions, one whose name has none of them, without case, after its
// last '.'.
bool file_browser_hides(rc::Cpu& c, FileBrowser self, gaddr<const char> name);

// Cancel (0x0062abc0): it closes cancelled.
uint32_t file_browser_cancel(rc::Cpu& c, FileBrowser self);

// OK (0x0062ac80), whose argument nothing reads.
void file_browser_ok(rc::Cpu& c, FileBrowser self, uint32_t);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::file_browser_save, file_browser_save);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_load, file_browser_load);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_list, file_browser_list);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_accept, file_browser_accept);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_clicked, file_browser_clicked);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_construct, file_browser_construct);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_close, file_browser_close);
CIV3_NATIVE(cdecl, civ3::ui::file_browser_load_icons, file_browser_load_icons);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_add_extension, file_browser_add_extension);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_set_start_folder, file_browser_set_start_folder);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_set_file, file_browser_set_file);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_hides, file_browser_hides);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_cancel, file_browser_cancel);
CIV3_NATIVE(thiscall, civ3::ui::file_browser_ok, file_browser_ok);

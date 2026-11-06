// The engine's Windows file box (civ3/engine/file_dialog.cpp,
// docs/re/exe-os.md, 3.6): the Save and Load screens' dialog where
// conquests.ini has WindowsFileBox, which the original shows with Windows'
// common dialogs and the remaster with the host's (platform/dialog.h).
#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

struct FileDialogLayout {
	uint32_t vtable;                   // 0x000
	char file[0x104];                  // 0x004, the file chosen, its whole path, or the one to start at
	char title[0x104];                 // 0x108, the file's name and extension, or the one to start at
	uint8_t unknown_20c[0x104];        // 0x20c, cleared by the constructor, read by nothing else
	char filter[0x104];                // 0x310, pairs of a description and its patterns, an empty string after them
	gaddr<char> filter_end;            // 0x414, where the next pair goes: the empty string after the last
	char extension[4];                 // 0x418, given to a name without one, or none
	char folder[0x104];                // 0x41c, the folder to start in, or none for the current one
};
static_assert(offsetof(FileDialogLayout, file) == 0x004);
static_assert(offsetof(FileDialogLayout, title) == 0x108);
static_assert(offsetof(FileDialogLayout, unknown_20c) == 0x20c);
static_assert(offsetof(FileDialogLayout, filter) == 0x310);
static_assert(offsetof(FileDialogLayout, filter_end) == 0x414);
static_assert(offsetof(FileDialogLayout, extension) == 0x418);
static_assert(offsetof(FileDialogLayout, folder) == 0x41c);
static_assert(sizeof(FileDialogLayout) == 0x520);

struct FileDialog : View<FileDialog, FileDialogLayout> {
	using View::View;
	CIV3_FIELDS(vtable, file, title, unknown_20c, filter, filter_end, extension, folder)
};

namespace file_dialog {

// The dialog of a file to save to, which asks before it replaces one, and of
// one to load, which must be there: it starts at `title`, where it has one,
// in `folder`. The chosen file's path in `file` and its name in `title`, and
// the one of them `name` asks for; null where the player cancels. The second
// argument nothing reads.
gaddr<char> save(rc::Cpu& c, FileDialog dialog, bool name, uint32_t);
gaddr<char> open(rc::Cpu& c, FileDialog dialog, bool name, uint32_t);

// The constructor: no file, title, filter, extension or folder.
FileDialog construct(rc::Cpu& c, FileDialog self);
// The destructor, which only sets the vtable, and the deleting one, which
// frees the dialog where `flags` has bit 0.
void destruct(rc::Cpu& c, FileDialog self);
FileDialog destroy(rc::Cpu& c, FileDialog self, uint32_t flags);

// A pair of the filter added, its description first: 0, or 3 where either
// string is null, or 4 where the filter has no room for them.
int32_t add_filter(rc::Cpu& c, FileDialog self, gaddr<const char> patterns, gaddr<const char> description);
// The extension and the name to start at set, or cleared where null: 0, or
// 3 where it is longer than 3 (the extension) or 0x104 (the name) bytes.
int32_t set_extension(rc::Cpu& c, FileDialog self, gaddr<const char> extension);
int32_t set_title(rc::Cpu& c, FileDialog self, gaddr<const char> title);

} // namespace file_dialog

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::file_dialog::save, file_dialog_save);
CIV3_NATIVE(thiscall, civ3::file_dialog::open, file_dialog_open);
CIV3_NATIVE(thiscall, civ3::file_dialog::construct, file_dialog_construct);
CIV3_NATIVE(thiscall, civ3::file_dialog::destruct, file_dialog_destruct);
CIV3_NATIVE(thiscall, civ3::file_dialog::destroy, file_dialog_delete);
CIV3_NATIVE(thiscall, civ3::file_dialog::add_filter, file_dialog_add_filter);
CIV3_NATIVE(thiscall, civ3::file_dialog::set_extension, file_dialog_set_extension);
CIV3_NATIVE(thiscall, civ3::file_dialog::set_title, file_dialog_set_title);

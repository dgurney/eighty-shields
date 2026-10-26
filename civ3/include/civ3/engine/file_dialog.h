// The engine's Windows file box (civ3/engine/file_dialog.cpp,
// docs/re/exe-os.md, 3.6): the Save and Load screens' dialog where
// conquests.ini has WindowsFileBox, which the original shows with Windows'
// common dialogs and the remaster with the host's (platform/dialog.h).
#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

struct FileDialogLayout {
	static constexpr bool partial = true;

	uint32_t unknown_000;              // 0x000
	char file[0x104];                  // 0x004, the file chosen, its whole path, or the one to start at
	char title[0x104];                 // 0x108, the file's name and extension, or the one to start at
	uint8_t unknown_20c[0x104];        // 0x20c
	char filter[0x108];                // 0x310, pairs of a description and its patterns, an empty string after them
	char extension[4];                 // 0x418, given to a name without one, or none
	char folder[0x104];                // 0x41c, the folder to start in, or none for the current one
};
static_assert(offsetof(FileDialogLayout, file) == 0x004);
static_assert(offsetof(FileDialogLayout, title) == 0x108);
static_assert(offsetof(FileDialogLayout, filter) == 0x310);
static_assert(offsetof(FileDialogLayout, extension) == 0x418);
static_assert(offsetof(FileDialogLayout, folder) == 0x41c);

struct FileDialog : View<FileDialog, FileDialogLayout> {
	using View::View;
	CIV3_FIELDS(file, title, filter, extension, folder)
};

namespace file_dialog {

// The dialog of a file to save to, which asks before it replaces one, and of
// one to load, which must be there: it starts at `title`, where it has one,
// in `folder`. The chosen file's path in `file` and its name in `title`, and
// the one of them `name` asks for; null where the player cancels. The second
// argument nothing reads.
gaddr<char> save(rc::Cpu& c, FileDialog dialog, bool name, uint32_t);
gaddr<char> open(rc::Cpu& c, FileDialog dialog, bool name, uint32_t);

} // namespace file_dialog

} // namespace civ3

CIV3_NATIVE(thiscall, civ3::file_dialog::save, file_dialog_save);
CIV3_NATIVE(thiscall, civ3::file_dialog::open, file_dialog_open);

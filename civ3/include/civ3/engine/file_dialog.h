// Native OS file dialog used by Save/Load screens when conquests.ini sets WindowsFileBox.
#pragma once

#include "civ3/guest/native.h"
#include "civ3/guest/view.h"

namespace civ3 {

struct FileDialogLayout {
	vptr vtable;                       // 0x000
	FixedString<0x104> file;           // 0x004, the file chosen, its whole path, or the one to start at
	FixedString<0x104> title;          // 0x108, the file's name and extension, or the one to start at
	uint8_t unknown_20c[0x104];        // 0x20c, cleared by the constructor, read by nothing else
	FixedString<0x104> filter;         // 0x310, pairs of a description and its patterns, an empty string after them
	gaddr<char> filter_end;            // 0x414, where the next pair goes: the empty string after the last
	FixedString<4> extension;          // 0x418, given to a name without one, or none
	FixedString<0x104> folder;         // 0x41c, the folder to start in, or none for the current one
};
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
gaddr<char> save(FileDialog dialog, bool name, uint32_t);
gaddr<char> open(FileDialog dialog, bool name, uint32_t);

// The constructor: no file, title, filter, extension or folder.
FileDialog construct(FileDialog self);
// The destructor, which only sets the vtable, and the deleting one, which
// frees the dialog where `flags` has bit 0.
void destruct(FileDialog self);
FileDialog destroy(FileDialog self, uint32_t flags);

// A pair of the filter added, its description first: 0, or 3 where either
// string is null, or 4 where the filter has no room for them.
int32_t add_filter(FileDialog self, gaddr<const char> patterns, gaddr<const char> description);
// The extension and the name to start at set, or cleared where null: 0, or
// 3 where it is longer than 3 (the extension) or 0x104 (the name) bytes.
int32_t set_extension(FileDialog self, gaddr<const char> extension);
int32_t set_title(FileDialog self, gaddr<const char> title);

} // namespace file_dialog

} // namespace civ3


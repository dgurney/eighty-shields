// Platform file system: opens files and directories by the game's paths.
//
// Paths use Windows-1252 names rooted at C:\Civ3. The VFS resolves them
// against the install and writable overlay.
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace platform::file {

enum class Error : uint8_t {
	none,
	not_found,      // the file is not there
	path_not_found, // nor is the directory it would be in
	exists,         // a new file's or directory's name is taken
	access_denied,  // a file that cannot be written, opened for writing
	is_directory,   // a directory opened, deleted or renamed as a file
	invalid_name,   // a name with a character Windows does not allow
	disk_full,
	negative_seek,  // a seek before the start of the file
	too_many_open,
	invalid_handle,
	invalid_parameter, // a seek from no origin of Origin's, or no view of map()'s
	other,
};

// Windows' attributes of a file or directory: FILE_ATTRIBUTE_DIRECTORY and
// FILE_ATTRIBUTE_READONLY, and for a file without them
// FILE_ATTRIBUTE_NORMAL, or with FILE_ATTRIBUTE_ARCHIVE for a read-only one,
// as Windows reports them.
constexpr uint32_t windows_attributes(bool directory, bool read_only) {
	if (directory) return 0x10 | (read_only ? 0x1 : 0);
	return read_only ? 0x21 : 0x80;
}

// An open file: the host's descriptor of it, never -1, which the mapped
// file takes for none. The host checks the access it was opened with.
using Handle = int;

enum Access : uint8_t { reading = 1, writing = 2 };

// What opening does with a file that is there or not.
enum class Disposition : uint8_t {
	open_existing,  // fails if it is not there
	open_or_create, // made if it is not there
	create_empty,   // made, or emptied if it is there
};

struct Opened {
	Handle handle;
	Error error;
};
Opened open(std::string_view path, uint8_t access, Disposition disposition);
Error close(Handle file);

// A file opened as open() opens one, as the host C library's stream of it in
// binary mode, which owns its descriptor from then on: the game's C runtime
// streams (platform/stream.h). Its writes go to its end where `append` says
// so. It stays among the open files until close_stream closes the stream.
struct OpenedStream {
	std::FILE* stream;
	Handle handle;
	Error error;
};
OpenedStream open_stream(std::string_view path, uint8_t access, Disposition disposition, bool append);
Error close_stream(Handle file, std::FILE* stream);

// Seeks from the start, the position, or the end; another value fails.
enum class Origin : uint32_t { begin, current, end };
struct Position {
	int64_t offset;
	Error error;
};
// The new position. A seek past the end is allowed; a write there fills the
// gap with zeros.
Position seek(Handle file, int64_t offset, Origin origin);
Position size(Handle file);
// Cuts the file off, or extends it with zeros, at the position.
Error truncate(Handle file);

struct Attributes {
	Error error;
	bool directory;
	bool read_only;
};
Attributes attributes(std::string_view path);
// The current directory, which relative paths are taken from
// (GetCurrentDirectoryA's), and the move of it to the folder at `path`
// (SetCurrentDirectoryA's): false, with the current directory as it was,
// where `path` names no folder or one longer than Windows allows.
std::string current_directory();
bool set_current_directory(std::string_view path);
// A file, not a directory.
Error remove(std::string_view path);
// Fails if `to` exists.
Error rename(std::string_view from, std::string_view to);
Error make_directory(std::string_view path);

// A file's bytes, whole, in a buffer of their own: the engine's mapped
// file. A writable view's bytes are written back to the file when it is
// unmapped; the file must stay open until then. An empty file has no view
// (`other`), as Windows maps none.
struct View {
	uint8_t* data;
	Error error;
};
View map(Handle file, bool writable);
Error unmap(uint8_t* view);

// What a directory search finds. Times are nanoseconds since 1970-01-01 UTC.
struct Entry {
	std::string name; // code page 1252
	bool directory;
	bool read_only;
	uint64_t size;
	int64_t created, accessed, written;
};
// A directory search, as Windows' FindFirstFile makes one: the entries that
// the last component of `pattern` matches with the game's wildcards
// (platform::vfs::wildcard_match), "." and ".." first where the pattern takes
// them and the directory is not a drive's root, then the rest in the order of
// their names in upper case. The search holds them all from its start.
struct Search {
	std::vector<Entry> entries;
	size_t next;
};
struct Found {
	Search search;
	Error error; // not_found for no entry, path_not_found for no directory
	Entry entry; // the first
};
Found find_first(std::string_view pattern);
// The next entry, or false once the search has given every one.
bool find_next(Search& search, Entry& entry);

// The open files, which snapshot checks detach from their host
// descriptions before a child runs.
std::vector<Handle> descriptors();

} // namespace platform::file

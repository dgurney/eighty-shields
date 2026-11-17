// The platform's file system: files opened by the guest's paths, and the
// directories they are in. Hand-written code calls it directly, and the
// HLE's Win32 file functions are adapters on it (docs/ARCHITECTURE.md,
// "Writing HLE code").
//
// Paths are the guest's (C:\Civ3\..., code page 1252), NUL-terminated in
// guest memory, which platform::vfs resolves to the host's files. Reads and
// writes take a guest buffer by its address, or a host buffer. Every
// function takes the CPU of the calling guest thread, whose memory the
// guest addresses are in: the tester (tools/tester/platform/) compiles
// hand-written code against its own definitions of these functions, over
// the file system of its guest memory (tools/tester/crates/gen-world/src/files.rs), whose calls run as guest
// code on that CPU.
#pragma once

#include "rc/guest.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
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
	invalid_parameter, // a seek from an origin that is none of Origin's
	no_more_files,  // a directory search has given every entry
	other,
};

// The Windows error that stands for `e`: Windows' file functions give it,
// and the guest's C runtime maps it to errno. `exists` is the call's own
// (CreateFile's ERROR_FILE_EXISTS, the others' ERROR_ALREADY_EXISTS).
constexpr uint32_t windows_error(Error e, uint32_t exists = 80) {
	switch (e) {
	case Error::none: return 0;
	case Error::not_found: return 2;      // ERROR_FILE_NOT_FOUND
	case Error::path_not_found: return 3; // ERROR_PATH_NOT_FOUND
	case Error::exists: return exists;
	case Error::access_denied:
	case Error::is_directory: return 5;   // ERROR_ACCESS_DENIED
	case Error::invalid_name: return 123; // ERROR_INVALID_NAME
	case Error::disk_full: return 112;    // ERROR_DISK_FULL
	case Error::negative_seek: return 131; // ERROR_NEGATIVE_SEEK
	case Error::too_many_open: return 4;  // ERROR_TOO_MANY_OPEN_FILES
	case Error::invalid_handle: return 6; // ERROR_INVALID_HANDLE
	case Error::invalid_parameter: return 87; // ERROR_INVALID_PARAMETER
	case Error::no_more_files: return 18; // ERROR_NO_MORE_FILES
	case Error::other: break;
	}
	return 1; // ERROR_INVALID_FUNCTION
}

// Windows' attributes of a file or directory: FILE_ATTRIBUTE_DIRECTORY and
// FILE_ATTRIBUTE_READONLY, and for a file without them
// FILE_ATTRIBUTE_NORMAL, or with FILE_ATTRIBUTE_ARCHIVE for a read-only one,
// as Windows reports them.
constexpr uint32_t windows_attributes(bool directory, bool read_only) {
	if (directory) return 0x10 | (read_only ? 0x1 : 0);
	return read_only ? 0x21 : 0x80;
}

// An open file. A handle is never 0 or -1, which the C runtime and the
// mapped file take for none.
using Handle = uint32_t;

enum Access : uint8_t { reading = 1, writing = 2 };

// What opening does with a file that is there or not, as Windows' dispositions.
enum class Disposition : uint8_t {
	open_existing,     // fails if it is not there
	truncate_existing, // emptied; fails if it is not there
	open_always,       // made if it is not there
	create_always,     // made, or emptied if it is there
	create_new,        // made; fails if it is there
};

struct Opened {
	Handle handle;
	Error error;
	bool existed; // the file was there before
};
Opened open(rc::Cpu& c, uint32_t path, uint8_t access, Disposition disposition);
Error close(rc::Cpu& c, Handle file);

// A file opened as open() opens one, as the host C library's stream of it in
// binary mode, which owns its descriptor from then on: the guest C runtime's
// streams (platform/stream.h). Its writes go to its end where `append` says
// so. It stays among the open files until close_stream closes the stream.
struct OpenedStream {
	std::FILE* stream;
	Handle handle;
	Error error;
};
OpenedStream open_stream(rc::Cpu& c, uint32_t path, uint8_t access, Disposition disposition, bool append);
Error close_stream(Handle file, std::FILE* stream);

// The bytes read or written, and why fewer were if they were: a read stops
// at the end of the file without an error.
struct Transfer {
	uint32_t bytes;
	Error error;
};
Transfer read(rc::Cpu& c, Handle file, uint32_t buffer, uint32_t count);
Transfer read(rc::Cpu& c, Handle file, void* buffer, uint32_t count);
Transfer write(rc::Cpu& c, Handle file, uint32_t buffer, uint32_t count);
Transfer write(rc::Cpu& c, Handle file, const void* buffer, uint32_t count);

// Windows' SetFilePointer methods; the C runtime passes its callers' origin
// on unchecked, and another value fails.
enum class Origin : uint32_t { begin, current, end };
struct Position {
	int64_t offset;
	Error error;
};
// The new position. A seek past the end is allowed; a write there fills the
// gap with zeros.
Position seek(rc::Cpu& c, Handle file, int64_t offset, Origin origin);
Position size(rc::Cpu& c, Handle file);
// Cuts the file off, or extends it with zeros, at the position.
Error truncate(rc::Cpu& c, Handle file);
// Writes what the host still holds of the file to its disk.
Error commit(rc::Cpu& c, Handle file);

struct Attributes {
	Error error;
	bool directory;
	bool read_only;
};
Attributes attributes(rc::Cpu& c, uint32_t path);
// The current directory, which relative paths are taken from
// (GetCurrentDirectoryA's), and the move of it to the folder at `path`
// (SetCurrentDirectoryA's): false, with the current directory as it was,
// where `path` names no folder or one longer than Windows allows.
std::string current_directory(rc::Cpu& c);
bool set_current_directory(rc::Cpu& c, uint32_t path);
// A file, not a directory.
Error remove(rc::Cpu& c, uint32_t path);
// Fails if `to` exists.
Error rename(rc::Cpu& c, uint32_t from, uint32_t to);
Error make_directory(rc::Cpu& c, uint32_t path);

// A file's bytes, whole, in guest memory of their own: the engine's mapped
// file. A writable view's bytes are written back to the file when it is
// unmapped; the file must stay open until then. An empty file has no view
// (`other`), as Windows maps none.
struct View {
	uint32_t address;
	Error error;
};
View map(rc::Cpu& c, Handle file, bool writable);
Error unmap(rc::Cpu& c, uint32_t view);

// What a directory search finds. Times are FILETIMEs, 100 ns since
// 1601-01-01 UTC, as the guest's C runtime takes them.
struct Entry {
	std::string name; // code page 1252
	bool directory;
	bool read_only;
	uint64_t size;
	uint64_t created, accessed, written;
};
// A directory search, as Windows' FindFirstFile makes one: the entries that
// the last component of `pattern` matches with the guest's wildcards
// (platform::vfs::wildcard_match), "." and ".." first where the pattern takes
// them and the directory is not a drive's root, then the rest in the order of
// their names in upper case. A search's handle is never 0 or -1.
using Search = uint32_t;
struct Found {
	Search search;
	Error error; // not_found for no entry, path_not_found for no directory
	Entry entry; // the first
};
Found find_first(rc::Cpu& c, uint32_t pattern);
// The next entry, or no_more_files.
Error find_next(rc::Cpu& c, Search search, Entry& entry);
Error find_close(rc::Cpu& c, Search search);

// The HLE's. Whether `handle` is an open file or a search of the platform's,
// and so not one of the HLE's kernel objects.
bool is_open(Handle handle);
bool is_search(Search search);
// Reads and writes at an offset, which leave the file's position alone, for
// the views of file mappings.
Transfer read_at(rc::Cpu& c, Handle file, uint64_t offset, uint32_t buffer, uint32_t count);
Transfer write_at(rc::Cpu& c, Handle file, uint64_t offset, uint32_t buffer, uint32_t count);

// Snapshot checks detach the open files' host descriptions before a child runs.
std::vector<std::pair<Handle, int>> descriptors();
#ifdef CIV3_SHADOW
// What the shadow check's two runs must leave alike of the files
// and searches open, a line per item: each file's handle, access and
// position (a stream's in stream::describe()), and each search's next entry
// and what it found.
std::string describe();
#endif

} // namespace platform::file

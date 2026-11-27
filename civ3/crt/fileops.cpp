// The C runtime's file-system functions (MSVC 6, multithreaded): a file's
// deletion, attributes and rename, directories, and the searches of a
// directory's files.
//
// The file system is the platform's (platform/file.h). A failure is -1, as
// the original's, without its errno and _doserrno (the thread's data block's
// 8 and 0xc): nothing reads them after these functions. Every use of
// _errno's pointer (0x00651db0) in the exe is a store, and of __doserrno's
// (0x00651db9) the only loads, after its calls at 0x00655180 (in 0x00654f30)
// and 0x00656068 (in 0x00655fcd), read what the _lseek (0x0065129d) or
// _write (0x0065163c) just before them stored on its own failure. No game
// code calls _errno or __doserrno.
//
// These are the platform's (overrides.toml): the tester runs the originals
// in their place. It compares the guest's thread block, and where a state's
// thread has none, the original's errno makes one on the heap (_getptd), so
// that every later block of a caller's test lands elsewhere.

#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "platform/file.h"

namespace file = platform::file;

namespace {

using civ3::FindData;

// FILE_ATTRIBUTE_NORMAL, and _access's write permission.
constexpr uint32_t file_attribute_normal = 0x80;
constexpr uint32_t access_write = 2;

// A FILETIME as the C runtime's time_t: the seconds since 1970, of 32 bits
// for any date of the years 1970 to 2038 (a time past 2038-01-19 wraps), or
// -1 for none (0) and other times. The original converts to local time and
// back (FileTimeToLocalFileTime, then __loctotime_t with the runtime's time
// zone), which gives the same in the deterministic mode's time zone, UTC.
int32_t timet(uint64_t filetime) {
	constexpr uint64_t per_second = 10000000, to_1970 = 11644473600, first = to_1970 * per_second;
	// 2039-01-01, which no time of 2038 reaches.
	constexpr uint64_t past_2038 = (to_1970 + 2177452800) * per_second;
	if (filetime < first || filetime >= past_2038) return -1;
	return static_cast<int32_t>(static_cast<uint32_t>(filetime / per_second - to_1970));
}

// What a search found, as _finddata_t holds it: FILE_ATTRIBUTE_NORMAL is no
// attributes, and of the size only the low 32 bits.
void fill(FindData data, const file::Entry& e) {
	const uint32_t attrib = file::windows_attributes(e.directory, e.read_only);
	data.attrib() = attrib == file_attribute_normal ? 0 : attrib;
	data.time_create() = timet(e.created);
	data.time_access() = timet(e.accessed);
	data.time_write() = timet(e.written);
	data.size() = static_cast<uint32_t>(e.size);
	// strcpy's: the name and its NUL, nothing after.
	civ3::Bytes(data.name().ptr()).strcpy(e.name.c_str());
}

} // namespace

// Deletes a file: 0, or -1.
int32_t civ3::crt::remove(gaddr<const char> path) {
	return file::remove(civ3::Bytes(path).str()) == file::Error::none ? 0 : -1;
}

// 0 if the path exists and, where mode asks for write permission (bit 1, the
// only one looked at), is not read-only; otherwise -1. A directory passes
// like a file.
int32_t civ3::crt::_access(gaddr<const char> path, int32_t mode) {
	const file::Attributes a = file::attributes(civ3::Bytes(path).str());
	if (a.error != file::Error::none) return -1;
	return a.read_only && mode & access_write ? -1 : 0;
}

// A file's read-only attribute: the platform keeps none of its own, as the
// HLE's SetFileAttributesA set none. The game makes conquests.biq and
// conquests.mb read-only, which changes nothing it reads, and LSANS.fot
// writable before it deletes it, which the platform deletes either way. 0
// if the path is there, or -1.
int32_t civ3::crt::_chmod(gaddr<const char> path, int32_t) {
	return file::attributes(civ3::Bytes(path).str()).error == file::Error::none ? 0 : -1;
}

int32_t civ3::crt::_mkdir(gaddr<const char> path) {
	return file::make_directory(civ3::Bytes(path).str()) == file::Error::none ? 0 : -1;
}

// Not onto a file that is there.
int32_t civ3::crt::rename(gaddr<const char> from, gaddr<const char> to) {
	return file::rename(civ3::Bytes(from).str(), civ3::Bytes(to).str()) == file::Error::none ? 0 : -1;
}

// A search of the files that `pattern` names, with the first in `data`: its
// handle, or -1 where there is none, no directory or another error.
int32_t civ3::crt::_findfirst(gaddr<const char> pattern, FindData data) {
	const file::Found f = file::find_first(civ3::Bytes(pattern).str());
	if (f.error != file::Error::none) return -1;
	fill(data, f.entry);
	return static_cast<int32_t>(f.search);
}

// The search's next file in `data`: 0, or -1 after the last or for another
// error.
int32_t civ3::crt::_findnext(int32_t search, FindData data) {
	file::Entry e;
	if (file::find_next(static_cast<uint32_t>(search), e) != file::Error::none) return -1;
	fill(data, e);
	return 0;
}

int32_t civ3::crt::_findclose(int32_t search) {
	return file::find_close(static_cast<uint32_t>(search)) == file::Error::none ? 0 : -1;
}


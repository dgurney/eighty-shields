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
#include "civ3/guest/override.h"
#include "platform/file.h"

namespace file = platform::file;

namespace {

using civ3::FindData;
using civ3::FindDataLayout;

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
void fill(rc::Cpu& c, FindData data, const file::Entry& e) {
	const uint32_t attrib = file::windows_attributes(e.directory, e.read_only);
	data.attrib() = attrib == file_attribute_normal ? 0 : attrib;
	data.time_create() = timet(e.created);
	data.time_access() = timet(e.accessed);
	data.time_write() = timet(e.written);
	data.size() = static_cast<uint32_t>(e.size);
	// strcpy's: the name and its NUL, nothing after.
	const uint32_t name = data.addr + offsetof(FindDataLayout, name);
	civ3::guest_copy(c, name, e.name.c_str(), e.name.size() + 1);
	RC_AUDIT_WRITE(name, static_cast<uint32_t>(e.name.size() + 1));
}

} // namespace

// Deletes a file: 0, or -1.
int32_t civ3::crt::remove(rc::Cpu& c, gaddr<const char> path) {
	return file::remove(c, path.addr) == file::Error::none ? 0 : -1;
}

// 0 if the path exists and, where mode asks for write permission (bit 1, the
// only one looked at), is not read-only; otherwise -1. A directory passes
// like a file.
int32_t civ3::crt::_access(rc::Cpu& c, gaddr<const char> path, int32_t mode) {
	const file::Attributes a = file::attributes(c, path.addr);
	if (a.error != file::Error::none) return -1;
	return a.read_only && mode & access_write ? -1 : 0;
}

// A file's read-only attribute: the platform keeps none of its own, as the
// HLE's SetFileAttributesA set none. The game makes conquests.biq and
// conquests.mb read-only, which changes nothing it reads, and LSANS.fot
// writable before it deletes it, which the platform deletes either way. 0
// if the path is there, or -1.
int32_t civ3::crt::_chmod(rc::Cpu& c, gaddr<const char> path, int32_t) {
	return file::attributes(c, path.addr).error == file::Error::none ? 0 : -1;
}

int32_t civ3::crt::_mkdir(rc::Cpu& c, gaddr<const char> path) {
	return file::make_directory(c, path.addr) == file::Error::none ? 0 : -1;
}

// Not onto a file that is there.
int32_t civ3::crt::rename(rc::Cpu& c, gaddr<const char> from, gaddr<const char> to) {
	return file::rename(c, from.addr, to.addr) == file::Error::none ? 0 : -1;
}

// A search of the files that `pattern` names, with the first in `data`: its
// handle, or -1 where there is none, no directory or another error.
int32_t civ3::crt::_findfirst(rc::Cpu& c, gaddr<const char> pattern, FindData data) {
	const file::Found f = file::find_first(c, pattern.addr);
	if (f.error != file::Error::none) return -1;
	fill(c, data, f.entry);
	return static_cast<int32_t>(f.search);
}

// The search's next file in `data`: 0, or -1 after the last or for another
// error.
int32_t civ3::crt::_findnext(rc::Cpu& c, int32_t search, FindData data) {
	file::Entry e;
	if (file::find_next(c, static_cast<uint32_t>(search), e) != file::Error::none) return -1;
	fill(c, data, e);
	return 0;
}

int32_t civ3::crt::_findclose(rc::Cpu& c, int32_t search) {
	return file::find_close(c, static_cast<uint32_t>(search)) == file::Error::none ? 0 : -1;
}

CIV3_ADAPTER(remove, civ3::crt::remove);
CIV3_ADAPTER(_access, civ3::crt::_access);
CIV3_ADAPTER(_chmod, civ3::crt::_chmod);
CIV3_ADAPTER(_mkdir, civ3::crt::_mkdir);
CIV3_ADAPTER(rename, civ3::crt::rename);
CIV3_ADAPTER(_findfirst, civ3::crt::_findfirst);
CIV3_ADAPTER(_findnext, civ3::crt::_findnext);
CIV3_ADAPTER(_findclose, civ3::crt::_findclose);

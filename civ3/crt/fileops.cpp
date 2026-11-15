// The C runtime's file-system functions (MSVC 6, multithreaded): a file's
// deletion, attributes and rename, directories, and the searches of a
// directory's files.
//
// The file system is the platform's (platform/file.h), whose errors errno
// gets as the Win32 errors they stand for, through the runtime's own
// mapping (_dosmaperr, recompiled).

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "platform/file.h"

namespace file = platform::file;

CIV3_RECOMPILED(_errno);
CIV3_RECOMPILED(__doserrno);
CIV3_RECOMPILED(_dosmaperr);

namespace {

using civ3::FindData;
using civ3::FindDataLayout;

// errno values, Win32 errors and FILE_ATTRIBUTE_NORMAL, and _access's write
// permission.
constexpr uint32_t enoent = 2, eacces = 0xd, einval = 0x16;
constexpr uint32_t error_access_denied = 5, error_already_exists = 0xb7;
constexpr uint32_t file_attribute_normal = 0x80;
constexpr uint32_t access_write = 2;

void wr(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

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

// _findfirst's and _findnext's errno: ENOENT for no file or no more, and
// EINVAL for the others, without _doserrno, as the original's cases of the
// Win32 errors give them (its ENOMEM is for an error the platform has not).
int32_t find_error(rc::Cpu& c, file::Error e) {
	const bool none = e == file::Error::not_found || e == file::Error::path_not_found || e == file::Error::no_more_files;
	wr(c, civ3::call(c, civ3__errno), none ? enoent : einval);
	return -1;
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
	std::memcpy(civ3::ptr(c, name), e.name.c_str(), e.name.size() + 1);
	RC_AUDIT_WRITE(name, static_cast<uint32_t>(e.name.size() + 1));
}

} // namespace

// Deletes a file: 0, or -1 with errno from the platform's error.
int32_t civ3::crt::remove(rc::Cpu& c, gaddr<const char> path) {
	const file::Error e = file::remove(c, path.addr);
	if (e == file::Error::none) return 0;
	civ3::call(c, civ3__dosmaperr, {file::windows_error(e)});
	return -1;
}

// 0 if the path exists and, where mode asks for write permission (bit 1, the
// only one looked at), is not read-only; otherwise -1 with errno from the
// platform's error, or EACCES and _doserrno ERROR_ACCESS_DENIED. A directory
// passes like a file.
int32_t civ3::crt::_access(rc::Cpu& c, gaddr<const char> path, int32_t mode) {
	const file::Attributes a = file::attributes(c, path.addr);
	if (a.error != file::Error::none) {
		civ3::call(c, civ3__dosmaperr, {file::windows_error(a.error)});
		return -1;
	}
	if (a.read_only && mode & access_write) {
		wr(c, civ3::call(c, civ3__errno), eacces);
		wr(c, civ3::call(c, civ3___doserrno), error_access_denied);
		return -1;
	}
	return 0;
}

// A file's read-only attribute: the platform keeps none of its own, as the
// HLE's SetFileAttributesA set none. The game makes conquests.biq and
// conquests.mb read-only, which changes nothing it reads, and LSANS.fot
// writable before it deletes it, which the platform deletes either way. 0
// if the path is there, or -1 with errno from the platform's error.
int32_t civ3::crt::_chmod(rc::Cpu& c, gaddr<const char> path, int32_t) {
	const file::Attributes a = file::attributes(c, path.addr);
	if (a.error == file::Error::none) return 0;
	civ3::call(c, civ3__dosmaperr, {file::windows_error(a.error)});
	return -1;
}

int32_t civ3::crt::_mkdir(rc::Cpu& c, gaddr<const char> path) {
	const file::Error e = file::make_directory(c, path.addr);
	if (e == file::Error::none) return 0;
	civ3::call(c, civ3__dosmaperr, {file::windows_error(e, error_already_exists)});
	return -1;
}

// Not onto a file that is there.
int32_t civ3::crt::rename(rc::Cpu& c, gaddr<const char> from, gaddr<const char> to) {
	const file::Error e = file::rename(c, from.addr, to.addr);
	if (e == file::Error::none) return 0;
	civ3::call(c, civ3__dosmaperr, {file::windows_error(e, error_already_exists)});
	return -1;
}

int32_t civ3::crt::timet_from_ft(rc::Cpu& c, gaddr<const uint32_t> filetime) {
	return timet(rc::rd32(c.mem, filetime.addr) | uint64_t{rc::rd32(c.mem, filetime.addr + 4)} << 32);
}

// A search of the files that `pattern` names, with the first in `data`: its
// handle, or -1 with errno ENOENT when there is none or no directory, and
// EINVAL for the platform's other errors.
int32_t civ3::crt::_findfirst(rc::Cpu& c, gaddr<const char> pattern, FindData data) {
	const file::Found f = file::find_first(c, pattern.addr);
	if (f.error != file::Error::none) return find_error(c, f.error);
	fill(c, data, f.entry);
	return static_cast<int32_t>(f.search);
}

// The search's next file in `data`: 0, or -1 with errno ENOENT after the
// last, EINVAL for another error.
int32_t civ3::crt::_findnext(rc::Cpu& c, int32_t search, FindData data) {
	file::Entry e;
	if (const file::Error error = file::find_next(c, static_cast<uint32_t>(search), e); error != file::Error::none)
		return find_error(c, error);
	fill(c, data, e);
	return 0;
}

int32_t civ3::crt::_findclose(rc::Cpu& c, int32_t search) {
	if (file::find_close(c, static_cast<uint32_t>(search)) == file::Error::none) return 0;
	wr(c, civ3::call(c, civ3__errno), einval);
	return -1;
}

CIV3_ADAPTER(remove, civ3::crt::remove);
CIV3_ADAPTER(_access, civ3::crt::_access);
CIV3_ADAPTER(_chmod, civ3::crt::_chmod);
CIV3_ADAPTER(_mkdir, civ3::crt::_mkdir);
CIV3_ADAPTER(rename, civ3::crt::rename);
CIV3_ADAPTER(__timet_from_ft, civ3::crt::timet_from_ft);
CIV3_ADAPTER(_findfirst, civ3::crt::_findfirst);
CIV3_ADAPTER(_findnext, civ3::crt::_findnext);
CIV3_ADAPTER(_findclose, civ3::crt::_findclose);

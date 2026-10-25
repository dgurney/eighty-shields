// The C runtime's stream and file-system helpers (MSVC 6, multithreaded):
// rewinding a stream, reading a line from one and flushing streams, and
// the file system's attributes, directories, renames and searches.
//
// The streams' and handles' locks, the buffering, the low-level I/O and
// errno are the runtime's other functions. The file system is the
// platform's (platform/file.h), whose errors errno gets as the Win32 errors
// they stand for.

#include "civ3/crt/lowio.h"
#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "platform/file.h"

namespace file = platform::file;

CIV3_HAND_WRITTEN(_errno);
CIV3_HAND_WRITTEN(_dosmaperr);
CIV3_HAND_WRITTEN(_lock_file);
CIV3_HAND_WRITTEN(_unlock_file);
CIV3_HAND_WRITTEN(_lseek);
CIV3_HAND_WRITTEN(_flush);
CIV3_HAND_WRITTEN(_filbuf);
CIV3_HAND_WRITTEN(_fflush_lk);
CIV3_RECOMPILED(flsall);

namespace {

using civ3::FindData;
using civ3::FindDataLayout;

constexpr uint32_t eof = 0xFFFFFFFFu, failed = 0xFFFFFFFFu;

// FILE's fields.
constexpr uint32_t file_ptr = 0, file_cnt = 4, file_flag = 0xc, file_file = 0x10;
// _flag bits: _IOREAD, _IOWRT, _IOEOF, _IOERR, _IORW and _IOCOMMIT (fopen's
// "c", which makes a flush commit the file to disk too).
constexpr uint32_t ioread = 0x1, iowrt = 0x2, ioeof = 0x10, ioerr = 0x20, iorw = 0x80, iocommit = 0x4000;

// The ioinfo entries of the low-level handles, 32 to a block of __pioinfo;
// osfile's FEOFLAG bit.
constexpr uint32_t ioinfo_size = 0x24, ioinfo_osfile = 4;
constexpr uint8_t feoflag = 0x02;

// flsall's mode FFLUSHNULL (fflush(NULL): the streams being written, and
// whether any failed).
constexpr uint32_t fflushnull = 0;

// errno values, Win32 errors and FILE_ATTRIBUTE_NORMAL.
constexpr uint32_t enoent = 2, einval = 0x16;
constexpr uint32_t error_already_exists = 0xb7;
constexpr uint32_t file_attribute_normal = 0x80;

// The address of the slot of __pioinfo that holds a handle's block: the
// original shifts the handle arithmetically, so a negative one indexes below
// the table.
uint32_t pioinfo_slot(uint32_t fh) {
	return civ3::globals::__pioinfo + 4 * static_cast<uint32_t>(static_cast<int32_t>(fh) >> 5);
}

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// A FILETIME as the C runtime's time_t: the seconds since 1970, of 32 bits
// for any date of the years 1970 to 2038 (a time past 2038-01-19 wraps), or
// -1 for none (0) and other times. The original converts to local time and
// back (FileTimeToLocalFileTime, then __loctotime_t with the runtime's time
// zone), which gives the same in the deterministic mode's time zone, UTC
// (docs/re/crt.md, "File system, directory search and time").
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

// Flushes the stream, clears its error and end-of-file flags and its
// handle's end-of-file flag (that of the runtime's spare ioinfo entry,
// __badioinfo, for a stream without a handle), lets an update stream read
// or write next, and seeks to the start. What the seek returns is lost:
// eax is what _unlock_file leaves.
void civ3::crt::rewind(rc::Cpu& c, gaddr<CrtFile> stream_) {
	const uint32_t stream = stream_.addr, fh = rd(c, stream + file_file);
	civ3::call(c, civ3__lock_file, {stream});
	civ3::call(c, civ3__flush, {stream});
	wr(c, stream + file_flag, rd(c, stream + file_flag) & ~(ioerr | ioeof));
	const uint32_t info = fh == 0xFFFFFFFFu ? civ3::globals::__badioinfo : rd(c, pioinfo_slot(fh)) + (fh & 31) * ioinfo_size;
	rc::wr8(c.mem, info + ioinfo_osfile, rc::rd8(c.mem, info + ioinfo_osfile) & ~feoflag);
	const uint32_t flag = rd(c, stream + file_flag);
	if (flag & iorw) wr(c, stream + file_flag, flag & ~(ioread | iowrt));
	civ3::call(c, civ3__lseek, {fh, 0, 0});
	civ3::call(c, civ3__unlock_file, {stream});
}

// Reads up to n - 1 characters, through a newline, which it keeps, and
// terminates them. Returns the buffer, or null for n <= 0 (without locking
// the stream or writing the buffer) or when the stream ends before a
// character is read (the buffer then stays as it was). A stream that ends
// or fails after some characters returns them as a line. The original counts
// n down in its own argument slot, which holds n at a direct call too.
civ3::gaddr<char> civ3::crt::fgets(rc::Cpu& c, gaddr<char> buffer, int32_t n, gaddr<CrtFile> stream_) {
	const uint32_t buf = buffer.addr, stream = stream_.addr, count = c.esp + 8;
	if (n <= 0) return 0;
	uint32_t line = buf, next = buf;
	civ3::call(c, civ3__lock_file, {stream});
	bool terminate = true;
	for (;;) {
		const uint32_t left = rd(c, count) - 1;
		wr(c, count, left);
		if (!left) break;
		// getc: the buffer's next character, or _filbuf's once it is empty.
		const uint32_t cnt = rd(c, stream + file_cnt) - 1;
		wr(c, stream + file_cnt, cnt);
		uint32_t ch;
		if (static_cast<int32_t>(cnt) < 0) {
			ch = civ3::call(c, civ3__filbuf, {stream});
		} else {
			const uint32_t ptr = rd(c, stream + file_ptr);
			ch = rc::rd8(c.mem, ptr);
			wr(c, stream + file_ptr, ptr + 1);
		}
		if (ch == eof) {
			if (next == buf) {
				line = 0;
				terminate = false;
			}
			break;
		}
		rc::wr8(c.mem, next++, static_cast<uint8_t>(ch));
		if (static_cast<uint8_t>(ch) == '\n') break;
	}
	if (terminate) rc::wr8(c.mem, next, 0);
	civ3::call(c, civ3__unlock_file, {stream});
	return line;
}

CIV3_ADAPTER(rewind, civ3::crt::rewind);
CIV3_ADAPTER(fgets, civ3::crt::fgets);

// fflush(NULL) flushes every stream being written (flsall); otherwise the
// stream, under its lock. Returns 0, or -1 if a flush failed.
int32_t civ3::crt::fflush(rc::Cpu& c, gaddr<CrtFile> stream) {
	if (!stream.addr) return static_cast<int32_t>(civ3::call(c, civ3_flsall, {fflushnull}));
	civ3::call(c, civ3__lock_file, {stream.addr});
	const uint32_t r = civ3::call(c, civ3__fflush_lk, {stream.addr});
	civ3::call(c, civ3__unlock_file, {stream.addr});
	return static_cast<int32_t>(r);
}

CIV3_ADAPTER(fflush, civ3::crt::fflush);

// Writes the stream's buffer out (_flush), then, for a stream opened with
// commit, the file to disk. Returns 0, or -1 if either failed.
CIV3_CDECL(_fflush_lk) {
	const uint32_t stream = A(0);
	if (civ3::call(c, civ3__flush, {stream})) return failed;
	if (!(rd(c, stream + file_flag) & iocommit)) return 0;
	return civ3::direct<civ3::crt::_commit>(c, static_cast<int32_t>(rd(c, stream + file_file))) ? failed : 0;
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

CIV3_ADAPTER(_chmod, civ3::crt::_chmod);
CIV3_ADAPTER(_mkdir, civ3::crt::_mkdir);
CIV3_ADAPTER(rename, civ3::crt::rename);
CIV3_ADAPTER(__timet_from_ft, civ3::crt::timet_from_ft);
CIV3_ADAPTER(_findfirst, civ3::crt::_findfirst);
CIV3_ADAPTER(_findnext, civ3::crt::_findnext);
CIV3_ADAPTER(_findclose, civ3::crt::_findclose);

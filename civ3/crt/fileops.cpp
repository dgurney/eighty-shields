// The C runtime's stream and file-system helpers (MSVC 6, multithreaded):
// rewinding a stream, reading a line from one and flushing streams, and
// the file system's attributes and directories.
//
// The streams' and handles' locks, the buffering, the low-level I/O and
// errno are the runtime's other functions. The file system is the HLE's,
// through the import table.

#include "civ3/crt/lowio.h"
#include "civ3/crt/runtime.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(_dosmaperr);
CIV3_HAND_WRITTEN(_lock_file);
CIV3_HAND_WRITTEN(_unlock_file);
CIV3_HAND_WRITTEN(_lseek);
CIV3_HAND_WRITTEN(_flush);
CIV3_HAND_WRITTEN(_filbuf);
CIV3_HAND_WRITTEN(_fflush_lk);
CIV3_RECOMPILED(flsall);

namespace {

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

// _chmod's _S_IWRITE, and the attribute it sets.
constexpr uint32_t s_iwrite = 0x80;
constexpr uint32_t file_attribute_readonly = 0x01;

// The address of the slot of __pioinfo that holds a handle's block: the
// original shifts the handle arithmetically, so a negative one indexes below
// the table.
uint32_t pioinfo_slot(uint32_t fh) {
	return civ3::globals::__pioinfo + 4 * static_cast<uint32_t>(static_cast<int32_t>(fh) >> 5);
}

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// Win32 calls whose failure the runtime maps to errno: returns 0, or -1
// with errno from the Win32 error, unless that error is 0, which counts as
// a success.
uint32_t win32_result(rc::Cpu& c, uint32_t ok) {
	if (ok) return 0;
	const uint32_t error = civ3::call_import(c, civ3::imports::GetLastError);
	if (!error) return 0;
	civ3::call(c, civ3__dosmaperr, {error});
	return failed;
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
CIV3_CDECL(fflush) {
	const uint32_t stream = A(0);
	if (!stream) return civ3::call(c, civ3_flsall, {fflushnull});
	civ3::call(c, civ3__lock_file, {stream});
	const uint32_t r = civ3::call(c, civ3__fflush_lk, {stream});
	civ3::call(c, civ3__unlock_file, {stream});
	return r;
}

// Writes the stream's buffer out (_flush), then, for a stream opened with
// commit, the file to disk. Returns 0, or -1 if either failed.
CIV3_CDECL(_fflush_lk) {
	const uint32_t stream = A(0);
	if (civ3::call(c, civ3__flush, {stream})) return failed;
	if (!(rd(c, stream + file_flag) & iocommit)) return 0;
	return civ3::direct<civ3::crt::_commit>(c, static_cast<int32_t>(rd(c, stream + file_file))) ? failed : 0;
}

// Sets or clears a file's read-only attribute, by whether the mode has
// _S_IWRITE, and keeps its other attributes. Returns 0, or -1 with errno from
// the Win32 error.
CIV3_CDECL(_chmod) {
	uint32_t attributes = civ3::call_import(c, civ3::imports::GetFileAttributesA, {A(0)});
	if (attributes != failed) {
		if (A(1) & s_iwrite)
			attributes &= ~file_attribute_readonly;
		else
			attributes |= file_attribute_readonly;
		if (civ3::call_import(c, civ3::imports::SetFileAttributesA, {A(0), attributes})) return 0;
	}
	civ3::call(c, civ3__dosmaperr, {civ3::call_import(c, civ3::imports::GetLastError)});
	return failed;
}

// Makes a directory (CreateDirectoryA, without security attributes).
CIV3_CDECL(_mkdir) { return win32_result(c, civ3::call_import(c, civ3::imports::CreateDirectoryA, {A(0), 0})); }

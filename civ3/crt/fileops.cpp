// The C runtime's stream and file-system helpers (MSVC 6, multithreaded):
// rewinding a stream, reading a line from one and flushing streams,
// committing and measuring low-level handles, and the file system's
// attributes, directories, renames and directory searches.
//
// The streams' and handles' locks, the buffering, the low-level I/O and
// errno are the runtime's other functions, called as the original calls
// them: at the original's depths, with the original's ebx, esi, edi and ebp,
// which they save in their frames, where later code reads them. Of the
// originals' own frames these leave only what later code reads
// (tools/recomp/data/kept.json). The file system is the HLE's, through the
// import table.

#include "civ3/override.h"

CIV3_HAND_WRITTEN(strcpy);
CIV3_HAND_WRITTEN(_errno);
CIV3_HAND_WRITTEN(__doserrno);
CIV3_HAND_WRITTEN(_dosmaperr);
CIV3_HAND_WRITTEN(_lock);
CIV3_HAND_WRITTEN(_unlock);
CIV3_HAND_WRITTEN(_lock_file);
CIV3_HAND_WRITTEN(_unlock_file);
CIV3_HAND_WRITTEN(_lock_file2);
CIV3_HAND_WRITTEN(_unlock_file2);
CIV3_HAND_WRITTEN(_lock_fhandle);
CIV3_HAND_WRITTEN(_unlock_fhandle);
CIV3_HAND_WRITTEN(_get_osfhandle);
CIV3_HAND_WRITTEN(_lseek);
CIV3_HAND_WRITTEN(_lseek_lk);
CIV3_HAND_WRITTEN(_flush);
CIV3_HAND_WRITTEN(_filbuf);
CIV3_HAND_WRITTEN(__timet_from_ft);
CIV3_HAND_WRITTEN(_fflush_lk);
CIV3_HAND_WRITTEN(_commit);
CIV3_HAND_WRITTEN(flsall);

namespace {

constexpr uint32_t eof = 0xFFFFFFFFu, failed = 0xFFFFFFFFu;
constexpr uint32_t seek_set = 0, seek_cur = 1, seek_end = 2;

// FILE's fields.
constexpr uint32_t file_ptr = 0, file_cnt = 4, file_flag = 0xc, file_file = 0x10;
// _flag bits: _IOREAD, _IOWRT, _IOEOF, _IOERR, _IORW and _IOCOMMIT (fopen's
// "c", which makes a flush commit the file to disk too). A stream is in use
// while it has any of the first two or _IORW.
constexpr uint32_t ioread = 0x1, iowrt = 0x2, ioeof = 0x10, ioerr = 0x20, iorw = 0x80, iocommit = 0x4000;
constexpr uint32_t ioinuse = ioread | iowrt | iorw;

// The ioinfo entries of the low-level handles, 32 to a block of __pioinfo;
// osfile's FOPEN and FEOFLAG bits.
constexpr uint32_t ioinfo_size = 0x24, ioinfo_osfile = 4;
constexpr uint8_t fopen_bit = 0x01, feoflag = 0x02;

// errno values: ENOENT, EBADF, ENOMEM, EINVAL.
constexpr uint32_t enoent = 2, ebadf = 9, enomem = 0xc, einval = 0x16;

// flsall's modes: FFLUSHNULL (fflush(NULL): the streams being written, and
// whether any failed) and FLUSHALL (_flushall: every stream, and how many
// were flushed). The lock of the stream table (_IOB_SCAN_LOCK).
constexpr uint32_t fflushnull = 0, flushall = 1;
constexpr uint32_t iob_scan_lock = 2;

// _chmod's _S_IWRITE, and the attributes it and the searches look at.
constexpr uint32_t s_iwrite = 0x80;
constexpr uint32_t file_attribute_readonly = 0x01, file_attribute_normal = 0x80;

// WIN32_FIND_DATAA, which the searches keep on their stack, and the
// _finddata_t they fill from it.
constexpr uint32_t find_data_size = 0x140;
constexpr uint32_t fd_attributes = 0, fd_creation = 4, fd_access = 0xc, fd_write = 0x14, fd_size_low = 0x20,
                   fd_name = 0x2c;
constexpr uint32_t fi_attrib = 0, fi_time_create = 4, fi_time_access = 8, fi_time_write = 0xc, fi_size = 0x10,
                   fi_name = 0x14;
// The Win32 errors a failed search maps to ENOENT and ENOMEM.
constexpr uint32_t error_file_not_found = 2, error_path_not_found = 3, error_not_enough_memory = 8,
                   error_no_more_files = 0x12;

// The address of the slot of __pioinfo that holds a handle's block: the
// original shifts the handle arithmetically, so a negative one indexes below
// the table.
uint32_t pioinfo_slot(uint32_t fh) {
	return civ3::globals::__pioinfo + 4 * static_cast<uint32_t>(static_cast<int32_t>(fh) >> 5);
}

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

uint32_t call_import_at(rc::Cpu& c, uint32_t depth, uint32_t slot, std::initializer_list<uint32_t> args) {
	return civ3::call_indirect_at(c, depth, rd(c, slot), args);
}

// errno for a failed search, from GetLastError's `error`, with _errno
// called at `depth`: ENOENT for no match or no such path, ENOMEM, or
// EINVAL. The original keeps ENOENT in esi (`push 2; pop esi`), which
// _errno's callees save. Returns -1.
uint32_t find_error(rc::Cpu& c, uint32_t depth, uint32_t error) {
	const civ3::Holding esi(c, &rc::Cpu::esi, enoent);
	uint32_t e = einval;
	if (error == error_file_not_found || error == error_path_not_found || error == error_no_more_files)
		e = enoent;
	else if (error == error_not_enough_memory)
		e = enomem;
	wr(c, civ3::call_at(c, depth, civ3__errno), e);
	return failed;
}

// Fills the caller's _finddata_t from the WIN32_FIND_DATAA at `data`, with
// the calls at `depth`, whose arguments the original leaves on the stack
// to the end: "normal" files have no attributes, the times are converted to
// time_t (local time) and only the low dword of the size is kept. The
// callees see the _finddata_t's address in esi, as the original holds it
// there, and its name's for strcpy.
void fill_finddata(rc::Cpu& c, uint32_t depth, uint32_t finddata, uint32_t data) {
	const civ3::Holding esi(c, &rc::Cpu::esi, finddata);
	const uint32_t attributes = rd(c, data + fd_attributes);
	wr(c, finddata + fi_attrib, attributes == file_attribute_normal ? 0 : attributes);
	const uint32_t times[] = {fd_creation, fd_access, fd_write};
	const uint32_t fields[] = {fi_time_create, fi_time_access, fi_time_write};
	for (uint32_t i = 0; i < 3; ++i)
		wr(c, finddata + fields[i], civ3::call_at(c, depth + 4 * i, civ3___timet_from_ft, {data + times[i]}));
	wr(c, finddata + fi_size, rd(c, data + fd_size_low));
	c.esi = finddata + fi_name;
	civ3::call_at(c, depth + 0xc, civ3_strcpy, {finddata + fi_name, data + fd_name});
}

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
CIV3_CDECL(rewind) {
	const uint32_t stream = A(0), fh = rd(c, stream + file_file);
	// The callees save esi and edi, which hold the stream and its handle.
	const civ3::Holding esi(c, &rc::Cpu::esi, stream), edi(c, &rc::Cpu::edi, fh);
	civ3::call_at(c, 8, civ3__lock_file, {stream});
	civ3::call_at(c, 0xc, civ3__flush, {stream});
	wr(c, stream + file_flag, rd(c, stream + file_flag) & ~(ioerr | ioeof));
	const uint32_t info = fh == 0xFFFFFFFFu ? civ3::globals::__badioinfo : rd(c, pioinfo_slot(fh)) + (fh & 31) * ioinfo_size;
	rc::wr8(c.mem, info + ioinfo_osfile, rc::rd8(c.mem, info + ioinfo_osfile) & ~feoflag);
	const uint32_t flag = rd(c, stream + file_flag);
	if (flag & iorw) wr(c, stream + file_flag, flag & ~(ioread | iowrt));
	civ3::call_at(c, 8, civ3__lseek, {fh, 0, 0});
	// Later code reads the return address of the unlock's call (Steam's).
	return civ3::call_at(c, 0x14, civ3__unlock_file, {stream}, civ3::entries::rewind + 0x5e);
}

// Reads up to n - 1 characters, through a newline, which it keeps, and
// terminates them. Returns the buffer, or null for n <= 0 (without locking
// the stream or writing the buffer) or when the stream ends before a
// character is read (the buffer then stays as it was). A stream that ends
// or fails after some characters returns them as a line. The original counts
// n down in its own argument slot.
CIV3_CDECL(fgets) {
	const uint32_t buf = A(0), stream = A(2), count = c.esp + 8;
	// Later code reads what the original saves of ebp, ebx and edi (Steam's).
	civ3::leave(c, -4, c.ebp);
	civ3::leave(c, -8, c.ebx);
	civ3::leave(c, -0xc, c.edi);
	if (static_cast<int32_t>(rd(c, count)) <= 0) return 0;
	// The callees save ebp, the original's frame pointer, and ebx, edi and
	// esi, which hold the line to return, where the next character goes and
	// the stream.
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4), line(c, &rc::Cpu::ebx, buf), edi(c, &rc::Cpu::edi, buf),
	                    esi(c, &rc::Cpu::esi, stream);
	uint32_t& next = c.edi;
	civ3::call_at(c, 0x10, civ3__lock_file, {stream});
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
			ch = civ3::call_at(c, 0x10, civ3__filbuf, {stream});
		} else {
			const uint32_t ptr = rd(c, stream + file_ptr);
			ch = rc::rd8(c.mem, ptr);
			wr(c, stream + file_ptr, ptr + 1);
		}
		if (ch == eof) {
			if (next == buf) {
				c.ebx = 0;
				terminate = false;
			}
			break;
		}
		rc::wr8(c.mem, next++, static_cast<uint8_t>(ch));
		if (static_cast<uint8_t>(ch) == '\n') break;
	}
	if (terminate) rc::wr8(c.mem, next, 0);
	// Later code reads the return address of the unlock's call (GOG's).
	civ3::call_at(c, 0x10, civ3__unlock_file, {stream}, civ3::entries::fgets + 0x5a);
	// GOG's text_read_line, which keeps the original's registers, returns
	// with what the original's last `pop ecx` leaves in ecx.
	c.ecx = stream;
	return c.ebx;
}

// fflush(NULL) flushes every stream being written (flsall); otherwise the
// stream, under its lock. Returns 0, or -1 if a flush failed.
CIV3_CDECL(fflush) {
	const uint32_t stream = A(0);
	// The callees save esi, which holds the stream, and edi, which holds
	// the result for the unlock.
	const civ3::Holding esi(c, &rc::Cpu::esi, stream);
	if (!stream) return civ3::call_at(c, 4, civ3_flsall, {fflushnull});
	civ3::call_at(c, 8, civ3__lock_file, {stream});
	const uint32_t r = civ3::call_at(c, 0xc, civ3__fflush_lk, {stream});
	const civ3::Holding edi(c, &rc::Cpu::edi, r);
	civ3::call_at(c, 0x10, civ3__unlock_file, {stream});
	return r;
}

// Writes the stream's buffer out (_flush), then, for a stream opened with
// commit, the file to disk. Returns 0, or -1 if either failed.
CIV3_CDECL(_fflush_lk) {
	const uint32_t stream = A(0);
	// The callees save esi, which holds the stream.
	const civ3::Holding esi(c, &rc::Cpu::esi, stream);
	if (civ3::call_at(c, 4, civ3__flush, {stream})) return failed;
	if (!(rd(c, stream + file_flag) & iocommit)) return 0;
	return civ3::call_at(c, 4, civ3__commit, {rd(c, stream + file_file)}) ? failed : 0;
}

// Flushes the streams in use, each under its lock, holding the stream
// table's lock throughout. FLUSHALL flushes every one and returns how many
// were flushed; FFLUSHNULL flushes those being written and returns -1 if
// any failed, else 0. Any other mode flushes none and returns 0.
CIV3_CDECL(flsall) {
	const uint32_t mode = A(0);
	// The callees save ebx, esi and edi, which hold the streams flushed,
	// the stream's index and the result of FFLUSHNULL.
	const civ3::Holding flushed(c, &rc::Cpu::ebx, 0), esi(c, &rc::Cpu::esi, c.esi), result(c, &rc::Cpu::edi, 0);
	civ3::call_at(c, 0xc, civ3__lock, {iob_scan_lock});
	const auto stream_at = [&](uint32_t i) { return rd(c, rd(c, civ3::globals::__piob) + 4 * i); };
	uint32_t& i = c.esi;
	for (i = 0; static_cast<int32_t>(i) < static_cast<int32_t>(rd(c, civ3::globals::_nstream)); ++i) {
		const uint32_t stream = stream_at(i);
		if (!stream || !(rc::rd8(c.mem, stream + file_flag) & ioinuse)) continue;
		civ3::call_at(c, 0xc, civ3__lock_file2, {i, stream});
		// Another thread may have closed or replaced it meanwhile.
		const uint32_t now = stream_at(i), flag = rd(c, now + file_flag);
		if (flag & ioinuse) {
			if (mode == flushall) {
				if (civ3::call_at(c, 0xc, civ3__fflush_lk, {now}) != failed) ++c.ebx;
			} else if (mode == fflushnull && flag & iowrt) {
				if (civ3::call_at(c, 0xc, civ3__fflush_lk, {now}) == failed) c.edi = failed;
			}
		}
		civ3::call_at(c, 0xc, civ3__unlock_file2, {i, stream_at(i)});
	}
	civ3::call_at(c, 0xc, civ3__unlock, {iob_scan_lock});
	return mode == flushall ? c.ebx : c.edi;
}

// Commits an open handle's file to disk (FlushFileBuffers). Returns 0, or -1
// with errno EBADF for a handle that is not open (or was closed before its
// lock was taken) and for a failed flush, whose Win32 error goes to
// _doserrno. A flush that fails with last error 0 counts as a success.
CIV3_CDECL(_commit) {
	const uint32_t fh = A(0);
	// The callees save ebx, the handle, and once it is in range edi and
	// esi, its block's slot and its entry's offset in the block.
	const civ3::Holding ebx(c, &rc::Cpu::ebx, fh), edi(c, &rc::Cpu::edi, c.edi), esi(c, &rc::Cpu::esi, c.esi);
	const auto open = [&] { return rc::rd8(c.mem, rd(c, c.edi) + c.esi + ioinfo_osfile) & fopen_bit; };
	if (fh < rd(c, civ3::globals::_nhandle)) {
		c.edi = pioinfo_slot(fh);
		c.esi = (fh & 31) * ioinfo_size;
	}
	if (fh >= rd(c, civ3::globals::_nhandle) || !open()) {
		wr(c, civ3::call_at(c, 0xc, civ3__errno), ebadf);
		return failed;
	}
	civ3::call_at(c, 0xc, civ3__lock_fhandle, {fh});
	uint32_t r = failed;
	if (open()) {
		const uint32_t handle = civ3::call_at(c, 0xc, civ3__get_osfhandle, {fh});
		c.esi = call_import_at(c, 0xc, civ3::imports::FlushFileBuffers, {handle})
		            ? 0
		            : call_import_at(c, 0xc, civ3::imports::GetLastError, {});
		if (c.esi)
			wr(c, civ3::call_at(c, 0xc, civ3___doserrno), c.esi);
		else
			r = 0;
	}
	if (r) {
		wr(c, civ3::call_at(c, 0xc, civ3__errno), ebadf);
		c.esi = failed;
	}
	civ3::call_at(c, 0xc, civ3__unlock_fhandle, {fh});
	return r;
}

// An open handle's file size: it seeks to the end and back to where it was.
// Returns -1 with errno EBADF and _doserrno 0 for a handle that is not open;
// -1 if a seek fails (with the position unchanged if the first does).
// Unlike _commit it does not check the handle again once it has its lock.
CIV3_CDECL(_filelength) {
	const uint32_t fh = A(0);
	// The callees save esi, the handle, and ebx and edi, the size and the
	// position.
	const civ3::Holding esi(c, &rc::Cpu::esi, fh);
	if (fh >= rd(c, civ3::globals::_nhandle) ||
	    !(rc::rd8(c.mem, rd(c, pioinfo_slot(fh)) + (fh & 31) * ioinfo_size + ioinfo_osfile) & fopen_bit)) {
		wr(c, civ3::call_at(c, 4, civ3__errno), ebadf);
		wr(c, civ3::call_at(c, 4, civ3___doserrno), 0);
		return failed;
	}
	const civ3::Holding size(c, &rc::Cpu::ebx, c.ebx), here(c, &rc::Cpu::edi, c.edi);
	civ3::call_at(c, 0xc, civ3__lock_fhandle, {fh});
	c.edi = civ3::call_at(c, 0x10, civ3__lseek_lk, {fh, 0, seek_cur});
	c.ebx = failed;
	if (c.edi != failed) {
		c.ebx = civ3::call_at(c, 0xc, civ3__lseek_lk, {fh, 0, seek_end});
		if (c.ebx != c.edi) civ3::call_at(c, 0xc, civ3__lseek_lk, {fh, c.edi, seek_set});
	}
	civ3::call_at(c, 0xc, civ3__unlock_fhandle, {fh});
	return c.ebx;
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

// MoveFileA, which renames across directories (and volumes for a file) but
// does not replace an existing file.
CIV3_CDECL(rename) { return win32_result(c, civ3::call_import(c, civ3::imports::MoveFileA, {A(0), A(1)})); }

// Starts a search and fills the _finddata_t with the first match. Returns
// the search's handle, or -1 with errno ENOENT (no match, no such path),
// ENOMEM or EINVAL (anything else). The WIN32_FIND_DATAA stays where the
// original's frame has it.
CIV3_CDECL(_findfirst) {
	const uint32_t data = c.esp - 4 - find_data_size;
	const uint32_t handle = call_import_at(c, 0x14c, civ3::imports::FindFirstFileA, {A(0), data});
	// The callees save ebp, the original's frame pointer, and edi, which
	// holds the search's handle.
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4), edi(c, &rc::Cpu::edi, handle);
	if (handle == failed) return find_error(c, 0x14c, call_import_at(c, 0x14c, civ3::imports::GetLastError, {}));
	fill_finddata(c, 0x14c, A(1), data);
	return handle;
}

// The search's next match. Returns 0, or -1 with errno as _findfirst's
// (ENOENT once there are no more). The WIN32_FIND_DATAA stays where the
// original's frame has it.
CIV3_CDECL(_findnext) {
	const uint32_t data = c.esp - 4 - find_data_size;
	// The callees save ebp, the original's frame pointer.
	const civ3::Holding ebp(c, &rc::Cpu::ebp, c.esp - 4);
	if (!call_import_at(c, 0x148, civ3::imports::FindNextFileA, {A(0), data}))
		return find_error(c, 0x148, call_import_at(c, 0x148, civ3::imports::GetLastError, {}));
	fill_finddata(c, 0x148, A(1), data);
	return 0;
}

// Returns 0, or -1 with errno EINVAL.
CIV3_CDECL(_findclose) {
	if (civ3::call_import(c, civ3::imports::FindClose, {A(0)})) return 0;
	wr(c, civ3::call(c, civ3__errno), einval);
	return failed;
}
